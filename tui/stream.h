#pragma once

/**
 * @file
 * @brief everything mantis-tui does with SDRs. Doesn't know about the ui, so that it can be tested without one
 */
#include <atomic>
#include <chrono>
#include <cstdint>
#include <mantis/mantis.h>
#include <mutex>
#include <nlohmann/json_fwd.hpp>
#include <optional>
#include <string>
#include <thread>
#include <vector>

namespace mantis::tui {
    //! which kinds of SDRs may be used
    enum class virtual_mode { HARDWARE_ONLY, ALLOWED, VIRTUAL_ONLY };

    //! something which can be streamed with
    struct device {
        params::msdr_params params;
        bool is_virtual = false;
        bool managed = false; // already opened by mantis (USE_CONFIG_MSDRS), so not ours to open or close
    };

    /**
     * @brief find everything that can be streamed with in the given mode. May take a few seconds
     * @param radio_addr also look for a radio at this address, unless empty. The only way to find one using DPDK
     * @note virtual SDRs always come last, and are never returned when HARDWARE_ONLY
     */
    std::vector<device> scan(virtual_mode mode, const std::string& radio_addr = "");

    //! mantis::get_dpdk_status, but safe to call while the config changes. Waits for a running scan
    dpdk_status get_dpdk_status_safely();

    //! config::apply, but safe to call during a scan
    void apply_config(const nlohmann::json& data);

    //! parse a non negative number with an optional k/M/G suffix, i.e. 2.4G. nullopt if invalid
    std::optional<double> parse_number(std::string str);

    //! parse channel numbers separated by commas, i.e. "0,1". nullopt if invalid, or if there are duplicates
    std::optional<std::vector<size_t>> parse_channels(const std::string& str);

    /**
     * @brief files that will be received to, one for each channel. A single channel uses the filename as is, otherwise
     * the channel number is added to it, i.e. data_ch0.fc32
     */
    std::vector<std::string> get_rx_files(const std::string& filename, const std::vector<size_t>& channels);

    enum class direction { RX, TX };

    /**
     * @brief everything needed to stream
     * @param device device to use, as returned by scan()
     * @param filename the user's file. Not the one used by a virtual SDR, which is device.params.filename
     * @param rate requested sample rate, must be positive. See stream_stats::rate for the actual one
     * @param channels channels to stream together. When receiving each one has a file of its own, see get_rx_files.
     * When transmitting they all transmit the same file
     * @param repeat start over when the file ends, instead of stopping
     */
    struct stream_options {
        tui::device device;
        tui::direction direction = direction::RX;
        std::string filename; // to receive to / transmit from
        double freq = 100e6;
        double rate = 1e6;
        double gain = 0;
        std::vector<size_t> channels = {0};
        bool repeat = false; // tx only
    };

    //! snapshot of a stream. Counters are kept after it ends, until the next one starts
    struct stream_stats {
        enum class state { IDLE, STARTING, RUNNING, STOPPING };

        state current = state::IDLE;
        bool is_virtual = false;
        uint64_t samples = 0; // of each channel
        uint64_t bytes = 0;
        uint64_t problems = 0;          // overflows, underflows, etc...
        double level = 0;               // of the last block, dBFS. The loudest channel
        double rate = 0;                // actual rate, as set by the device
        std::optional<double> progress; // 0-1 of the file, tx only
        std::chrono::steady_clock::time_point start;
        sdr_usage ports;   // what each port of the device is used for, empty until it is opened
        std::string error; // why the last stream failed, empty if it didn't
    };

    //! streams between a file and an SDR on a thread of its own
    class stream {
      public:
        stream() = default;
        //! stops the stream, and waits for it to end
        ~stream();
        stream(const stream&) = delete;
        stream& operator=(const stream&) = delete;

        //! returns false if already active. Failures are reported by get_stats
        bool start(stream_options options);
        //! doesn't wait, the stream is over once get_stats returns IDLE
        void request_stop();
        //! thread safe, never blocks for long
        [[nodiscard]] stream_stats get_stats() const;

      private:
        //! whole life of a stream: open the device, stream, close it. Throws on failure
        void run(const stream_options& options);
        /**
         * @brief receive to the file until stopped
         * @note the file is only opened, and so overwritten, once the device is ready
         */
        void receive(const stream_options& options, const go::mpipe::sptr& pipe, size_t sample_size);
        /**
         * @brief transmit the file until it ends or stopped
         * @note a real device may still hold samples when the file ends, so waits (up to 2s) for it to finish
         */
        void transmit(const stream_options& options, const go::mpipe::sptr& pipe, size_t sample_size);
        //! mark the stream as running, and start the clock
        void running(double actual_rate);
        /**
         * @brief update counters and level with samples that were just sent/received
         * @param buffs a buffer for each channel
         */
        void add_block(const std::vector<const char*>& buffs, size_t samples, size_t sample_size);
        //! count an overflow, underflow, etc...
        void add_problem();
        //! virtual channels run as fast as they can, so slow them down to the sample rate
        void pace(const stream_options& options, size_t samples);

        mutable std::mutex lock; // guards stats
        stream_stats stats;
        std::atomic<bool> stopping{false};
        std::chrono::steady_clock::time_point next_block; // when the next block is due, used by pace()
        std::thread thread;
    };
} // namespace mantis::tui
