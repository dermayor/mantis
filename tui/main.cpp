/**
 * @file
 * @brief mantis-tui: a terminal ui for finding devices, streaming from/to files, and editing the config file.
 *
 * Everything on screen belongs to the app class, which is only ever used from the ui thread. Work which may take a
 * while is done elsewhere: scanning by a std::async task, and streaming by the threads of engine::stream. The ui polls
 * both of them in app::update(). Other threads only ever touch message_log, which is thread safe.
 */
#include "../engine/stream.h"
#include "dpdk.h"
#include "settings.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <deque>
#include <filesystem>
#include <ftxui/component/component.hpp>
#include <ftxui/component/event.hpp>
#include <ftxui/component/loop.hpp>
#include <ftxui/component/screen_interactive.hpp>
#include <ftxui/dom/elements.hpp>
#include <functional>
#include <future>
#include <iostream>
#include <mantis/detail/utilities/config_io.h>
#include <mantis/detail/utilities/fd_utils.h>
#include <mantis/detail/utilities/prints.h>
#include <poll.h>
#include <unistd.h>

using namespace ftxui;
using namespace std::chrono_literals;
using namespace mantis::engine;
using namespace mantis::tui;
namespace fs = std::filesystem;
using stream_state = stream_stats::state;

namespace {
    constexpr auto FRAME_TIME = 100ms;
    constexpr auto POLL_TIME = 10ms; // how often to check for input
    constexpr size_t LOG_SIZE = 50;
    constexpr int LOG_LINES = 4;
    constexpr size_t METER_WIDTH = 32;
    constexpr double METER_FLOOR = -60;    // dBFS
    constexpr int CURSOR_AT_END = 1 << 20; // clamped to the actual length
    const Color VIRTUAL_COLOR = Color::Magenta;

    //! last messages of mantis and the drivers. Written to from any thread
    class message_log {
      public:
        struct line {
            mantis::utils::print_level level;
            std::string text;
        };

        //! add a line, dropping the oldest one if the log is full
        void add(mantis::utils::print_level level, const std::string& text) {
            std::lock_guard guard(this->lock);
            this->lines.push_back({level, text});
            if (this->lines.size() > LOG_SIZE) {
                this->lines.pop_front();
            }
            this->changed = true;
        }
        /**
         * @return copy of all lines, oldest first
         */
        std::deque<line> get() const {
            std::lock_guard guard(this->lock);
            return this->lines;
        }
        /**
         * @return whether anything was added since the last call
         */
        bool take_changed() { return this->changed.exchange(false); }

      private:
        mutable std::mutex lock;
        std::deque<line> lines;
        std::atomic<bool> changed{false};
    };

    //! drivers print to stderr whenever they feel like it, which would ruin the screen. Move it to the log
    class stderr_capture {
      public:
        /**
         * @brief redirect stderr to the log until destroyed. Does nothing if a pipe can't be created
         * @param log must outlive this object
         */
        explicit stderr_capture(message_log& log) {
            std::array<int, 2> fds{};
            if (pipe(fds.data()) != 0) {
                return;
            }
            mantis::utils::set_cloexec(fds[0]);
            mantis::utils::set_cloexec(fds[1]);
            this->original = dup(STDERR_FILENO);
            dup2(fds[1], STDERR_FILENO);
            close(fds[1]);
            this->thread = std::thread([&log, fd = fds[0]]() {
                std::string pending;
                const auto flush = [&]() {
                    if (!pending.empty()) {
                        log.add(mantis::utils::print_level::INFO, pending);
                        pending.clear();
                    }
                };
                std::array<char, 1024> buff{};
                pollfd poll_fd{.fd = fd, .events = POLLIN, .revents = 0};
                while (true) {
                    if (poll(&poll_fd, 1, 200) == 0) { // things like UHD's O/U/L never end in a newline
                        flush();
                        continue;
                    }
                    const ssize_t size = read(fd, buff.data(), buff.size());
                    if (size <= 0) {
                        break;
                    }
                    for (const char c : std::string_view(buff.data(), size)) {
                        if (c == '\n' || pending.size() > 500) {
                            flush();
                        }
                        if (static_cast<unsigned char>(c) >= ' ') {
                            pending += c;
                        }
                    }
                }
                flush();
                close(fd);
            });
        }
        //! restores stderr, and waits for everything that was written to it to reach the log
        ~stderr_capture() {
            if (this->thread.joinable()) {
                dup2(this->original, STDERR_FILENO); // closes the pipe's last writer, which ends the thread
                close(this->original);
                this->thread.join();
            }
        }
        stderr_capture(const stderr_capture&) = delete;
        stderr_capture& operator=(const stderr_capture&) = delete;

      private:
        int original = -1;
        std::thread thread;
    };

    //! printf style formatting of a single number
    std::string format(const char* fmt, double value) {
        std::array<char, 64> buff{};
        std::snprintf(buff.data(), buff.size(), fmt, value);
        return buff.data();
    }

    //! 1234567 -> 1.23 M
    std::string with_unit(double value, const std::string& unit) {
        for (const auto& [scale, prefix] : {std::pair{1e12, "T"}, {1e9, "G"}, {1e6, "M"}, {1e3, "k"}}) {
            if (value >= scale) {
                return format("%.2f ", value / scale) + prefix + unit;
            }
        }
        return format("%.0f ", value) + unit;
    }

