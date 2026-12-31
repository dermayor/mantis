#pragma once

#include <iosfwd>
#include <mantis/config.h>
#include <optional>
#include <string>

#ifdef M_UHD

#include <uhd/usrp/multi_usrp.hpp>

#endif

#include <mantis/detail/driver_impl/virtual/params/virtual_msdr_params.h>
#include <mantis/lib/errors/error_codes.h>

static constexpr const char* default_sdr_buff_size = "24862979";
static constexpr const char* default_str_param = "";

/* declare all potential sdr params, using an x macro for easy serialization */
#define MSDR_SEARCH_PARAMS                                                                                             \
    PARAM(type, default_str_param)                                                                                     \
    PARAM(serial, default_str_param)                                                                                   \
    PARAM(name, default_str_param)                                                                                     \
    PARAM(product, default_str_param)                                                                                  \
    PARAM(addr, default_str_param)                                                                                     \
    PARAM(fpga, default_str_param)

/* These params are what we will be configuring the sdr to */
#define MSDR_CONFIG_PARAMS                                                                                             \
    PARAM(master_clock_rate, default_str_param)                                                                        \
    PARAM(send_buff_size, default_sdr_buff_size)                                                                       \
    PARAM(recv_buff_size, default_sdr_buff_size)                                                                       \
    PARAM(clock_source, "internal")                                                                                    \
    PARAM(time_source, "internal")                                                                                     \
    PARAM(mgmt_addr, default_str_param)                                                                                \
    PARAM(second_addr, default_str_param)

/* Set by mantis when an SDR is opened, so the results of find don't have them. gpio_pin_num may also be set by users,
 * to give a virtual SDR GPIO pins. For their numbers see msdr_control::get_gpio_pins */
#define MSDR_SPECIFIC_PARAMS                                                                                           \
    PARAM(tx_channel_num, size_t, 0)                                                                                   \
    PARAM(rx_channel_num, size_t, 0)                                                                                   \
    PARAM(is_gpio_capable, bool, 0)                                                                                    \
    PARAM(gpio_pin_num, size_t, 0)                                                                                     \
    PARAM(uses_dpdk, bool, false)

namespace mantis::params {
    /**
     * @brief parse msdr_params::use_dpdk
     * @return nullopt if value is empty, which means to use USE_DPDK of the config
     * @throw mantis::runtime_error if value isn't one of 0, 1, true and false
     */
    MANTIS_API std::optional<bool> parse_use_dpdk(const std::string& value);

    /**
     * @brief msdr_params is a struct that contains all the parameters needed to
     * find, init and configure an SDR.
     * It is given to the device_manager to find and initialize SDRs, as well as
     * used to init and get specific tx/rx channels
     */
    struct MANTIS_API msdr_params : public mantis::params::virtual_msdr_params

    {
// declare params with their default val
#define PARAM(param, default_val) std::string param{default_val};
        MSDR_SEARCH_PARAMS
        MSDR_CONFIG_PARAMS
#undef PARAM
#define PARAM(param, type, default_val) type param{default_val};
        MSDR_SPECIFIC_PARAMS
#undef PARAM

        /**
         * @brief use DPDK for this SDR: 1 or true, 0 or false, or empty to use USE_DPDK of the config. Ignored by SDRs
         * that don't support it.
         * @note uses_dpdk tells whether it actually is used. For the results of find, whether it would be. This one
         * isn't part of get_config_args(), as UHD would enable DPDK even for use_dpdk=0, nor of compare()
         */
        std::string use_dpdk;

        /**
         * @brief returns a string representation of the MSDR_SEARCH_PARAMS that
         * can be used by driver libs to find/init the sdr
         */
        [[nodiscard]] std::string get_find_args() const;

        /**
         * @brief returns a string representation of the MSDR_CONFIG_PARAMS that can
         * be used by driver libs to configure the sdr
         * @return arg string of key=value pairs seperated by ","
         */
        [[nodiscard]] std::string get_config_args() const;

        /**
         * @brief function used to compare params for "equality" will only invalidate the comparison if the specific
         * params has a field differing from the generic params that is not null for example, if the specific params has
         * product set to X310, and the generic params has no product set, the result will be false. However, in the
         * reverse case the result will be true. The goal is to find any sdr that matches the "constraints" of the
         * specific params
         * @param specific specific params
         * @param generic generic params
         */
        [[nodiscard]] static bool compare(const msdr_params& specific, const msdr_params& generic);

#ifdef M_UHD

        /**
         * @brief Forms a msdr_params struct from a uhd::device_addr_t address and
         * the original msdr_params.
         */
        static msdr_params from_uhd_device_addr(uhd::device_addr_t address, const msdr_params& original);

#endif
        /**
         * @brief update new_params with fields from a given string, seperated by custom delimiter
         * @param args string args split by a common delimiter into key=val pairs. for example: "type=b200;name=JonKler"
         * In addition to the msdr params, the virtual params filename, host, port, socket_type, tx_channel_count and
         * rx_channel_count and gpio_pin_num are accepted. Unknown args are ignored with a warning
         * @param new_params params to parse args into
         * @param delimiter delimiter separating the args
         * @return INVALID_ARGUMENT if an arg is malformed (in which case new_params is left untouched)
         */
        static errors::error_code from_str(const std::string& args, params::msdr_params& new_params,
                                           const std::string& delimiter = ";");

        /**
         * @brief friend function to print msdr_params to ostream
         */
        friend MANTIS_API std::ostream& operator<<(std::ostream& stream, const msdr_params& params);
    };
} // namespace mantis::params
