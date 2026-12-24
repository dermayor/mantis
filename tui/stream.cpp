#include "stream.h"
#include <algorithm>
#include <cmath>
#include <complex>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <mantis/detail/utilities/config_io.h>
#include <mantis/detail/utilities/exceptions.h>
#include <mantis/detail/utilities/general.h>
#include <mantis/detail/utilities/prints.h>
#include <nlohmann/json.hpp>
#include <sstream>

using namespace std::chrono_literals;

namespace mantis::tui {
    namespace {
        constexpr size_t BUFF_SIZE = 96000; // bytes. must be divisible by both 8 and 16
        constexpr double BLOCKS_PER_SEC = 20;
        constexpr double MIN_LEVEL = -120;
        constexpr const char* VIRTUAL_NAME = "mantis-tui";

        //! config:: variables aren't thread safe. Must be held by anything which reads or writes them
        std::mutex config_lock;

        //! force init to use exactly the kind of device which was asked for, as it may otherwise fall back to virtual
        class virtual_override {
          public:
            explicit virtual_override(bool is_virtual) {
                (void)mantis::get_connected(); // the first use of mantis loads the config, which would undo this
                this->allow = config::ALLOW_VIRTUAL;
                this->force = config::FORCE_VIRTUAL;
                config::ALLOW_VIRTUAL = is_virtual;
                config::FORCE_VIRTUAL = is_virtual;
            }
            ~virtual_override() {
                config::ALLOW_VIRTUAL = this->allow;
                config::FORCE_VIRTUAL = this->force;
            }
            virtual_override(const virtual_override&) = delete;
            virtual_override& operator=(const virtual_override&) = delete;

          private:
            bool allow{};
            bool force{};
        };

        //! throw if err is a failure. what is a description of what was attempted
        void check(errors::error_code err, const std::string& what) {
            if (!errors::succeeded(err)) {
                throw mantis::runtime_error(what + ": " + errors::mantis_errno(err));
            }
        }

        //! whether both paths lead to the same file, even if it doesn't exist yet
        bool same_file(const std::string& a, const std::string& b) {
            if (a.empty() || b.empty()) {
                return false;
            }
            std::error_code ec;
            if (std::filesystem::equivalent(a, b, ec)) {
                return true;
            }
            const auto path_a = std::filesystem::weakly_canonical(a, ec);
            return !ec && path_a == std::filesystem::weakly_canonical(b, ec) && !ec;
        }

        //! average |sample|^2 of some of the samples, T is the type of I and Q
        template <typename T> double mean_power(const char* data, size_t samples) {
            const size_t step = std::max<size_t>(1, samples / 1024); // more than enough for a level meter
            double sum = 0;
            size_t count = 0;
            for (size_t i = 0; i < samples; i += step, count++) {
                std::complex<T> sample;
                std::memcpy(&sample, data + i * sizeof(sample), sizeof(sample));
                sum += std::norm(std::complex<double>(sample));
            }
            return sum / static_cast<double>(count);
        }

        //! samples per send/receive: small enough for smooth updates at low rates, up to BUFF_SIZE at high ones
        size_t get_block_size(double rate, size_t sample_size) {
            const size_t max = BUFF_SIZE / sample_size;
            return static_cast<size_t>(std::clamp(rate / BLOCKS_PER_SEC, 1.0, static_cast<double>(max)));
        }

        /**
         * @brief set rate, freq and gain, warning about each one the device changed
         * @return actual rate
         */
        double configure(const go::mpipe& pipe, const stream_options& options) {
            const auto warn = [](const std::string& name, double requested, double actual) {
                if (std::abs(requested - actual) > 1e-6 * std::max(1.0, std::abs(requested))) {
                    utils::pwarn("Requested " + name + " " + std::to_string(requested) + ", got " +
                                 std::to_string(actual));
                }
            };
            double rate = 0;
            const auto set = [&](const auto& channels) {
                for (const auto& channel : channels) {
                    rate = channel->set_rate(options.rate);
                    warn("rate", options.rate, rate);
                    warn("freq", options.freq, channel->set_freq(options.freq, std::nullopt));
                    warn("gain", options.gain, channel->set_gain(options.gain));
                }
            };
            set(pipe.get_tx_channels());
            set(pipe.get_rx_channels());
            return rate;
        }
    } // namespace

    dpdk_status get_dpdk_status_safely() {
        std::lock_guard guard(config_lock);
        return mantis::get_dpdk_status();
    }