    //! the ui and its state. Not thread safe, everything runs on the thread that called run()
    class app {
      public:
        /**
         * @param _log where messages are shown from
         * @param _no_virtual never show or use virtual SDRs, regardless of the config
         * @throw mantis::runtime_error if the config file is invalid
         */
        app(message_log& _log, bool _no_virtual) : log(_log), no_virtual(_no_virtual) {
            this->config_path = mantis::config::get_path();
            this->load_config();
        }

        //! show the ui, returns once the user quits. An active stream is stopped
        void run() {
            auto screen = ScreenInteractive::Fullscreen();
            this->quit = screen.ExitLoopClosure();
            this->run_in_terminal = [&screen](const std::string& command) {
                screen.WithRestoredIO([&command]() {
                    std::cout << "\033[2J\033[H" << std::flush; // start on an empty screen
                    // wait, as the ui is about to cover whatever it printed
                    (void)!std::system(
                        (command + "; printf '\\nPress enter to go back to mantis-tui'; read -r _").c_str());
                })();
            };
            const auto root = this->make_root();
            this->start_scan();

            // ticks come from this thread, as posting from another one races with the screen closing
            Loop loop(&screen, root);
            auto next_tick = std::chrono::steady_clock::now() + FRAME_TIME;
            while (!loop.HasQuitted()) {
                loop.RunOnce();
                if (const auto now = std::chrono::steady_clock::now(); now >= next_tick) {
                    next_tick = now + FRAME_TIME;
                    if (this->animating || this->log.take_changed()) { // only redraw when something is moving
                        screen.PostEvent(Event::Custom);
                    }
                }
                std::this_thread::sleep_for(POLL_TIME);
            }
            this->stream.request_stop();
        }

      private:
        // --------------------------------------------------------------- state
        message_log& log;
        const bool no_virtual;
        std::function<void()> quit;
        std::function<void(const std::string&)>
            run_in_terminal; // run a shell command instead of the ui, until it is done
        mantis::engine::stream stream;

        virtual_mode mode = virtual_mode::HARDWARE_ONLY;
        std::string config_path;
        settings config_values;
        std::string config_status;
        bool config_ok = true;
        std::array<std::string, 2> virtual_defaults; // rx, tx
        std::string virtual_default;                 // the one for the current direction

        std::future<std::vector<device>> scanning;
        bool rescan = false; // scan again once the current scan is done
        std::vector<device> devices;
        std::vector<std::string> device_names; // same order as devices
        int selected_device = 0;               // index in devices

        int direction_index = 0;      // 0 receive, 1 transmit
        std::string filename;         // what the user streams from/to
        std::string virtual_filename; // what the virtual SDR itself reads/writes
        std::string freq = "100M", rate = "1M", gain = "0", channel = "0";
        bool repeat = false;
        std::string confirm_overwrite; // file which start was already pressed for once
        std::string status;            // why start didn't work

        std::future<dpdk_info> checking_dpdk;
        dpdk_info dpdk;
        std::vector<std::string> card_names; // same order as dpdk.cards
        int selected_card = 0;
        std::string card_ip = "192.168.40.1/24"; // address of this computer, on the selected card
        std::string radio_addr;                  // where to look for a radio, as UHD can't discover them using DPDK
        std::string dpdk_message;

        int page = 0; // 0 stream, 1 config, 2 dpdk
        bool browsing = false;
        fs::path browse_dir;
        std::vector<std::string> browse_names;
        std::vector<fs::path> browse_paths;
        int browse_selected = 0;
        std::string* browse_target = nullptr; // where to put the chosen path

        bool animating = true;     // redraw every FRAME_TIME
        size_t frame = 0;          // ticks since the start, drives all animations
        std::deque<double> levels; // dBFS, one per tick in which samples moved
        uint64_t last_samples = 0;
        std::chrono::steady_clock::time_point last_progress; // last time that samples moved
        bool was_active = false;                             // as of the last update, to notice when a stream ends

        // --------------------------------------------------------------- logic
        /**
         * @return the selected device, nullptr if there is none
         */
        const device* get_device() const {
            const bool valid =
                this->selected_device >= 0 && static_cast<size_t>(this->selected_device) < this->devices.size();
            return valid ? &this->devices[this->selected_device] : nullptr;
        }
        bool is_virtual() const { return this->get_device() != nullptr && this->get_device()->is_virtual; }
        //! whether the user may choose which file the virtual SDR uses. SDRs from the config already have one
        bool has_virtual_file() const { return this->is_virtual() && !this->get_device()->managed; }
        bool is_tx() const { return this->direction_index == 1; }
        bool is_active() const { return this->stream.get_stats().current != stream_state::IDLE; }
        //! the direction which is, or was last, streamed. The ui only does one at a time
        static part_stats get_part(const stream_stats& stats) {
            return stats.tx ? *stats.tx : stats.rx.value_or(part_stats{});
        }

        //! read the config file into the form. Throws if it is invalid
        void load_config() {
            this->config_values = load_settings(this->config_path);
            this->update_from_config();
        }

