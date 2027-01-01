#pragma once

#include <algorithm>
#include <chrono>
#include <iostream>
#include <mantis/config.h>
#include <mantis/detail/driver_impl/virtual/params/virtual_transceiver_properties.h>
#include <mantis/detail/utilities/exceptions.h>
#include <mantis/detail/utilities/time_utils.h>
#include <mantis/lib/classes/metadata/mrx_metadata.h>
#include <mantis/lib/driver_specific/interfaces/i_channel.h>
#include <optional>
#include <string>
#include <thread>

namespace mantis::driver_impl::virtual_i {
    //! channels and waits come one after the other, but the timeout is common to all of them
    class deadline {
      public:
        //! @param timeout in seconds. Anything that isn't positive (or a number) has already passed
        explicit deadline(double timeout)
            : end(clock::now() + std::chrono::duration_cast<clock::duration>(std::chrono::duration<double>(
                                     timeout > 0 ? std::min(timeout, MAX_TIMEOUT_S) : 0.0))) {}

        //! seconds left, never negative
        [[nodiscard]] double left() const {
            return std::max(0.0, std::chrono::duration<double>(this->end - clock::now()).count());
        }

      private:
        using clock = std::chrono::steady_clock;
        static constexpr double MAX_TIMEOUT_S = 3600.0 * 24;

        clock::time_point end;
    };

    //! how waiting for a scheduled time ended
    enum class wait_result {
        ON_TIME, //!< it is time, or there was nothing to wait for
        LATE,    //!< the time had already passed
        STOPPED, //!< streaming was stopped before it was time
    };

    //! seconds until the given system time, negative if it has passed. In that case "L" is printed, like uhd does
    inline double seconds_until(time_tag time) {
        const double seconds_left = (time - time_tag{UNIX_TIME_NOW}).get_real_secs();
        if (seconds_left < 0) {
            std::cerr << "L" << std::flush;
        }
        return seconds_left;
    }

    /**
     * @brief if the metadata of a send or receive has a time spec, wait for it. However long that takes: the timeout
     * only counts from there
     * @return ON_TIME or LATE
     */
    template <typename Metadata> wait_result wait_for_time_spec(const Metadata& metadata) {
        if (!metadata.has_time_spec) {
            return wait_result::ON_TIME;
        }
        const double seconds_left = seconds_until(metadata.time_spec);
        if (seconds_left < 0) {
            return wait_result::LATE;
        }
        std::this_thread::sleep_for(std::chrono::duration<double>(seconds_left));
        return wait_result::ON_TIME;
    }

    //! update metadata after a receive. Late data is still delivered, but is marked as such
    inline void finish_receive(go::mrx_metadata& metadata, bool late, bool received_all) {
        using error_codes = metadata_errors::mrx_metadata_error_codes;
        metadata.code = !received_all ? error_codes::TIMEOUT : late ? error_codes::LATE : error_codes::NO_ERROR;
        metadata.time_spec = time_tag{UNIX_TIME_NOW};
        metadata.has_time_spec = false;
        metadata.start_of_burst = false;
    }

    /**
     * @brief generic virtual channel implementation
     * @tparam ChannelT Channel type (I-rx/i_tx_channel
     */
    template <typename ChannelT> class virtual_channel : public interfaces::i_channel<ChannelT> {
      public:
        virtual_channel(params::msdr_params _params, params::mchannel_params _channel_params)
            : interfaces::i_channel<ChannelT>(std::move(_params), _channel_params) {}

        ~virtual_channel() override = default;

        //! since virtual channel isn't tied to any device, it always returns healthy
        [[nodiscard]] bool healthcheck() override { return true; }

        /**
         * @brief virtual channel time is system-time, so always synced
         * @param time_stamp doesn't actually do anything since the channel only uses system time.
         * The argument is there just to keep the API
         * @return SUCCESS
         */
        mantis::errors::error_code sync(time_tag time_stamp) override { return errors::error_code::SUCCESS; }

        //! return system time now (unix time)
        [[nodiscard]] time_tag get_time_now() override { return {UNIX_TIME_NOW}; }

        //! simulated setting rate, doesn't actually do anything
        double set_rate(double rate) override {
            this->properties.rate = rate;
            return rate;
        }

        //! simulated setting freq, doesn't actually do anything
        double set_freq(double freq, std::optional<double> lo) override {
            this->properties.frequency = freq;
            this->properties.lo = lo;
            return freq;
        }

        //! simulated setting gain, doesn't actually do anything
        double set_gain(double gain) override {
            this->properties.gain = gain;
            return gain;
        }

        //! returns current rate saved in properties
        [[nodiscard]] double get_rate() override { return this->properties.rate; }

        //! returns current freq saved in properties
        [[nodiscard]] double get_freq() override { return this->properties.frequency; }

        //! returns current gain saved in properties
        [[nodiscard]] double get_gain() override { return this->properties.gain; }

        //! returns -1, everything is valid so not applicable
        [[nodiscard]] std::vector<double> get_valid_sample_rates() override {
            return {-1}; // virtual returns some valid sample rates
        }

        //! returns channel properties
        [[nodiscard]] params::virtual_transceiver_properties get_properties() const { return this->properties; }

        //! "sets" clock source
        void set_clock_source(const std::string& clock_source) override {
            this->get_params().clock_source = clock_source;
        }

        //! sets time source
        void set_time_source(const std::string& time_source) override { this->get_params().time_source = time_source; }

        /**
         * @brief "sets" power ref, doesnt actually do anything other than update the params
         * @return {power set, SUCCESS}
         */
        std::pair<double, mantis::errors::error_code> set_power_ref(double power_dbm) override {
            this->properties.power_ref = power_dbm;
            return {this->properties.power_ref, errors::error_code::SUCCESS};
        }

        //! returns current power ref from params
        std::pair<double, mantis::errors::error_code> get_power_ref() override {
            return {this->properties.power_ref, errors::error_code::SUCCESS};
        }

        //! virtual channel so can always set ref
        bool can_set_power_ref() override { return true; }

      protected:
        //! throw if the channel is part of a pipe (or dead), as it can't be streamed on its own
        void validate_not_in_pipe() const {
            const auto usage = this->get_usage();
            if (usage == channel_usage::PIPE || usage == channel_usage::DEAD) {
                throw mantis::runtime_error("Channel " + std::to_string(this->get_channel_num()) +
                                            " is part of a pipe, use the pipe to stream");
            }
        }

        params::virtual_transceiver_properties properties;
        //! for metadata without a timeout. A copy, since the config may change while streaming, and isn't thread safe.
        //! Derived classes update it whenever the channel is taken
        double default_timeout{config::DEFAULT_TIMEOUT};
    };
} // namespace mantis::driver_impl::virtual_i
