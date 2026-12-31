#include "stream.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <exception>
#include <filesystem>
#include <fstream>
#include <mantis/detail/utilities/config_io.h>
#include <mantis/detail/utilities/exceptions.h>
#include <mantis/detail/utilities/general.h>
#include <mantis/detail/utilities/prints.h>
#include <map>
#include <nlohmann/json.hpp>
#include <sstream>
#include <unistd.h>

using namespace std::chrono_literals;

namespace mantis::engine {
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

        //! warn if the device changed a value
        void warn_if_changed(const std::string& name, double requested, double actual) {
            if (std::abs(requested - actual) > 1e-6 * std::max(1.0, std::abs(requested))) {
                utils::pwarn("Requested " + name + " " + format_number(requested) + ", got " + format_number(actual));
            }
        }

        /**
         * @brief set rate, freq and gain of all channels of one direction
         * @param options rx_options or tx_options
         * @return actual rate
         */
        template <typename Channels, typename Options>
        double configure(const Channels& channels, const Options& options) {
            double rate = 0;
            for (const auto& channel : channels) {
                rate = channel->set_rate(options.rate);
                warn_if_changed("rate", options.rate, rate);
                warn_if_changed("freq", options.freq, channel->set_freq(options.freq, std::nullopt));
                warn_if_changed("gain", options.gain, channel->set_gain(options.gain));
            }
            return rate;
        }

        /**
         * @brief an SDR which is open for as long as this exists. Shared by everyone in this process who asks for the
         * same one: the first opens it, the last closes it so that it can be found again
         * @note channels must be gone before this is
         */
        class open_sdr {
          public:
            /**
             * @brief open it, unless someone did already. config_lock must be held
             * @throw mantis::runtime_error if it can't be opened
             */
            explicit open_sdr(const device& _device) : sdr(_device), key(make_key(_device)) {
                if (!this->sdr.managed && users[this->key] == 0) {
                    const virtual_override override(this->sdr.is_virtual);
                    if (const auto err = mantis::init(1, this->sdr.params); !errors::succeeded(err)) {
                        users.erase(this->key);
                        check(err, "Could not open device");
                    }
                }
                users[this->key]++;
            }
            ~open_sdr() {
                // the count and the device change together, so that no one can open it while it is being closed
                std::lock_guard guard(config_lock);
                if (--users[this->key] > 0) {
                    return;
                }
                users.erase(this->key);
                if (this->sdr.managed) {
                    return;
                }
                const virtual_override override(this->sdr.is_virtual);
                if (const auto err = mantis::release(this->sdr.params); !errors::succeeded(err)) {
                    utils::pwarn("Failed to close device: " + errors::mantis_errno(err));
                }
            }
            open_sdr(const open_sdr&) = delete;
            open_sdr& operator=(const open_sdr&) = delete;

          private:
            //! the same for devices that are the same one. Has everything that tells one from another
            static std::string make_key(const device& device) {
                const auto& params = device.params;
                nlohmann::json key = {device.is_virtual,
                                      device.managed,
                                      params.type,
                                      params.serial,
                                      params.name,
                                      params.addr,
                                      params.filename,
                                      params.socket_params.host,
                                      params.socket_params.port,
                                      params.socket_params.type,
                                      params.tx_channel_count,
                                      params.rx_channel_count};
                return key.dump(-1, ' ', false, nlohmann::json::error_handler_t::replace);
            }

            static inline std::map<std::string, size_t> users; // by key. Guarded by config_lock

            device sdr;
            std::string key;
        };

        //! virtual channels run as fast as they can, so slow them down to the sample rate
        class pacer {
          public:
            pacer(bool _enabled, double _rate, const std::atomic<bool>& _stopping)
                : enabled(_enabled), rate(_rate), stopping(_stopping) {}

            //! call after every block. Returns early if stopped
            void wait(size_t samples) {
                if (!this->enabled || samples == 0) {
                    return;
                }
                this->next_block += std::chrono::duration_cast<std::chrono::steady_clock::duration>(
                    std::chrono::duration<double>(static_cast<double>(samples) / this->rate));

                auto now = std::chrono::steady_clock::now();
                if (now - this->next_block > 1s) { // was stuck, don't try to catch up
                    this->next_block = now;
                }
                while (now < this->next_block && !this->stopping) {
                    std::this_thread::sleep_for(
                        std::min<std::chrono::steady_clock::duration>(this->next_block - now, 50ms));
                    now = std::chrono::steady_clock::now();
                }
            }