        //! update everything which is derived from the config: the virtual mode, and default virtual endpoints
        void update_from_config() {
            const auto get = [&](const std::string& name) -> const setting& {
                return *std::ranges::find(this->config_values, name, &setting::name);
            };
            this->mode = this->no_virtual || !get("ALLOW_VIRTUAL").flag ? virtual_mode::HARDWARE_ONLY
                         : get("FORCE_VIRTUAL").flag                    ? virtual_mode::VIRTUAL_ONLY
                                                                        : virtual_mode::ALLOWED;
            const auto describe = [&](const std::string& default_mode) {
                return get(default_mode).text == "FILE"
                           ? "file " + get("BASE_FILENAME").text + "_*" + get("FILE_EXTENSION").text
                           : "socket " + get("DEFAULT_VIRTUAL_HOST").text + ":" + get("DEFAULT_VIRTUAL_PORT").text;
            };
            this->virtual_defaults = {"config: " + describe("DEFAULT_VIRTUAL_RX_MODE"),
                                      "config: " + describe("DEFAULT_VIRTUAL_TX_MODE")};
        }

        //! save and apply the form. Failures are shown to the user, and leave the file as it was
        void save_config() {
            this->config_ok = false;
            if (this->is_active()) {
                this->config_status = "Stop the stream first";
                return;
            }
            try {
                save_settings(this->config_values, this->config_path);
                this->config_ok = true;
                this->config_status = "Saved to " + this->config_path;
                this->update_from_config();
                this->start_scan();
            } catch (const std::exception& e) {
                this->config_status = e.what();
            }
        }

        //! scan in the background. If a scan is already running, another one is done right after it
        void start_scan() {
            if (this->is_active()) {
                return;
            }
            if (this->scanning.valid()) { // redo it with the current mode once it's done
                this->rescan = true;
                return;
            }
            this->scanning = std::async(std::launch::async, scan, this->mode, this->radio_addr);
            this->animating = true;
        }

        //! show the results of the scan, if there is one and it is done. Never blocks
        void finish_scan() {
            if (!this->scanning.valid() || this->scanning.wait_for(0s) != std::future_status::ready) {
                return;
            }
            std::vector<device> found;
            try {
                found = this->scanning.get();
            } catch (const std::exception& e) {
                this->log.add(mantis::utils::print_level::ERROR, std::string("Scan failed: ") + e.what());
            }
            if (this->rescan) {
                this->rescan = false;
                this->start_scan();
                return;
            }

            // keep the same device selected
            const std::string previous = this->get_device() != nullptr ? describe(*this->get_device()) : "";
            this->devices = std::move(found);
            this->device_names.clear();
            this->selected_device = 0;
            for (const auto& device : this->devices) {
                if (describe(device) == previous) {
                    this->selected_device = static_cast<int>(this->device_names.size());
                }
                this->device_names.push_back(describe(device));
            }
        }

        /**
         * @return name of the device in the list, also used to find the same device after a rescan
         */
        static std::string describe(const device& device) {
            if (device.is_virtual && !device.managed) {
                return "Virtual SDR";
            }
            std::string text;
            for (const auto& part : {device.params.product, device.params.type, device.params.name,
                                     device.params.serial, device.params.addr}) {
                if (!part.empty()) {
                    text += (text.empty() ? "" : "  ") + part;
                }
            }
            return text.empty() ? "Unknown SDR" : text;
        }

        //! find out what DPDK needs, in the background
        void check_dpdk() {
            if (!this->checking_dpdk.valid()) {
                this->checking_dpdk = std::async(std::launch::async, mantis::tui::check_dpdk);
                this->animating = true;
            }
        }

        //! show the results of check_dpdk, if it is done. Never blocks
        void finish_dpdk_check() {
            if (!this->checking_dpdk.valid() || this->checking_dpdk.wait_for(0s) != std::future_status::ready) {
                return;
            }
            try {
                this->dpdk = this->checking_dpdk.get();
            } catch (const std::exception& e) {
                this->dpdk = {};
                this->dpdk.problem = e.what();
            }
            this->card_names.clear();
            for (const auto& card : this->dpdk.cards) {
                this->card_names.push_back((card.interface.empty() ? card.pci : card.interface) + "  " + card.driver +
                                           "  " + card.description);
            }
            this->selected_card = std::clamp(this->selected_card, 0, std::max<int>(0, this->card_names.size() - 1));
        }

        /**
         * @brief run configure_dpdk.sh in the terminal. It explains what it is going to do, and asks for a yes
         * @param is_undo undo everything, instead of setting up the selected card
         */
        void configure_dpdk(bool is_undo) {
            const auto script = find_script("configure_dpdk.sh");
            if (!script) {
                this->dpdk_message = "configure_dpdk.sh wasn't found";
                return;
            }
            if (this->is_active() || this->scanning.valid()) { // may be using the card
                this->dpdk_message = this->is_active() ? "Stop the stream first" : "Wait for the scan to end";
                return;
            }
            std::vector<std::string> args = {"--undo"};
            if (!is_undo) {
                if (this->dpdk.cards.empty()) {
                    this->dpdk_message = "No network card selected";
                    return;
                }
                const auto& card = this->dpdk.cards.at(this->selected_card);
                if (card.state == "busy") {
                    this->dpdk_message = "Can't use " + card.interface + ": " + card.description;
                    return;
                }
                args = {"--card", card.pci, "--ip", this->card_ip};
            }
            this->dpdk_message.clear();
            this->run_in_terminal(make_command(*script, args));
            this->check_dpdk();
        }

        //! hardware only -> hardware + virtual -> virtual only. Ignored while streaming or if locked by --no-virtual
        void cycle_mode() {
            if (this->no_virtual || this->is_active()) {
                return;
            }
            this->mode = this->mode == virtual_mode::HARDWARE_ONLY ? virtual_mode::ALLOWED
                         : this->mode == virtual_mode::ALLOWED     ? virtual_mode::VIRTUAL_ONLY
                                                                   : virtual_mode::HARDWARE_ONLY;
            if (this->mode == virtual_mode::HARDWARE_ONLY) { // take effect now, not when the scan is done
                std::erase_if(this->devices, [](const device& device) { return device.is_virtual; });
                this->device_names.resize(this->devices.size()); // virtual ones are always last
                this->selected_device = 0;
            }
            this->start_scan();
        }