    std::vector<device> scan(virtual_mode mode, const std::string& radio_addr) {
        std::vector<device> devices;
        std::lock_guard guard(config_lock);

        if (mode != virtual_mode::VIRTUAL_ONLY) {
            if (!radio_addr.empty()) {
                params::msdr_params params;
                params.addr = radio_addr;
                for (auto& found : mantis::find(params)) {
                    devices.push_back({.params = std::move(found)});
                }
            }
            for (auto& params : mantis::find({})) {
                const bool known = std::ranges::any_of(devices, [&](const device& other) {
                    return !params.serial.empty() && other.params.serial == params.serial;
                });
                if (!known) {
                    devices.push_back({.params = std::move(params)});
                }
            }
        }
        if (mode != virtual_mode::HARDWARE_ONLY) {
            for (auto& params : mantis::get_connected()) {
                if (params.is_virtual && params.name != VIRTUAL_NAME) {
                    devices.push_back({.params = std::move(params), .is_virtual = true, .managed = true});
                }
            }
            params::msdr_params params;
            params.name = VIRTUAL_NAME;
            devices.push_back({.params = std::move(params), .is_virtual = true});
        }
        return devices;
    }

    void apply_config(const nlohmann::json& data) {
        std::lock_guard guard(config_lock);
        config::apply(data);
    }

    std::optional<double> parse_number(std::string str) {
        std::erase(str, ' ');
        double scale = 1;
        if (!str.empty()) {
            switch (str.back()) {
            case 'k':
            case 'K':
                scale = 1e3;
                break;
            case 'm':
            case 'M':
                scale = 1e6;
                break;
            case 'g':
            case 'G':
                scale = 1e9;
                break;
            default:
                break;
            }
        }
        if (scale != 1) {
            str.pop_back();
        }
        if (str.empty()) {
            return std::nullopt;
        }

        char* end = nullptr;
        const double value = std::strtod(str.c_str(), &end) * scale;
        if (end != str.c_str() + str.size() || !std::isfinite(value) || value < 0) {
            return std::nullopt;
        }
        return value;
    }

    std::optional<std::vector<size_t>> parse_channels(const std::string& str) {
        std::vector<size_t> channels;
        std::istringstream parts(str + ","); // so that an empty part at the end isn't ignored
        for (std::string part; std::getline(parts, part, ',');) {
            const auto channel = parse_number(part);
            if (!channel || *channel != std::floor(*channel) || *channel > 1000 ||
                std::ranges::find(channels, static_cast<size_t>(*channel)) != channels.end()) {
                return std::nullopt;
            }
            channels.push_back(static_cast<size_t>(*channel));
        }
        return channels;
    }

    std::vector<std::string> get_rx_files(const std::string& filename, const std::vector<size_t>& channels) {
        if (channels.size() == 1) {
            return {filename};
        }
        std::vector<std::string> files;
        for (const size_t channel : channels) {
            std::filesystem::path path(filename);
            path.replace_filename(path.stem().string() + "_ch" + std::to_string(channel) + path.extension().string());
            files.push_back(path.string());
        }
        return files;
    }

    stream::~stream() {
        this->request_stop();
        if (this->thread.joinable()) {
            this->thread.join();
        }
    }

    bool stream::start(stream_options options) {
        {
            std::lock_guard guard(this->lock);
            if (this->stats.current != stream_stats::state::IDLE) {
                return false;
            }
            this->stats = {};
            this->stats.current = stream_stats::state::STARTING;
            this->stats.is_virtual = options.device.is_virtual;
        }
        if (this->thread.joinable()) {
            this->thread.join();
        }

        this->stopping = false;
        this->thread = std::thread([this, options = std::move(options)]() {
            std::string error;
            try {
                this->run(options);
            } catch (const std::exception& e) {
                error = e.what();
            }
            std::lock_guard guard(this->lock);
            this->stats.error = error;
            this->stats.current = stream_stats::state::IDLE;
        });
        return true;
    }

    void stream::request_stop() {
        this->stopping = true;
        std::lock_guard guard(this->lock);
        if (this->stats.current != stream_stats::state::IDLE) {
            this->stats.current = stream_stats::state::STOPPING;
        }
    }

    stream_stats stream::get_stats() const {
        std::lock_guard guard(this->lock);
        return this->stats;
    }

    void stream::running(double actual_rate) {
        std::lock_guard guard(this->lock);
        if (this->stats.current == stream_stats::state::STARTING) {
            this->stats.current = stream_stats::state::RUNNING;
        }
        this->stats.rate = actual_rate;
        this->stats.start = this->next_block = std::chrono::steady_clock::now();
    }

