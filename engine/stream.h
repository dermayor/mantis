#pragma once

/**
 * @file
 * @brief streaming between files and SDRs, for mantis-tui and mantis-app. Doesn't know about any ui, so that it can be
 * tested without one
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

namespace mantis::engine {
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

    //! format a number the way parse_number reads it, i.e. 2.4G
    std::string format_number(double value);

    /**
     * @brief what to receive
     * @param channels channels to receive from together. Each one has a file of its own, see get_rx_files
     * @param rate requested sample rate, must be positive. See part_stats::rate for the actual one
     * @param max_bytes stop once this much was written, all files together. nullopt for no limit
     */
    struct rx_options {
        std::vector<size_t> channels = {0};
        double freq = 100e6;
        double rate = 1e6;
        double gain = 0;
        std::string filename;
        std::optional<uint64_t> max_bytes;
    };

    /**
     * @brief what to transmit
     * @param channels channels to transmit on together. They all send the same samples
     * @param rate requested sample rate, must be positive
     * @param cw transmit a constant carrier until stopped, instead of a file
     * @param repeat start over when the file ends, instead of finishing
     */
    struct tx_options {
        std::vector<size_t> channels = {0};
        double freq = 100e6;
        double rate = 1e6;
        double gain = 0;
        std::string filename;
        bool cw = false;
        bool repeat = false;
    };

    /**
     * @brief everything needed to stream. All channels, of both directions, are taken as a single pipe
     * @param device device to use, as returned by scan(). params.filename of a virtual one is what the SDR itself uses,
     * and not the user's file
     * @note streams with the same device share it, as long as they use different channels. The number of channels of a
     * virtual SDR (tx_channel_count, rx_channel_count) has to be given for this. If neither is, the SDR only gets
     * the channels that this stream needs
     */
    struct stream_options {
        engine::device device;
        std::optional<rx_options> rx;
        std::optional<tx_options> tx;
    };

    //! progress of one direction of a stream
    struct part_stats {
        uint64_t samples = 0; // of each channel
        uint64_t bytes = 0;
        uint64_t problems = 0;          // overflows, underflows, etc...
        double level = 0;               // of the last block, dBFS. The loudest channel
        double rate = 0;                // actual rate, as set by the device
        std::optional<double> progress; // 0-1 of the file (tx), or of max_bytes (rx)
        bool finished = false;          // reached the end by itself. The other direction may still be running
    };

    //! snapshot of a stream. Counters are kept after it ends, until the next one starts
    struct stream_stats {
        enum class state { IDLE, STARTING, RUNNING, STOPPING };

        state current = state::IDLE;
        bool is_virtual = false;
        std::optional<part_stats> rx; // only the directions which are streamed
        std::optional<part_stats> tx;
        std::chrono::steady_clock::time_point start; // while running
        double seconds = 0;                          // how long it ran, once it ended
        sdr_usage ports; // what each port of the device was used for when the stream was opened, empty until then
        std::vector<size_t> dead_tx; // channels which are only on because the SDR can't work without them
        std::vector<size_t> dead_rx;
        std::string error; // why the last stream failed, empty if it didn't
    };

    //! streams between files and an SDR on threads of its own, one for each direction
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
        using clock = std::chrono::steady_clock;

        //! whole life of a stream: open the device, stream, close it. Throws on failure
        void run(const stream_options& options);
        /**
         * @brief receive to the files until stopped, or the limit is reached
         * @note the files are only opened, and so overwritten, once the device is ready
         */
        void receive(const rx_options& options, const go::mpipe::sptr& pipe, size_t sample_size, bool is_virtual);
        /**
         * @brief transmit until the file ends or stopped
         * @note a real device may still hold samples when the file ends, so waits (up to 2s) for it to finish
         */
        void transmit(const tx_options& options, const go::mpipe::sptr& pipe, size_t sample_size, bool is_virtual);
        /**
         * @brief update counters and level with samples that were just sent/received
         * @param part which of the stats to update
         * @param buffs a buffer for each channel
         */
        void add_block(std::optional<part_stats> stream_stats::*part, const std::vector<const char*>& buffs,
                       size_t samples, size_t sample_size);
        //! change something in one direction of the stats
        template <typename Func> void update(std::optional<part_stats> stream_stats::*part, Func func);

        mutable std::mutex lock; // guards stats
        stream_stats stats;
        std::atomic<bool> stopping{false};
        std::thread thread;
    };
} // namespace mantis::engine