        /**
         * @brief stop if streaming, otherwise validate the form and start
         * @note receiving to an existing file has to be started twice, as it overwrites the file
         */
        void toggle_stream() {
            if (this->is_active()) {
                this->stream.request_stop();
                return;
            }
            const bool confirmed = std::exchange(this->confirm_overwrite, "") == this->filename;
            this->status.clear();

            const auto* device = this->get_device();
            if (device == nullptr) {
                this->status = "No device selected";
                return;
            }
            if (this->filename.empty()) {
                this->status = "Select a file first";
                return;
            }
            const auto parsed_freq = parse_number(this->freq);
            const auto parsed_rate = parse_number(this->rate);
            const auto parsed_channels = parse_channels(this->channel);
            if (!parsed_freq || !parsed_rate || *parsed_rate <= 0) {
                this->status = "Freq and rate must be positive numbers, i.e. 2.4G";
                return;
            }
            if (!parsed_channels) {
                this->status = "Channels must be whole numbers, i.e. 0 or 0,1";
                return;
            }
            const bool negative = this->gain.starts_with('-'); // some devices do have negative gains
            const auto parsed_gain = parse_number(this->gain.substr(negative ? 1 : 0));
            if (!parsed_gain) {
                this->status = "Gain must be a number";
                return;
            }

            std::error_code ec;
            const auto exists = [&](const std::string& file) { return fs::is_regular_file(file, ec); };
            if (!this->is_tx() && !confirmed &&
                std::ranges::any_of(get_rx_files(this->filename, *parsed_channels), exists)) {
                this->confirm_overwrite = this->filename;
                this->status = "File exists. Start again to overwrite it";
                return;
            }

            stream_options options{.device = *device, .rx = {}, .tx = {}};
            const double gain = negative ? -*parsed_gain : *parsed_gain;
            if (this->is_tx()) {
                options.tx = {.channels = *parsed_channels,
                              .freq = *parsed_freq,
                              .rate = *parsed_rate,
                              .gain = gain,
                              .filename = this->filename,
                              .repeat = this->repeat};
            } else {
                options.rx = {.channels = *parsed_channels,
                              .freq = *parsed_freq,
                              .rate = *parsed_rate,
                              .gain = gain,
                              .filename = this->filename,
                              .max_bytes = {}};
            }
            if (this->has_virtual_file()) {
                options.device.params.filename = this->virtual_filename;
            }
            this->levels.clear();
            this->last_samples = 0;
            this->last_progress = std::chrono::steady_clock::now();
            this->was_active = true;
            this->stream.start(std::move(options));
            this->animating = true;
        }

        //! called on every event, so also every FRAME_TIME while anything is moving
        void update(bool is_tick) {
            this->finish_scan();
            this->finish_dpdk_check();
            this->virtual_default = this->virtual_defaults.at(this->is_tx());
            const auto stats = this->stream.get_stats();
            const auto part = get_part(stats);
            const bool active = stats.current != stream_state::IDLE;

            if (is_tick) {
                this->frame++;
                if (part.samples != this->last_samples) {
                    this->last_samples = part.samples;
                    this->last_progress = std::chrono::steady_clock::now();
                    this->levels.push_back(part.level);
                    if (this->levels.size() > METER_WIDTH) {
                        this->levels.pop_front();
                    }
                }
            }
            if (this->was_active && !active) {
                this->was_active = false;
                this->start_scan();
            }
            this->animating = active || this->scanning.valid() || this->checking_dpdk.valid();
        }

        // --------------------------------------------------------------- file browser
        /**
         * @brief open the file browser, starting from the directory of the current value
         * @param target set to the chosen path
         */
        void browse(std::string* target) {
            this->browse_target = target;
            std::error_code ec;
            const auto absolute = fs::absolute(target->empty() ? fs::path(".") : fs::path(*target), ec);
            auto dir = fs::is_directory(absolute, ec) ? absolute : absolute.parent_path();
            if (!fs::is_directory(dir, ec)) {
                dir = fs::current_path(ec);
            }
            this->open_dir(fs::weakly_canonical(dir, ec));
            this->browsing = true;
        }

        //! list a directory in the browser: directories first, hidden files are skipped
        void open_dir(const fs::path& dir) {
            struct entry {
                bool is_file;
                std::string name;
                fs::path path;
                auto operator<=>(const entry&) const = default;
            };
            std::vector<entry> entries;
            std::error_code ec;
            for (fs::directory_iterator it(dir, fs::directory_options::skip_permission_denied, ec), end;
                 !ec && it != end; it.increment(ec)) {
                const auto name = it->path().filename().string();
                std::error_code entry_ec;
                if (name.starts_with('.')) {
                    continue;
                }
                if (it->is_directory(entry_ec)) {
                    entries.push_back({false, name + "/", it->path()});
                } else if (it->is_regular_file(entry_ec)) {
                    entries.push_back({true, name, it->path()});
                }
            }
            if (ec) {
                this->log.add(mantis::utils::print_level::WARNING, "Can't open " + dir.string() + ": " + ec.message());
                if (this->browsing) {
                    return; // stay where we are
                }
            }
            std::ranges::sort(entries);

            this->browse_dir = dir;
            this->browse_names = {"../"};
            this->browse_paths = {dir.parent_path()};
            for (auto& entry : entries) {
                std::string size;
                if (entry.is_file) {
                    size = "  " + with_unit(static_cast<double>(fs::file_size(entry.path, ec)), "B");
                }
                this->browse_names.push_back(entry.name + size);
                this->browse_paths.push_back(entry.path);
            }
            this->browse_selected = 0;
        }