    void stream::add_block(const std::vector<const char*>& buffs, size_t samples, size_t sample_size) {
        if (samples == 0) {
            return;
        }
        double power = 0;
        for (const char* data : buffs) {
            power = std::max(power, sample_size == sizeof(std::complex<float>) ? mean_power<float>(data, samples)
                                                                               : mean_power<double>(data, samples));
        }
        const double level = 10 * std::log10(power);

        std::lock_guard guard(this->lock);
        this->stats.level = std::isfinite(level) ? std::max(level, MIN_LEVEL) : MIN_LEVEL;
        this->stats.samples += samples;
        this->stats.bytes += samples * sample_size * buffs.size();
    }

    void stream::add_problem() {
        std::lock_guard guard(this->lock);
        this->stats.problems++;
    }

    void stream::pace(const stream_options& options, size_t samples) {
        if (!options.device.is_virtual || samples == 0) {
            return;
        }
        this->next_block += std::chrono::duration_cast<std::chrono::steady_clock::duration>(
            std::chrono::duration<double>(static_cast<double>(samples) / options.rate));

        auto now = std::chrono::steady_clock::now();
        if (now - this->next_block > 1s) { // was stuck, don't try to catch up
            this->next_block = now;
        }
        while (now < this->next_block && !this->stopping) {
            std::this_thread::sleep_for(std::min<std::chrono::steady_clock::duration>(this->next_block - now, 50ms));
            now = std::chrono::steady_clock::now();
        }
    }

    void stream::run(const stream_options& options) {
        if (options.filename.empty()) {
            throw mantis::runtime_error("No file selected");
        }
        if (options.rate <= 0) {
            throw mantis::runtime_error("Rate must be positive");
        }
        const bool rx = options.direction == direction::RX;

        params::msdr_params params = options.device.params;
        if (options.device.is_virtual && !options.device.managed) { // only take the ports that we need
            const int count = static_cast<int>(options.channels.size());
            params.tx_channel_count = rx ? 0 : count;
            params.rx_channel_count = rx ? count : 0;
        }

        // close the device once we're done, so that it can be found again. Channels must be gone by then
        struct releaser {
            const params::msdr_params& params;
            bool is_virtual;
            bool armed = false;
            ~releaser() {
                if (!this->armed) {
                    return;
                }
                std::lock_guard guard(config_lock);
                const virtual_override override(this->is_virtual);
                if (const auto err = mantis::release(this->params); !errors::succeeded(err)) {
                    utils::pwarn("Failed to close device: " + errors::mantis_errno(err));
                }
            }
        } release_guard{params, options.device.is_virtual};

        size_t sample_size = 0;
        go::mpipe::sptr pipe;
        {
            std::lock_guard guard(config_lock);
            const virtual_override override(options.device.is_virtual);
            sample_size = utils::get_sample_size();

            if (!options.device.managed) {
                check(mantis::init(1, params), "Could not open device");
                release_guard.armed = true;
            }
            params::pipe_init_params pipe_params;
            pipe_params.source_params = params;
            (rx ? pipe_params.rx_channels : pipe_params.tx_channels) = options.channels;
            errors::error_code err{};
            std::tie(err, pipe) = mantis::open_pipe(pipe_params);
            check(err, options.channels.size() == 1 ? "Could not open channel " + std::to_string(options.channels[0])
                                                    : "Could not open channels");

            auto ports = mantis::get_channel_usage(params).second;
            std::lock_guard stats_guard(this->lock);
            this->stats.ports = std::move(ports);
        }

        const auto files = rx ? get_rx_files(options.filename, options.channels) : std::vector{options.filename};
        for (size_t i = 0; i < options.channels.size(); i++) {
            const auto& actual =
                rx ? pipe->get_rx_channels()[i]->get_params() : pipe->get_tx_channels()[i]->get_params();
            if (actual.is_virtual != options.device.is_virtual) { // should never happen, but must never go unnoticed
                throw mantis::runtime_error("Got a different kind of device than the one selected");
            }
            for (const auto& file : files) {
                if (actual.is_virtual && same_file(actual.filename, file)) {
                    throw mantis::runtime_error("The virtual SDR already uses this file: " + file);
                }
            }
        }

        if (rx) {
            this->receive(options, pipe, sample_size);
        } else {
            this->transmit(options, pipe, sample_size);
        }
    }

