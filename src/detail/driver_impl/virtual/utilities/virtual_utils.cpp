#include <atomic>
#include <filesystem>
#include <mantis/detail/driver_impl/virtual/file/virtual_rx_channel_file.h>
#include <mantis/detail/driver_impl/virtual/file/virtual_tx_channel_file.h>
#include <mantis/detail/driver_impl/virtual/socket/virtual_rx_channel_socket.h>
#include <mantis/detail/driver_impl/virtual/socket/virtual_tx_channel_socket.h>
#include <mantis/detail/driver_impl/virtual/utilities/virtual_utils.h>
#include <mantis/detail/utilities/exceptions.h>

namespace {
    using namespace mantis;

    constexpr const char* FILE_MODE = "FILE";
    constexpr const char* SOCKET_MODE = "SOCKET";

    //! next port for channels which weren't given one. DEFAULT_VIRTUAL_PORT itself must stay as configured
    int get_next_default_port() {
        static std::atomic<int> ports_used{0};
        return config::DEFAULT_VIRTUAL_PORT + ports_used++;
    }

    void fill_default_filename(params::msdr_params& params, const std::string& rx_tx, size_t channel_num,
                               size_t curr_init) {
        if (params.filename.empty()) {
            params.filename =
                config::BASE_FILENAME + driver_impl::virtual_i::get_formatted_filename(rx_tx, channel_num, curr_init);
        }
    }

    void fill_default_socket_params(params::msdr_params& params) {
        if (params.socket_params.host.empty()) {
            params.socket_params.host = config::DEFAULT_VIRTUAL_HOST;
        }
        if (params.socket_params.port == params::msocket_params::UNSET) {
            params.socket_params.port = get_next_default_port();
        }
        if (params.socket_params.type == params::msocket_params::UNSET) {
            params.socket_params.type = config::SOCKET_TYPE;
        }
    }

    //! make the channel according to its mode, after filling in everything which wasn't specified
    template <typename Channel, typename FileChannel, typename SocketChannel>
    typename Channel::sptr make_channel(const std::string& mode, params::msdr_params params, const std::string& rx_tx,
                                        size_t channel_num, size_t curr_init) {
        const params::mchannel_params channel_params{.channel_num = channel_num};
        if (mode == FILE_MODE) {
            fill_default_filename(params, rx_tx, channel_num, curr_init);
            return std::make_shared<FileChannel>(std::move(params), channel_params);
        }
        if (mode == SOCKET_MODE) {
            fill_default_socket_params(params);
            return std::make_shared<SocketChannel>(std::move(params), channel_params);
        }
        throw mantis::runtime_error("Unsupported " + rx_tx + " operating mode: " + mode);
    }

    //! find out mode of channel from the params, and make sure channels of the same sdr don't share files/ports
    std::string specialize_params(params::msdr_params& params, const std::string& rx_tx, size_t channel_num,
                                  int channel_count, const std::string& default_mode) {
        if (!params.filename.empty()) { // filename overrides everything
            if (channel_count > 1) {
                std::filesystem::path path(params.filename);
                path.replace_filename(path.stem().string() + "_" + rx_tx + "_channel_" + std::to_string(channel_num) +
                                      path.extension().string());
                params.filename = path.string();
            }
            return FILE_MODE;
        }

        if (!params.socket_params.host.empty() || params.socket_params.port != params::msocket_params::UNSET) {
            if (channel_count > 1 && params.socket_params.port != params::msocket_params::UNSET) {
                params.socket_params.port += static_cast<int>(channel_num);
            }
            return SOCKET_MODE;
        }

        return default_mode;
    }

    std::string parse_channel_json(const nlohmann::json& data, params::msdr_params& params,
                                   const std::string& default_mode) {
        params.filename = data.value("FILENAME", "");
        params.socket_params.host = data.value("HOST", "");
        params.socket_params.port = data.value("PORT", params::msocket_params::UNSET);
        return data.value("MODE", default_mode);
    }

    constexpr auto make_tx = make_channel<go::mtx_channel, driver_impl::virtual_i::virtual_tx_channel_file,
                                          driver_impl::virtual_i::virtual_tx_channel_socket>;
    constexpr auto make_rx = make_channel<go::mrx_channel, driver_impl::virtual_i::virtual_rx_channel_file,
                                          driver_impl::virtual_i::virtual_rx_channel_socket>;
} // namespace

mantis::go::mrx_channel::sptr mantis::driver_impl::virtual_i::virtual_mrx_channel_from_json(
    const nlohmann::json& data, params::msdr_params base_params, size_t channel_num, size_t curr_init) {
    const auto mode = parse_channel_json(data, base_params, config::DEFAULT_VIRTUAL_RX_MODE);
    return make_rx(mode, std::move(base_params), "rx", channel_num, curr_init);
}

mantis::go::mtx_channel::sptr mantis::driver_impl::virtual_i::virtual_mtx_channel_from_json(
    const nlohmann::json& data, params::msdr_params base_params, size_t channel_num, size_t curr_init) {
    const auto mode = parse_channel_json(data, base_params, config::DEFAULT_VIRTUAL_TX_MODE);
    return make_tx(mode, std::move(base_params), "tx", channel_num, curr_init);
}

mantis::go::mtx_channel::sptr mantis::driver_impl::virtual_i::make_virtual_mtx_channel(params::msdr_params params,
                                                                                       size_t channel_num,
                                                                                       size_t curr_init) {
    const auto mode =
        specialize_params(params, "tx", channel_num, params.tx_channel_count, config::DEFAULT_VIRTUAL_TX_MODE);
    return make_tx(mode, std::move(params), "tx", channel_num, curr_init);
}

mantis::go::mrx_channel::sptr mantis::driver_impl::virtual_i::make_virtual_mrx_channel(params::msdr_params params,
                                                                                       size_t channel_num,
                                                                                       size_t curr_init) {
    const auto mode =
        specialize_params(params, "rx", channel_num, params.rx_channel_count, config::DEFAULT_VIRTUAL_RX_MODE);
    return make_rx(mode, std::move(params), "rx", channel_num, curr_init);
}

std::string mantis::driver_impl::virtual_i::get_formatted_filename(const std::string& rx_tx, size_t channel_num,
                                                                   size_t curr_init) {
    return "_" + rx_tx + "_channel_" + std::to_string(channel_num) + "_init_" + std::to_string(curr_init) +
           config::FILE_EXTENSION;
}