        //! enter on an entry: open it if it is a directory, choose it if it is a file
        void browse_enter() {
            const fs::path path = this->browse_paths.at(this->browse_selected);
            std::error_code ec;
            if (fs::is_directory(path, ec)) {
                this->open_dir(path);
                return;
            }
            *this->browse_target = path.string();
            this->browsing = false;
        }

        //! for files that don't exist yet: move the current name to this directory
        void browse_use_dir() {
            auto name = fs::path(*this->browse_target).filename().string();
            std::error_code ec;
            if (name.empty() || fs::is_directory(*this->browse_target, ec)) {
                name = "samples.fc32";
            }
            *this->browse_target = (this->browse_dir / name).string();
            this->browsing = false;
        }

        // --------------------------------------------------------------- components
        /**
         * @brief single line text field
         * @param value edited in place, must outlive the component
         * @param placeholder shown while empty
         * @param on_enter called when enter is pressed
         */
        static Component make_input(std::string* value, StringRef placeholder, std::function<void()> on_enter = {}) {
            // up and down should always move between fields, inputs use them to move the cursor
            class line_input : public ComponentBase {
              public:
                line_input(InputOption option) {
                    option.cursor_position = &this->cursor;
                    this->Add(Input(std::move(option)));
                }
                bool OnEvent(Event event) override {
                    if (event == Event::ArrowUp || event == Event::ArrowDown) {
                        this->cursor = CURSOR_AT_END;
                        return false;
                    }
                    return ComponentBase::OnEvent(event);
                }

              private:
                int cursor = CURSOR_AT_END;
            };

            InputOption option;
            option.content = value;
            option.placeholder = std::move(placeholder);
            option.multiline = false;
            option.transform = [](InputState state) {
                if (state.is_placeholder) {
                    state.element |= dim;
                }
                return state.element | (state.focused ? inverted : underlined);
            };
            if (on_enter) {
                option.on_enter = std::move(on_enter);
            }
            return Make<line_input>(std::move(option));
        }

        //! checkbox which edits value in place
        static Component make_checkbox(bool* value) {
            auto option = CheckboxOption::Simple();
            option.transform = [](const EntryState& state) {
                auto element = text(state.state ? "[x]" : "[ ]");
                return hbox({state.focused ? element | inverted : element, filler()});
            };
            return Checkbox("", value, option);
        }

        //! button which looks like [label] when focused
        static Component make_button(ConstStringRef label, std::function<void()> on_click) {
            return Button(label, std::move(on_click), ButtonOption::Ascii());
        }

        //! a labeled line of the stream page
        static Component row(const std::string& label, Component child) {
            return Renderer(child, [label, child]() {
                return hbox({text(label) | dim | size(WIDTH, EQUAL, 14), child->Render() | xflex});
            });
        }

        //! input which takes the whole line, except for a button at its end
        static Component with_button(Component input, Component button) {
            auto container = Container::Horizontal({input, button});
            return Renderer(container,
                            [input, button]() { return hbox({input->Render() | xflex, text(" "), button->Render()}); });
        }

        //! main page: device list, stream settings, start button, and the state of the stream
        Component make_stream_page() {
            static const std::vector<std::string> directions = {"Receive", "Transmit"};

            auto device_option = MenuOption::Vertical();
            device_option.entries_option.transform = [this](const EntryState& state) {
                const auto index = static_cast<size_t>(state.index);
                auto element = text((state.active ? "● " : "○ ") + state.label);
                if (index < this->devices.size() && this->devices[index].is_virtual) {
                    element = hbox({element | color(VIRTUAL_COLOR), text("  simulated") | dim});
                } else if (index < this->devices.size() && this->devices[index].params.uses_dpdk) {
                    element = hbox({element, text("  DPDK") | color(Color::Cyan)});
                }
                return state.focused ? element | inverted : element;
            };
            auto device_menu = Menu(&this->device_names, &this->selected_device, device_option);

            const auto make_file_input = [this](std::string* value, StringRef placeholder) {
                const auto open = [this, value]() { this->browse(value); };
                return with_button(make_input(value, std::move(placeholder), open), make_button("browse", open));
            };

            auto controls = Container::Vertical({
                row("Direction", Toggle(&directions, &this->direction_index)),
                row("File", make_file_input(&this->filename, "type a path, or press enter to browse")),
                row("Virtual file", make_file_input(&this->virtual_filename, &this->virtual_default)) |
                    Maybe([this]() { return this->has_virtual_file(); }),
                row("Frequency", make_input(&this->freq, "Hz")),
                row("Sample rate", make_input(&this->rate, "Sps")),
                row("Gain", make_input(&this->gain, "dB")),
                row("Channels", make_input(&this->channel, "0 or 0,1")),
                row("Repeat", make_checkbox(&this->repeat)) | Maybe([this]() { return this->is_tx(); }),
            });
            auto start = Button(
                "", [this]() { this->toggle_stream(); },
                [this]() {
                    auto option = ButtonOption::Ascii();
                    option.transform = [this](const EntryState& state) {
                        auto element = text(this->is_active() ? " ■ Stop " : " ▶ Start ") | bold |
                                       color(this->is_active() ? Color::Red : Color::Green);
                        return state.focused ? element | inverted : element;
                    };
                    return option;
                }());

            auto all = Container::Vertical({device_menu, controls, start});
            return Renderer(all, [this, device_menu, controls, start]() {
                Element list = device_menu->Render();
                if (this->devices.empty()) {
                    list = text(this->scanning.valid() ? "Looking for devices..." : "No devices found") | dim;
                }
                Element title = text("Devices") | bold;
                if (this->scanning.valid()) {
                    title = hbox({title, text(" "), spinner(12, this->frame) | color(Color::Cyan)});
                }
                return vbox({
                    title,
                    list | yframe | size(HEIGHT, LESS_THAN, 5),
                    text(""),
                    controls->Render(),
                    text(""),
                    hbox({start->Render(), text("  "), text(this->status) | color(Color::Yellow)}),
                    text(""),
                    this->render_stream(),
                });
            });
        }

