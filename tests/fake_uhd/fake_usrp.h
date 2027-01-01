#pragma once

/**
 * @file
 * @brief a usrp made of software, for testing everything above UHD without a radio.
 *
 * fake_usrp.cpp defines uhd::device::find and uhd::usrp::multi_usrp::make, which take precedence over those of libuhd.
 * This way the device finder and drivers are used exactly as they are. It is either compiled into the tests, or
 * preloaded into an unmodified executable (LD_PRELOAD, Linux only).
 *
 * No device is found unless MANTIS_FAKE_USRP is set to b200 (a b210) or x300. Real ones never are.
 *
 * It is a b210 unless MANTIS_FAKE_PRODUCT is set to another product of the b200 series.
 *
 * MANTIS_FAKE_DPDK makes UHD claim that it was built with DPDK. Nothing uses it.
 *
 * It only knows the restrictions that we found in the source of UHD 4.6. Passing here doesn't mean that a real device
 * works.
 */
#include "fake_usrp_base.h"
#include <array>
#include <atomic>
#include <complex>
#include <deque>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

namespace fake {
    class usrp;

    extern uhd::device_addr_t last_find; //!< hint of the last uhd::device::find

    static constexpr size_t CHANNELS = 2; // in each direction
    using sample = std::complex<float>;

    /**
     * @brief samples arrive in real time. The real part of each is its time in samples (mod 65536), so that lost
     * samples can be found, and the imaginary part is the channel number
     */
    class rx_streamer : public uhd::fake_rx_streamer_base {
      public:
        rx_streamer(usrp& _device, std::vector<size_t> _channels) : device(_device), channels(std::move(_channels)) {}

        [[nodiscard]] size_t get_num_channels() const override { return this->channels.size(); }
        [[nodiscard]] size_t get_max_num_samps() const override { return 1000; }
        size_t recv(const buffs_type& buffs, size_t num_samples, uhd::rx_metadata_t& metadata, double timeout,
                    bool one_packet) override;
        void issue_stream_cmd(const uhd::stream_cmd_t& cmd) override;

      private:
        usrp& device;
        const std::vector<size_t> channels;
        bool late = false;
        double start_time = 0;
        double rate = 1;
        size_t received = 0; // since start_time
        size_t left = 0;
    };

    //! accepts samples in real time, and acknowledges every burst
    class tx_streamer : public uhd::fake_tx_streamer_base {
      public:
        //! the last call to send
        struct send_call {
            std::vector<std::vector<sample>> samples; // by index in the streamer
            uhd::tx_metadata_t metadata;
        };

        tx_streamer(usrp& _device, std::vector<size_t> _channels) : device(_device), channels(std::move(_channels)) {}

        [[nodiscard]] size_t get_num_channels() const override { return this->channels.size(); }
        [[nodiscard]] size_t get_max_num_samps() const override { return 1000; }
        size_t send(const buffs_type& buffs, size_t num_samples, const uhd::tx_metadata_t& metadata,
                    double timeout) override;
        bool recv_async_msg(uhd::async_metadata_t& metadata, double timeout) override;

        send_call last;

      private:
        usrp& device;
        const std::vector<size_t> channels;
        double busy_until = 0;
        std::mutex lock; // guards messages
        std::deque<uhd::async_metadata_t> messages;
    };

    class usrp : public uhd::usrp::fake_usrp_base {
      public:
        //! settings of a single channel. Atomic as tests look at them while streaming
        struct channel {
            std::atomic<double> rate{1e6}, freq{0}, gain{0};
        };

        usrp(const uhd::device_addr_t& _address, bool _is_b200);

        const uhd::device_addr_t address; //!< what the device was opened with

        //! the device that was last opened, nullptr if it was closed
        static std::shared_ptr<usrp> get();

        //! number of channels which are on, in both directions
        size_t count_active();

        //! the most recently created streamer, nullptr if it's gone
        std::shared_ptr<tx_streamer> get_last_tx();

        std::array<channel, CHANNELS> tx, rx;
        std::atomic<int> streaming{0}; // rx streamers which weren't told to stop

        uhd::rx_streamer::sptr get_rx_stream(const uhd::stream_args_t& args) override;
        uhd::tx_streamer::sptr get_tx_stream(const uhd::stream_args_t& args) override;
        size_t get_rx_num_channels() override { return CHANNELS; }
        size_t get_tx_num_channels() override { return CHANNELS; }
        uhd::time_spec_t get_time_now(size_t) override;
        void set_clock_source(const std::string&, size_t) override {}
        void set_time_source(const std::string&, size_t) override {}

        void set_rx_rate(double rate, size_t num) override { this->rx.at(num).rate = rate; }
        void set_tx_rate(double rate, size_t num) override { this->tx.at(num).rate = rate; }
        double get_rx_rate(size_t num) override { return this->rx.at(num).rate; }
        double get_tx_rate(size_t num) override { return this->tx.at(num).rate; }
        uhd::tune_result_t set_rx_freq(const uhd::tune_request_t& request, size_t num) override;
        uhd::tune_result_t set_tx_freq(const uhd::tune_request_t& request, size_t num) override;
        double get_rx_freq(size_t num) override { return this->rx.at(num).freq; }
        double get_tx_freq(size_t num) override { return this->tx.at(num).freq; }
        void set_rx_gain(double gain, const std::string&, size_t num) override { this->rx.at(num).gain = gain; }
        void set_tx_gain(double gain, const std::string&, size_t num) override { this->tx.at(num).gain = gain; }
        double get_rx_gain(const std::string&, size_t num) override { return this->rx.at(num).gain; }
        double get_tx_gain(const std::string&, size_t num) override { return this->tx.at(num).gain; }
        //! a call to set_gpio_attr
        struct gpio_call {
            std::string attr;
            uint32_t value, mask;
            bool operator==(const gpio_call&) const = default;
        };

        //! forget earlier calls, and return them
        std::vector<gpio_call> take_gpio_calls();

        std::atomic<uint32_t> gpio_out{0}, gpio_ddr{0}; //!< state of the pins
        std::atomic<uint32_t> gpio_in{0};               //!< what is connected to the inputs, set by tests
        std::atomic<bool> gpio_fails{false};            //!< all calls throw
        std::vector<std::string> gpio_src;              //!< radio that each pin of an x300 is connected to

        //! like UHD this reads, changes and writes without a lock, so calls from several threads undo each other
        void set_gpio_attr(const std::string& bank, const std::string& attr, uint32_t value, uint32_t mask,
                           size_t) override;
        uint32_t get_gpio_attr(const std::string& bank, const std::string& attr, size_t) override;
        std::vector<std::string> get_gpio_src(const std::string& bank, size_t) override;
        void set_gpio_src(const std::string& bank, const std::vector<std::string>& src, size_t) override;

        uhd::gain_range_t get_tx_gain_range(const std::string&, size_t) override {
            return uhd::gain_range_t(-10, 80, 1); // not {}, which newer versions of UHD take as a list of gains
        }

      private:
        //! throw if uhd wouldn't allow the streamer that was just created, or if its channels are already being
        //! streamed
        void validate(size_t new_channels);

        std::mutex gpio_lock; // guards gpio_calls only
        std::vector<gpio_call> gpio_calls;

        const bool is_b200;
        const double master_clock_rate; // 0 for automatic
        std::mutex lock;                // guards the streamers
        std::vector<std::pair<std::vector<size_t>, std::weak_ptr<rx_streamer>>> rx_streamers;
        std::vector<std::pair<std::vector<size_t>, std::weak_ptr<tx_streamer>>> tx_streamers;
    };
} // namespace fake