    void stream::receive(const stream_options& options, const go::mpipe::sptr& pipe, size_t sample_size) {
        const double rate = configure(*pipe, options);
        const auto filenames = get_rx_files(options.filename, options.channels);
        std::vector<std::ofstream> files;
        for (const auto& filename : filenames) {
            if (!files.emplace_back(filename, std::ios::binary | std::ios::trunc).is_open()) {
                throw mantis::runtime_error("Failed to open file: " + filename);
            }
        }

        const size_t block = get_block_size(options.rate, sample_size);
        std::vector<std::vector<char>> data(files.size(), std::vector<char>(block * sample_size));
        std::vector<char*> buffs;
        for (auto& buff : data) {
            buffs.push_back(buff.data());
        }
        go::mrx_metadata metadata{.start_of_burst = true};

        check(pipe->start(), "Could not start receiving"); // continuous, so that the files have no gaps
        this->running(rate);
        while (!this->stopping) {
            if (!pipe->is_valid()) {
                throw mantis::runtime_error("Device disconnected");
            }
            const size_t received = pipe->receive(buffs, sample_size, block, metadata);

            using rx_code = metadata_errors::mrx_metadata_error_codes;
            if (metadata.code != rx_code::NO_ERROR && metadata.code != rx_code::TIMEOUT) {
                this->add_problem();
            }
            for (size_t i = 0; i < files.size(); i++) {
                if (!files[i].write(buffs[i], static_cast<std::streamsize>(received * sample_size))) {
                    throw mantis::runtime_error("Failed to write to file: " + filenames[i]);
                }
            }
            this->add_block({buffs.begin(), buffs.end()}, received, sample_size);
            this->pace(options, received);
        }

        pipe->stop();
        for (size_t i = 0; i < files.size(); i++) {
            files[i].close();
            if (!files[i]) {
                throw mantis::runtime_error("Failed to write to file: " + filenames[i]);
            }
        }
    }

    void stream::transmit(const stream_options& options, const go::mpipe::sptr& pipe, size_t sample_size) {
        std::error_code ec;
        std::ifstream file(options.filename, std::ios::binary);
        if (!file.is_open() || std::filesystem::is_directory(options.filename, ec)) {
            throw mantis::runtime_error("Failed to open file: " + options.filename);
        }
        const auto file_size = std::filesystem::file_size(options.filename, ec);
        const bool has_size = !ec && file_size > 0;

        const double rate = configure(*pipe, options);
        std::vector<char> buff(get_block_size(options.rate, sample_size) * sample_size);
        go::mtx_metadata metadata{.start_of_burst = true, .end_of_burst = false};
        go::async_mtx_metadata message;
        using tx_code = metadata_errors::async_mtx_metadata_error_codes;

        this->running(rate);
        do {
            file.clear();
            file.seekg(0, std::ios::beg);
            size_t file_samples = 0;

            while (!this->stopping &&
                   (file.read(buff.data(), static_cast<std::streamsize>(buff.size())) || file.gcount() > 0)) {
                const size_t samples = file.gcount() / sample_size; // last read is usually smaller than the buffer
                size_t total_sent = 0;
                while (total_sent < samples && !this->stopping) {
                    if (!pipe->is_valid()) {
                        throw mantis::runtime_error("Device disconnected");
                    }
                    const char* data = buff.data() + total_sent * sample_size;
                    const std::vector<const char*> buffs(options.channels.size(), data); // all send the same
                    const size_t sent = pipe->send(buffs, sample_size, samples - total_sent, metadata);
                    metadata.start_of_burst = false;
                    if (sent == 0) { // no one to send to, don't hog the cpu
                        std::this_thread::sleep_for(10ms);
                    }
                    total_sent += sent;
                    this->add_block(buffs, sent, sample_size);
                    this->pace(options, sent);
                }
                file_samples += total_sent;
                if (has_size) {
                    std::lock_guard guard(this->lock);
                    this->stats.progress =
                        static_cast<double>(file_samples * sample_size) / static_cast<double>(file_size);
                }
                while (errors::succeeded(pipe->recv_async_message(message, 0)) && !this->stopping) {
                    if (message.code != tx_code::BURST_ACK && message.code != tx_code::USER_PAYLOAD) {
                        this->add_problem();
                    }
                }
            }
            if (file_samples == 0 && !this->stopping) {
                throw mantis::runtime_error("No samples in file: " + options.filename);
            }
        } while (options.repeat && !this->stopping);

        // let the sdr know that we're done on purpose, otherwise it's an underflow
        metadata.end_of_burst = true;
        const std::complex<double> nothing{};
        const std::vector<const char*> buffs(options.channels.size(), reinterpret_cast<const char*>(&nothing));
        pipe->send(buffs, sample_size, 0, metadata);

        // closing the device drops whatever it hasn't transmitted yet
        const auto deadline = std::chrono::steady_clock::now() + 2s;
        size_t unfinished = options.channels.size(); // every channel acknowledges on its own
        while (!options.device.is_virtual && unfinished > 0 && std::chrono::steady_clock::now() < deadline) {
            if (errors::succeeded(pipe->recv_async_message(message, 0.1)) && message.code == tx_code::BURST_ACK) {
                unfinished--;
            }
        }
    }
} // namespace mantis::tui