        //! what each port of the open device is used for, including dead ones which no one can use
        static Element render_ports(const mantis::sdr_usage& ports, Color active_color) {
            Elements parts = {text("ports ") | dim};
            const auto add = [&](const std::string& name, const std::vector<mantis::channel_usage>& channels) {
                for (size_t i = 0; i < channels.size(); i++) {
                    const std::string label = " " + name + std::to_string(i) + " ";
                    switch (channels[i]) {
                    case mantis::channel_usage::FREE:
                        parts.push_back(text(label + "free ") | dim);
                        break;
                    case mantis::channel_usage::DEAD:
                        parts.push_back(text(label + "dead ") | color(Color::Yellow));
                        break;
                    default:
                        parts.push_back(text(label + "in use ") | color(active_color));
                        break;
                    }
                }
            };
            add("TX", ports.tx);
            add("RX", ports.rx);
            return hbox(std::move(parts));
        }

        /**
         * @brief state of the current stream, or how the last one ended
         * @note the animation only moves while samples do, so that a stuck stream never looks like a working one
         */
        Element render_stream() const {
            const auto stats = this->stream.get_stats();
            const auto part = get_part(stats);
            if (!stats.error.empty()) {
                return paragraph("✗ " + stats.error) | color(Color::Red);
            }
            if (stats.current == stream_state::IDLE) {
                if (part.samples == 0) {
                    return text("");
                }
                return text("✓ Done, " + with_unit(static_cast<double>(part.samples), "S") + ", " +
                            with_unit(static_cast<double>(part.bytes), "B")) |
                       color(Color::Green);
            }

            const auto now = std::chrono::steady_clock::now();
            const bool stalled = now - this->last_progress > 1s;
            const Color active_color = stats.is_virtual ? VIRTUAL_COLOR : Color::Green;

            std::string label = this->is_tx() ? "TRANSMITTING" : "RECEIVING";
            Color label_color = active_color;
            if (stats.current == stream_state::STARTING) {
                label = "OPENING DEVICE";
                label_color = Color::Yellow;
            } else if (stats.current == stream_state::STOPPING) {
                label = "STOPPING";
                label_color = Color::Yellow;
            } else if (stalled) {
                label = "WAITING FOR DATA";
                label_color = Color::Yellow;
            }
            if (stats.is_virtual) {
                label += " (VIRTUAL)";
            }

            if (stats.current == stream_state::STARTING) {
                return hbox({spinner(12, this->frame), text(" " + label) | bold}) | color(label_color);
            }

            // dots which travel away from the antenna on tx, and towards it on rx. Only move along with actual samples
            std::string wave;
            for (size_t i = 0; i < 8; i++) {
                const size_t phase = this->is_tx() ? this->frame + 8 - i : this->frame + i;
                wave += stalled ? "·" : (phase % 4 == 0 ? "●" : "·");
            }

            static const std::array<std::string, 9> bars = {" ", "▁", "▂", "▃", "▄", "▅", "▆", "▇", "█"};
            std::string meter;
            for (const double level : this->levels) {
                const double height = std::clamp((level - METER_FLOOR) / -METER_FLOOR, 0.0, 1.0);
                meter += bars.at(1 + static_cast<size_t>(std::round(height * 7)));
            }

            const auto seconds = std::chrono::duration_cast<std::chrono::seconds>(now - stats.start).count();
            Elements info = {
                text(format("%02.0f:", static_cast<double>(seconds / 60)) +
                     format("%02.0f", static_cast<double>(seconds % 60))),
                text("  " + with_unit(static_cast<double>(part.samples), "S")),
                text("  " + with_unit(static_cast<double>(part.bytes), "B")),
                text("  @ " + with_unit(part.rate, "Sps")),
            };
            if (part.problems > 0) {
                info.push_back(
                    text("  " + std::to_string(part.problems) + (this->is_tx() ? " underflows" : " overflows")) |
                    color(Color::Red));
            }

            Elements lines = {
                hbox({text(wave + "  "), text(label) | bold}) | color(label_color),
                hbox({text(meter) | color(active_color) | size(WIDTH, EQUAL, METER_WIDTH),
                      text(this->levels.empty() ? "" : format(" %.0f dBFS", this->levels.back()))}),
                hbox(std::move(info)),
            };
            lines.push_back(render_ports(stats.ports, active_color));
            if (part.progress) {
                lines.push_back(gauge(static_cast<float>(*part.progress)) | color(active_color));
            }
            return vbox(std::move(lines));
        }

