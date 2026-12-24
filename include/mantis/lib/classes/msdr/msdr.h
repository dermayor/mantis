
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
#include <mantis/lib/classes/msdr/msdr_control.h>
#include <mantis/lib/driver_specific/interfaces/i_stream_factory.h>

#include <nlohmann/json.hpp>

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

        msdr() = default;

        /**
         * @brief Performs a health check on the sdr. Checks all tx and rx channels.
         * Implementation of the channel healthcheck function in driver specific
         */
        [[nodiscard]] bool health_check();

        //! usage of all channels
        [[nodiscard]] sdr_usage get_usage() const;

        //! must be set by the driver before channels can be taken. See allocator::take_tx_channel
        void set_stream_factory(std::shared_ptr<interfaces::i_stream_factory> factory);

        [[nodiscard]] const std::shared_ptr<interfaces::i_stream_factory>& get_stream_factory() const;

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

        // TODO store control here or in mchannel? how will diff channels communicate? increased communication across
        // each pipe?
      private:
        params::msdr_params sdr_params;
        std::vector<mtx_channel::sptr> tx_channels;
        std::vector<mrx_channel::sptr> rx_channels;
        std::shared_ptr<msdr_control> control;
        std::shared_ptr<interfaces::i_stream_factory> stream_factory;
        std::shared_ptr<std::mutex> stream_lock = std::make_shared<std::mutex>();
        std::atomic<bool> valid{true};
    };
} // namespace mantis::go
