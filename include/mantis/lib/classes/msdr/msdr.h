
//
// Created by Jon Kler on 4/7/25.
//

#pragma once

#include <atomic>
#include <memory>
#include <mutex>
#include <vector>

#include <mantis/config.h>
#include <mantis/lib/classes/mchannel/mrx_channel.h>
#include <mantis/lib/classes/mchannel/mtx_channel.h>
#include <mantis/lib/driver_specific/interfaces/i_gpio.h>
#include <mantis/lib/driver_specific/interfaces/i_stream_factory.h>

#include <nlohmann/json.hpp>

namespace mantis::gpio {
    class gpio_bank;
}

namespace mantis::go {
    /**
     * @brief Generic, driver agnostic SDR class. This class is intended only
     * for internal mantis usage. Users may set all sdr parameters through an mrx/mtx_channel
     */
    class msdr {
      public:
        using sptr = std::shared_ptr<msdr>;

        /**
         * @brief constructs msdr through msdr_params. Only moves the params,
         * actual channels are given in the relevant <driver>_device_finder functions.
         */
        explicit msdr(params::msdr_params _params);

        /**
         * constructs msdr through json (used for virtual msdrs)
         */
        explicit msdr(const nlohmann::json& msdr_json);

        /**
         * constructs custom msdr (used for virtual msdrs)
         */
        msdr(params::msdr_params _params, size_t _tx_channel_count, size_t _rx_channel_count);

        /**
         * constructs custom msdr with GPIO (used for virtual msdrs)
         * @param _gpio_pin_num number of virtual GPIO pins, up to 32. Sets the param with the same name
         * @throw mantis::runtime_error if there are too many
         */
        msdr(params::msdr_params _params, size_t _tx_channel_count, size_t _rx_channel_count, size_t _gpio_pin_num);

        msdr();

        //! GPIO pins that are still in use become inputs
        ~msdr();

        /**
         * @brief Performs a health check on the sdr. Checks all tx and rx channels.
         * Implementation of the channel healthcheck function in driver specific
         */
        [[nodiscard]] bool health_check();

        //! usage of all channels and GPIO pins
        [[nodiscard]] sdr_usage get_usage() const;

        //! must be set by the driver before channels can be taken. See allocator::take_tx_channel
        void set_stream_factory(std::shared_ptr<interfaces::i_stream_factory> factory);

        [[nodiscard]] const std::shared_ptr<interfaces::i_stream_factory>& get_stream_factory() const;

        /**
         * @brief set the GPIO pins of the SDR, updating is_gpio_capable and gpio_pin_num in the params. Must be called
         * by the driver before channels can be taken. Without it the SDR has no GPIO
         * @param driver may be a nullptr
         */
        void set_gpio(interfaces::i_gpio::uptr driver);

        //! tracks the GPIO pins. Never a nullptr, even if there are none
        [[nodiscard]] const std::shared_ptr<gpio::gpio_bank>& get_gpio_bank() const;

        //! held while channels are taken and released
        [[nodiscard]] std::shared_ptr<std::mutex> get_stream_lock() const;

        /**
         * @brief Invalidates the msdr and all its channels.
         * @note This DOES NOT DELETE THE SDR pointer. The pointer will still exist
         * but should not be used. Users should ensure channels are valid before use
         * by calling th i_channel::is_valid() function.
         */
        void invalidate();

        /**
         * @brief Checks if the msdr is valid.
         * @return true if the msdr is valid, false otherwise
         */
        [[nodiscard]] bool is_valid() const;

        /**
         * @brief Gets the msdr_params for this msdr.
         */
        [[nodiscard]] params::msdr_params get_params() const;

        //! update channel counts in the params according to the actual channels. Call after adding channels
        void update_channel_counts();

        /**
         * @brief Get a reference to the connected mtx_channels vector.
         */
        [[nodiscard]] std::vector<mtx_channel::sptr>& get_tx_channels();

        /**
         * @brief Get a reference to the connected mrx_channels vector.
         */
        [[nodiscard]] std::vector<mrx_channel::sptr>& get_rx_channels();

      private:
        params::msdr_params sdr_params;
        std::vector<mtx_channel::sptr> tx_channels;
        std::vector<mrx_channel::sptr> rx_channels;
        std::shared_ptr<gpio::gpio_bank> gpio_bank;
        std::shared_ptr<interfaces::i_stream_factory> stream_factory;
        std::shared_ptr<std::mutex> stream_lock = std::make_shared<std::mutex>();
        std::atomic<bool> valid{true};
    };
} // namespace mantis::go