        //! form with all of the config variables
        Component make_config_page() {
            auto fields = Container::Vertical({});
            for (auto& value : this->config_values) {
                auto field =
                    value.type == setting::kind::BOOL ? make_checkbox(&value.flag) : make_input(&value.text, "");
                fields->Add(Renderer(field, [field, name = value.name]() {
                    return hbox({text(name) | dim | size(WIDTH, EQUAL, 32), field->Render() | xflex});
                }));
            }
            auto save = make_button("save", [this]() { this->save_config(); });
            auto all = Container::Vertical({fields, save});
            return Renderer(all, [this, fields, save]() {
                return vbox({
                    text(this->config_path) | bold,
                    fields->Render() | yframe | flex_shrink,
                    text(""),
                    hbox({save->Render(), text("  "),
                          paragraph(this->config_status) | color(this->config_ok ? Color::Green : Color::Red)}),
                    text("USE_CONFIG_MSDRS and MONITOR_THREAD_SLEEP_TIME take effect after a restart") | dim,
                });
            });
        }

        //! what is ready for DPDK and what is missing, and setting up the network card for it
        Component make_dpdk_page() {
            auto option = MenuOption::Vertical();
            option.entries_option.transform = [this](const EntryState& state) {
                const auto index = static_cast<size_t>(state.index);
                auto element = text((state.active ? "● " : "○ ") + state.label);
                if (index < this->dpdk.cards.size()) {
                    const auto& card_state = this->dpdk.cards[index].state;
                    element |= card_state == "ready" ? color(Color::Green) : card_state == "busy" ? dim : nothing;
                }
                return state.focused ? element | inverted : element;
            };
            auto cards = Menu(&this->card_names, &this->selected_card, option);
            auto& enabled = std::ranges::find(this->config_values, "USE_DPDK", &setting::name)->flag;
            auto fields = Container::Vertical({
                row("Use DPDK", make_checkbox(&enabled)),
                row("Radio address", make_input(&this->radio_addr, "i.e. 192.168.40.2, can't be found by itself")),
            });
            auto save = make_button("save and scan", [this]() {
                this->save_config(); // also scans
                this->dpdk_message = this->config_ok ? "" : this->config_status;
                this->check_dpdk();
            });
            auto ip = row("Card address", make_input(&this->card_ip, "of this computer, i.e. 192.168.40.1/24"));
            auto set_up = make_button("set up this card", [this]() { this->configure_dpdk(false); });
            auto undo = make_button("undo", [this]() { this->configure_dpdk(true); });
            auto buttons = Container::Horizontal({set_up, undo});

            auto all = Container::Vertical({fields, save, cards, ip, buttons});
#ifdef __linux__
            static constexpr auto BUILD_HINT = "build it using -DMANTIS_DPDK=ON";
#else
            static constexpr auto BUILD_HINT = "only available on Linux";
#endif
            return Renderer(all, [this, fields, save, cards, ip, buttons]() {
                const auto& status = this->dpdk.status;
                const bool checking = this->checking_dpdk.valid();
                const auto check = [](bool good, const std::string& name, const std::string& fix) {
                    return hbox({text(good ? "✓ " : "✗ ") | color(good ? Color::Green : Color::Red), text(name),
                                 text(good ? "" : "  " + fix) | dim});
                };
                return vbox({
                    hbox({text("DPDK") | bold, text(this->scanning.valid() ? " scanning..."
                                                    : checking             ? " checking..."
                                                                           : "") |
                                                   dim}),
                    check(status.built, "Mantis built with DPDK", BUILD_HINT),
                    check(status.uhd_supported, "UHD built with DPDK", "run install_dpdk.sh"),
                    check(status.hugepages_mb > 0, "Memory: " + std::to_string(status.hugepages_mb) + " MB",
                          "set up a card below"),
                    check(std::ranges::any_of(this->dpdk.cards, [](const auto& card) { return card.state == "ready"; }),
                          "Network card", "set up a card below"),
                    text(""),
                    fields->Render(),
                    save->Render(),
                    text(""),
                    text("Network cards") | bold,
                    this->dpdk.cards.empty() ? text(this->dpdk.problem) | dim
                                             : cards->Render() | yframe | size(HEIGHT, LESS_THAN, 5),
                    ip->Render(),
                    buttons->Render(),
                    text(this->dpdk_message) | color(Color::Yellow),
                });
            });
        }

        //! file browser, shown on top of everything else
        Component make_browser() {
            auto option = MenuOption::Vertical();
            option.on_enter = [this]() { this->browse_enter(); };
            auto menu = Menu(&this->browse_names, &this->browse_selected, option);
            return Renderer(menu, [this, menu]() {
                return vbox({
                           text(this->browse_dir.string()) | bold,
                           separator(),
                           menu->Render() | vscroll_indicator | yframe | size(HEIGHT, LESS_THAN, 14),
                           separator(),
                           text("enter open/select   u use this folder   esc cancel") | dim,
                       }) |
                       size(WIDTH, GREATER_THAN, 52) | borderRounded | clear_under | center;
            });
        }

