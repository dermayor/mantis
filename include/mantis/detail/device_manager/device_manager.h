#pragma once

#include <condition_variable>
#include <mantis/config.h>
#include <mantis/detail/utilities/exceptions.h>
#include <mantis/lib/classes/mpipe/mpipe.h>
#include <mantis/lib/classes/msdr/msdr.h>
#include <mantis/lib/classes/msdr/msdr_params.h>
#include <mantis/lib/errors/error_codes.h>
#include <mutex>
#include <thread>
#include <vector>

namespace mantis {
    /**
     * @brief The device_manager is a singleton class that manages all SDR devices
     * connected to the system. It provides methods to init and initialize new SDRs,
     * as well as get tx and rx channels
     * In addition to managing the SDRs, the device_manager also dispatches a
     * monitoring thread that checks the health of the connected SDRs periodically,
     * and invalidates them if they fail the health check. The SDRS do not disappear
     * after failing the healthcheck. All functions are thread safe. All users should validate their channels
     * before using them.
     */
    class device_manager {
      public:
        /**
         * @brief get an instance of the device_manager.
         */
        static device_manager& get_instance();

        /**
         * @brief connect and initialize a requested number of SDRs.
         * @param num number of SDRs to connect and initialize, 0 to init all. Alternatively call init_all
         * @param msdr_params parameters to use for finding and initializing the
         * SDRs
         * @note the function will initialize the first SDRs matching the given
         * msdr_params. Users should be as specific as possible if a specific SDR is
         * desired.
         * @return error_code::SUCCESS if the operation succeeded
         */
        mantis::errors::error_code init(int num, params::msdr_params msdr_params);

        /**
         * @brief init and initialize all supported SDRs connected to the system.
         * @param msdr_params parameters to use for finding and initializing the
         * SDRs.
         * @return error_code::SUCCESS if the operation was successful
         */
        mantis::errors::error_code init_all(params::msdr_params msdr_params);

        /**
         * @brief get a mtx_channel matching the given msdr_params and channel_num.
         * @param msdr_params parameters used to init the relevant SDR
         * @param channel_num the desired tx channel number of the relevant SDR
         * @note the function will attempt to get a tx channel from the FIRST SDR
         * matching the given parameters. It is recommended users pass as many
         * details as possible in the msdr_params
         * @return error_code::SUCCESS and a mtx_channel::sptr if the operation was
         * successful
         * @return error_code::NO_SDRS_CONNECTED and a nullptr if no SDRs are
         * connected
         * @return error_code::INVALID_SDR and a nullptr if the requested SDR was
         * found but invalidated for some reason (disconnected, failed healthcheck,
         * etc...)
         * @return error_code::NO_MATCHING_SDR and a nullptr if no matching SDR was
         * found
         * @return error_code::NO_TX_CHANNELS and a nullptr if the matching SDR has
         * no tx channels available
         * @return error_code::INSUFFICIENT_TX_CHANNELS and a nullptr if the
         * matching SDR has insufficient tx channels available (total channels <
         * channel_num + 1)
         */
        std::pair<errors::error_code, go::mtx_channel::sptr> get_tx_channel(const params::msdr_params& msdr_params,
                                                                            size_t channel_num);

        /**
         * @brief get a mrx_channel matching the given msdr_params and channel_num.
         * @param msdr_params parameters used to init the relevant SDR
         * @param channel_num the desired rx channel number of the relevant SDR
         * @note the function will attempt to get a rx channel from the FIRST SDR
         * matching the given parameters. It is recommended users pass as many
         * details as possible in the msdr_params
         * @return error_code::SUCCESS and a mrx_channel::sptr if the operation was successful
         * @return error_code::NO_SDRS_CONNECTED and a nullptr if no SDRs are
         * connected
         * @return error_code::INVALID_SDR and a nullptr if the requested SDR was
         * found but invalidated for some reason (disconnected, failed healthcheck,
         * etc...)
         * @return error_code::NO_MATCHING_SDR and a nullptr if no matching SDR was found
         * @return error_code::INSUFFICIENT_RX_CHANNELS and a nullptr if the
         * requested channel number is greater than the number of rx channels
         * available on the SDR
         * @return error_code::NO_RX_CHANNELS and a nullptr if the matching SDR has
         * no rx channels available
         * @return error_code::INSUFFICIENT_RX_CHANNELS and a nullptr if the
         * matching SDR has insufficient rx channels available (total rx channels <
         * channel_num + 1)
         */
        std::pair<errors::error_code, go::mrx_channel::sptr> get_rx_channel(const params::msdr_params& msdr_params,
                                                                            size_t channel_num);

        /**
         * @brief open a pipe of channels which all belong to the same sdr, see go::mpipe::open_pipe
         */
        std::pair<errors::error_code, go::mpipe::sptr> open_pipe(const params::pipe_init_params& init_params);

        //! see mantis::get_channel_usage
        std::pair<errors::error_code, sdr_usage> get_channel_usage(const params::msdr_params& msdr_params);

        /**
         * @brief stop managing all SDRs matching the params, closing their devices so that they can be found again
         * @return SUCCESS if anything was released
         * @return NO_SDRS_CONNECTED / NO_MATCHING_SDR if there is nothing to release
         * @return CHANNEL_IN_USE if a matching SDR has a channel which is still held by someone. Nothing is released
         */
        errors::error_code release(const params::msdr_params& msdr_params);

        /**
         * @brief return vector of params of devices connected to the machine NOT managed by mantis
         * @param params parameters to search by
         */
        std::vector<params::msdr_params> find(params::msdr_params params);

        /**
         * @brief return vector of params of devices being managed by mantis
         */
        std::vector<params::msdr_params> get_connected();

        device_manager(const device_manager& other) = delete;
        device_manager(device_manager&& other) = delete;

        device_manager& operator=(const device_manager& other) = delete;
        device_manager& operator=(device_manager&& other) = delete;

      private:
        device_manager();
        ~device_manager();

        /**
         * @brief Uses the mantis-config.json file to configure mantis variables
         * @note the environment variable MANTIS_CONFIG_FILE can be used to
         * specify a different path to the mantis-config.json file. If it isn't set, and there is no
         * file in the default path, default values are used.
         * @throw mantis::runtime_error if the config file is invalid
         */
        void configure();

        void dispatch_monitoring_thread();

        //! check all sdrs, invalidating those which fail
        void check_sdrs();

        static mantis::errors::error_code init_internal(int num, std::vector<go::msdr::sptr>& o_found_sdrs,
                                                        const params::msdr_params& msdr_params);

        /**
         * @brief use the first valid sdr matching the params for which func succeeds
         * @param func called with an msdr, returns a pair of error_code and result
         * @return result of func, or the last error and a nullptr
         */
        template <typename Func> auto with_sdr(const params::msdr_params& msdr_params, Func func);

        std::thread monitoring_thread;
        std::vector<go::msdr::sptr> connected_sdrs{};

        //! protects connected_sdrs (and the static state of the device finders)
        std::mutex lock;

        std::mutex monitoring_lock;
        std::condition_variable monitoring_cv;
        bool running{false};
    };
} // namespace mantis