          private:
            const bool enabled;
            const double rate;
            const std::atomic<bool>& stopping;
            std::chrono::steady_clock::time_point next_block = std::chrono::steady_clock::now(); // when it is due
        };

        //! buffer full of a constant (1, 0), which is a carrier at the frequency of the channel
        std::vector<char> make_cw(size_t samples, size_t sample_size) {
            std::vector<char> buff(samples * sample_size);
            const auto fill = [&](auto sample) {
                for (size_t i = 0; i < samples; i++) {
                    std::memcpy(buff.data() + i * sizeof(sample), &sample, sizeof(sample));
                }
            };
            if (sample_size == sizeof(std::complex<float>)) {
                fill(std::complex<float>{1, 0});
            } else {
                fill(std::complex<double>{1, 0});
            }
            return buff;
        }

        //! throw if there is something wrong with one direction, before anything is opened
        template <typename Options> void validate(const Options& options, bool needs_file) {
            if (needs_file && options.filename.empty()) {
                throw mantis::runtime_error("No file selected");
            }
            if (!(options.rate > 0)) {
                throw mantis::runtime_error("Rate must be positive");
            }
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

    std::string format_number(double value) {
        std::string suffix;
        for (const auto& [name, scale] : {std::pair{"G", 1e9}, std::pair{"M", 1e6}, std::pair{"k", 1e3}}) {
            if (std::abs(value) >= scale) {
                value /= scale;
                suffix = name;
                break;
            }
        }
        std::array<char, 64> buff{};
        std::snprintf(buff.data(), buff.size(), "%.12g", value);
        return buff.data() + suffix;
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
            if (options.rx) {
                this->stats.rx.emplace();
            }
            if (options.tx) {
                this->stats.tx.emplace();
            }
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
            if (this->stats.start != clock::time_point{}) {
                this->stats.seconds = std::chrono::duration<double>(clock::now() - this->stats.start).count();
            }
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

    template <typename Func> void stream::update(std::optional<part_stats> stream_stats::*part, Func func) {
        std::lock_guard guard(this->lock);
        func(*(this->stats.*part));
    }

    void stream::add_block(std::optional<part_stats> stream_stats::*part, const std::vector<const char*>& buffs,
                           size_t samples, size_t sample_size) {
        if (samples == 0) {
            return;
        }
        double power = 0;
        for (const char* data : buffs) {
            power = std::max(power, sample_size == sizeof(std::complex<float>) ? mean_power<float>(data, samples)
                                                                               : mean_power<double>(data, samples));
        }
        const double level = 10 * std::log10(power);

        this->update(part, [&](part_stats& stats) {
            stats.level = std::isfinite(level) ? std::max(level, MIN_LEVEL) : MIN_LEVEL;
            stats.samples += samples;
            stats.bytes += samples * sample_size * buffs.size();
        });
    }

    void stream::run(const stream_options& options) {
        if (!options.rx && !options.tx) {
            throw mantis::runtime_error("Nothing to do");
        }
        if (options.rx) {
            validate(*options.rx, true);
        }
        if (options.tx) {
            validate(*options.tx, !options.tx->cw);
            // before anything is received, as that overwrites files. Only looks, as opening a named pipe has side
            // effects
            std::error_code ec;
            if (const auto& file = options.tx->filename;
                !options.tx->cw && (std::filesystem::is_directory(file, ec) || ::access(file.c_str(), R_OK) != 0)) {
                throw mantis::runtime_error("Failed to open file: " + file);
            }
        }
        const auto rx_channels = options.rx ? options.rx->channels : std::vector<size_t>{};
        const auto tx_channels = options.tx ? options.tx->channels : std::vector<size_t>{};

        device device = options.device;
        auto& params = device.params;
        if (device.is_virtual && !device.managed && params.tx_channel_count < 0 && params.rx_channel_count < 0) {
            params.tx_channel_count = static_cast<int>(tx_channels.size()); // only the ports that we need
            params.rx_channel_count = static_cast<int>(rx_channels.size());
        }

        size_t sample_size = 0;
        std::optional<open_sdr> sdr; // before the pipe, as the channels have to be gone first
        go::mpipe::sptr pipe;
        {
            std::lock_guard guard(config_lock);
            const virtual_override override(device.is_virtual);
            sample_size = utils::get_sample_size();
            sdr.emplace(device);

            params::pipe_init_params pipe_params;
            pipe_params.source_params = params;
            pipe_params.rx_channels = rx_channels;
            pipe_params.tx_channels = tx_channels;
            errors::error_code err{};
            std::tie(err, pipe) = mantis::open_pipe(pipe_params);
            check(err, "Could not open channels");

            auto ports = mantis::get_channel_usage(params).second;
            std::lock_guard stats_guard(this->lock);
            this->stats.ports = std::move(ports);
            this->stats.dead_tx = pipe->get_dead_tx_channels();
            this->stats.dead_rx = pipe->get_dead_rx_channels();
        }

        std::vector<std::string> files;
        if (options.rx) {
            files = get_rx_files(options.rx->filename, rx_channels);
        }
        if (options.tx && !options.tx->cw) {
            files.push_back(options.tx->filename);
        }
        const auto check_channels = [&](const auto& channels) {
            for (const auto& channel : channels) {
                const auto actual = channel->get_params();
                if (actual.is_virtual != device.is_virtual) { // should never happen, but must never go unnoticed
                    throw mantis::runtime_error("Got a different kind of device than the one selected");
                }
                for (const auto& file : files) {
                    if (actual.is_virtual && same_file(actual.filename, file)) {
                        throw mantis::runtime_error("The virtual SDR already uses this file: " + file);
                    }
                }
            }
        };
        check_channels(pipe->get_rx_channels());
        check_channels(pipe->get_tx_channels());
        if (options.rx && options.tx && !options.tx->cw) {
            for (const auto& file : get_rx_files(options.rx->filename, rx_channels)) {
                if (same_file(file, options.tx->filename)) {
                    throw mantis::runtime_error("Can't receive to the file that is transmitted: " + file);
                }
            }
        }

        // from a single thread, as drivers ask for
        const double tx_rate = options.tx ? configure(pipe->get_tx_channels(), *options.tx) : 0;
        const double rx_rate = options.rx ? configure(pipe->get_rx_channels(), *options.rx) : 0;

        // the first failure ends both directions, as half a mission is rarely what was meant
        std::exception_ptr failure;
        std::mutex failure_lock;
        const auto guarded = [&](auto func) {
            try {
                func();
            } catch (...) {
                std::lock_guard guard(failure_lock);
                if (failure == nullptr) {
                    failure = std::current_exception();
                }
                this->stopping = true;
            }
        };

        {
            std::lock_guard guard(this->lock);
            if (this->stats.current == stream_stats::state::STARTING) {
                this->stats.current = stream_stats::state::RUNNING;
            }
            this->stats.start = clock::now();
            if (this->stats.tx) {
                this->stats.tx->rate = tx_rate;
            }
            if (this->stats.rx) {
                this->stats.rx->rate = rx_rate;
            }
        }
        std::thread tx_thread;
        if (options.tx) {
            tx_thread = std::thread(
                [&]() { guarded([&]() { this->transmit(*options.tx, pipe, sample_size, device.is_virtual); }); });
        }
        if (options.rx) {
            guarded([&]() { this->receive(*options.rx, pipe, sample_size, device.is_virtual); });
        }
        if (tx_thread.joinable()) {
            tx_thread.join();
        }
        if (failure != nullptr) {
            std::rethrow_exception(failure);
        }
    }

    void stream::receive(const rx_options& options, const go::mpipe::sptr& pipe, size_t sample_size, bool is_virtual) {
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
        pacer pacer(is_virtual, options.rate, this->stopping);
        const uint64_t max_samples = options.max_bytes ? *options.max_bytes / (sample_size * files.size()) : 0;
        uint64_t total = 0;

        check(pipe->start(), "Could not start receiving"); // continuous, so that the files have no gaps
        while (!this->stopping && (!options.max_bytes || total < max_samples)) {
            if (!pipe->is_valid()) {
                throw mantis::runtime_error("Device disconnected");
            }
            const size_t wanted = options.max_bytes ? std::min<uint64_t>(block, max_samples - total) : block;
            const size_t received = pipe->receive(buffs, sample_size, wanted, metadata);
            total += received;

            using rx_code = metadata_errors::mrx_metadata_error_codes;
            if (metadata.code != rx_code::NO_ERROR && metadata.code != rx_code::TIMEOUT) {
                this->update(&stream_stats::rx, [](part_stats& stats) { stats.problems++; });
            }
            for (size_t i = 0; i < files.size(); i++) {
                if (!files[i].write(buffs[i], static_cast<std::streamsize>(received * sample_size))) {
                    throw mantis::runtime_error("Failed to write to file: " + filenames[i]);
                }
            }
            this->add_block(&stream_stats::rx, {buffs.begin(), buffs.end()}, received, sample_size);
            if (max_samples > 0) {
                this->update(&stream_stats::rx, [&](part_stats& stats) {
                    stats.progress = static_cast<double>(total) / static_cast<double>(max_samples);
                });
            }
            pacer.wait(received);
        }

        pipe->stop();
        for (size_t i = 0; i < files.size(); i++) {
            files[i].close();
            if (!files[i]) {
                throw mantis::runtime_error("Failed to write to file: " + filenames[i]);
            }
        }
        const bool finished = options.max_bytes && total >= max_samples;
        this->update(&stream_stats::rx, [&](part_stats& stats) { stats.finished = finished; });
    }

    void stream::transmit(const tx_options& options, const go::mpipe::sptr& pipe, size_t sample_size, bool is_virtual) {
        go::mtx_metadata metadata{.start_of_burst = true, .end_of_burst = false};
        go::async_mtx_metadata message;
        using tx_code = metadata_errors::async_mtx_metadata_error_codes;
        pacer pacer(is_virtual, options.rate, this->stopping);

        //! send a whole block on all channels, as send may time out before doing so. Stops early if asked to
        const auto send_all = [&](const char* data, size_t samples) {
            size_t total = 0;
            while (total < samples && !this->stopping) {
                if (!pipe->is_valid()) {
                    throw mantis::runtime_error("Device disconnected");
                }
                const std::vector<const char*> buffs(options.channels.size(), data + total * sample_size);
                const size_t sent = pipe->send(buffs, sample_size, samples - total, metadata);
                metadata.start_of_burst = false;
                if (sent == 0) { // no one to send to, don't hog the cpu
                    std::this_thread::sleep_for(10ms);
                }
                total += sent;
                this->add_block(&stream_stats::tx, buffs, sent, sample_size);
                pacer.wait(sent);
            }
            while (errors::succeeded(pipe->recv_async_message(message, 0)) && !this->stopping) {
                if (message.code != tx_code::BURST_ACK && message.code != tx_code::USER_PAYLOAD) {
                    this->update(&stream_stats::tx, [](part_stats& stats) { stats.problems++; });
                }
            }
            return total;
        };

        const size_t block = get_block_size(options.rate, sample_size);
        if (options.cw) {
            const auto buff = make_cw(block, sample_size);
            while (!this->stopping) {
                send_all(buff.data(), block);
            }
        } else {
            std::error_code ec;
            std::ifstream file(options.filename, std::ios::binary);
            if (!file.is_open() || std::filesystem::is_directory(options.filename, ec)) {
                throw mantis::runtime_error("Failed to open file: " + options.filename);
            }
            const auto file_size = std::filesystem::file_size(options.filename, ec);
            const bool has_size = !ec && file_size > 0;

            std::vector<char> buff(block * sample_size);
            do {
                file.clear();
                file.seekg(0, std::ios::beg);
                size_t file_samples = 0;
                while (!this->stopping &&
                       (file.read(buff.data(), static_cast<std::streamsize>(buff.size())) || file.gcount() > 0)) {
                    file_samples += send_all(buff.data(), file.gcount() / sample_size); // the last read is smaller
                    if (has_size) {
                        this->update(&stream_stats::tx, [&](part_stats& stats) {
                            stats.progress =
                                static_cast<double>(file_samples * sample_size) / static_cast<double>(file_size);
                        });
                    }
                }
                if (file_samples == 0 && !this->stopping) {
                    throw mantis::runtime_error("No samples in file: " + options.filename);
                }
            } while (options.repeat && !this->stopping);
        }
        const bool finished = !this->stopping;

        // let the sdr know that we're done on purpose, otherwise it's an underflow
        metadata.end_of_burst = true;
        const std::complex<double> nothing{};
        const std::vector<const char*> buffs(options.channels.size(), reinterpret_cast<const char*>(&nothing));
        pipe->send(buffs, sample_size, 0, metadata);

        // closing the device drops whatever it hasn't transmitted yet
        const auto deadline = clock::now() + 2s;
        size_t unfinished = options.channels.size(); // every channel acknowledges on its own
        while (!is_virtual && unfinished > 0 && clock::now() < deadline) {
            if (errors::succeeded(pipe->recv_async_message(message, 0.1)) && message.code == tx_code::BURST_ACK) {
                unfinished--;
            }
        }
        this->update(&stream_stats::tx, [&](part_stats& stats) { stats.finished = finished; });
    }
} // namespace mantis::engine