        // --------------------------------------------------------------- root
        /**
         * @brief badge at the top of the screen
         * @note the only thing telling a simulated stream from a real one at a glance, so virtual always takes
         * precedence
         */
        Element render_mode() const {
            if (this->is_active() ? this->stream.get_stats().is_virtual : this->is_virtual()) {
                return text(" VIRTUAL - NO RADIO IN USE ") | bold | color(Color::White) | bgcolor(VIRTUAL_COLOR);
            }
            switch (this->mode) {
            case virtual_mode::HARDWARE_ONLY:
                return text(this->no_virtual ? " HARDWARE ONLY (locked) " : " HARDWARE ONLY ") | bold |
                       color(Color::Black) | bgcolor(Color::Green);
            case virtual_mode::ALLOWED:
                return text(" HARDWARE + VIRTUAL ") | color(Color::Black) | bgcolor(Color::GrayLight);
            default:
                return text(" VIRTUAL ONLY ") | bold | color(Color::White) | bgcolor(VIRTUAL_COLOR);
            }
        }

        //! last LOG_LINES messages
        Element render_log() const {
            Elements lines;
            const auto messages = this->log.get();
            for (size_t i = messages.size() - std::min<size_t>(messages.size(), LOG_LINES); i < messages.size(); i++) {
                const auto level = messages[i].level;
                auto line = text(messages[i].text);
                lines.push_back(level == mantis::utils::print_level::ERROR     ? line | color(Color::Red)
                                : level == mantis::utils::print_level::WARNING ? line | color(Color::Yellow)
                                                                               : line | dim);
            }
            return vbox(std::move(lines));
        }

        /**
         * @brief handle keys which no component wanted
         * @return whether the key did anything
         */
        bool on_hotkey(const Event& event) {
            if (this->browsing) {
                if (event == Event::Escape) {
                    this->browsing = false;
                } else if (event == Event::Character('u')) {
                    this->browse_use_dir();
                } else {
                    return false;
                }
                return true;
            }
            if (event == Event::F2) {
                this->start_scan();
            } else if (event == Event::F3) {
                this->cycle_mode();
            } else if (event == Event::F4) {
                this->page = this->page == 1 ? 0 : 1;
            } else if (event == Event::F5) {
                this->page = 0;
                this->toggle_stream();
            } else if (event == Event::F6) {
                this->page = this->page == 2 ? 0 : 2;
                if (this->page == 2) {
                    this->check_dpdk();
                }
            } else if (event == Event::Character('q')) { // not reached while typing
                this->quit();
            } else {
                return false;
            }
            return true;
        }

        //! everything together: header, current page, log, and hotkeys
        Component make_root() {
            auto pages = Container::Tab({this->make_stream_page(), this->make_config_page(), this->make_dpdk_page()},
                                        &this->page);
            auto main = Renderer(pages, [this, pages]() {
                return vbox({
                           hbox({text("mantis") | bold | color(Color::Green), text("  "), this->render_mode(), filler(),
                                 text(MANTIS_VERSION) | bold | color(Color::White)}),
                           separator(),
                           pages->Render() | flex,
                           this->render_log(),
                           separator(),
                           text("F2 scan  F3 virtual mode  F4 " + std::string(this->page == 1 ? "back" : "config") +
                                "  F5 " + (this->is_active() ? "stop" : "start") + "  F6 " +
                                (this->page == 2 ? "back" : "dpdk") + "  q quit") |
                               dim,
                       }) |
                       borderRounded;
            });
            auto root = Modal(main, this->make_browser(), &this->browsing);

            // hotkeys come after the components, so that they can be typed into inputs
            class with_hotkeys : public ComponentBase {
              public:
                with_hotkeys(Component child, app& _owner) : owner(_owner) { this->Add(std::move(child)); }
                bool OnEvent(Event event) override {
                    // the default is to cycle inside of the current list, which never gets anywhere
                    if (event == Event::Tab) {
                        event = Event::ArrowDown;
                    } else if (event == Event::TabReverse) {
                        event = Event::ArrowUp;
                    }
                    this->owner.update(event == Event::Custom);
                    return ComponentBase::OnEvent(event) || this->owner.on_hotkey(event);
                }

              private:
                app& owner;
            };
            return Make<with_hotkeys>(root, *this);
        }
    };
} // namespace

//! parses arguments, and reports anything which goes wrong before the ui takes over the terminal
int main(int argc, char** argv) {
    bool no_virtual = false;
    for (int i = 1; i < argc; i++) {
        const std::string arg = argv[i];
        if (arg == "--no-virtual") {
            no_virtual = true;
        } else {
            const bool help = arg == "--help" || arg == "-h";
            (help ? std::cout : std::cerr) << "Terminal ui for mantis\n\nUsage: mantis-tui [--no-virtual]\n"
                                              "  --no-virtual  only ever use real SDRs, whatever the config says\n";
            return help ? EXIT_SUCCESS : EXIT_FAILURE;
        }
    }
    if (isatty(STDIN_FILENO) == 0 || isatty(STDOUT_FILENO) == 0) {
        std::cerr << "mantis-tui must be run in a terminal\n";
        return EXIT_FAILURE;
    }

    try {
        message_log log;
        mantis::utils::set_print_handler([&log](auto level, const std::string& message) { log.add(level, message); });
        const struct handler_guard {
            ~handler_guard() { mantis::utils::set_print_handler(nullptr); }
        } guard;
        (void)mantis::get_connected(); // loads the config, any problem with it should be reported before we take over

        const stderr_capture capture(log);
        app(log, no_virtual).run();
    } catch (const std::exception& e) {
        std::cerr << e.what() << std::endl;
        return EXIT_FAILURE;
    }
    return EXIT_SUCCESS;
}
