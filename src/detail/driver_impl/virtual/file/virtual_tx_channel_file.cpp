#include "mantis/detail/driver_impl/virtual/file/virtual_tx_channel_file.h"
#include "mantis/detail/utilities/exceptions.h"
#include "mantis/detail/utilities/prints.h"
#include <filesystem>

mantis::driver_impl::virtual_i::virtual_tx_channel_file::virtual_tx_channel_file(
    params::msdr_params _params, params::mchannel_params _channel_params)
    : virtual_tx_channel(std::move(_params), _channel_params) {

    const auto directory = std::filesystem::path(this->get_params().filename).parent_path();
    std::error_code ec;
    if (!directory.empty() && !std::filesystem::is_directory(directory, ec)) {
        throw mantis::runtime_error("No such directory: " + directory.string());
    }
}

size_t mantis::driver_impl::virtual_i::virtual_tx_channel_file::write(const char* data, size_t sample_size,
                                                                      size_t num_samples, double) {
    if (!this->output_file.is_open()) {
        this->output_file.clear();
        this->output_file.open(this->get_params().filename, std::ios::binary | std::ios::out | std::ios::trunc);
    }

    this->output_file.write(data, static_cast<std::streamsize>(sample_size * num_samples));
    if (!this->output_file) {
        if (!this->warned) {
            utils::perror("Failed to write to file: " + this->get_params().filename);
            this->warned = true;
        }
        return 0;
    }
    this->output_file.flush(); // whoever reads the file should see everything that was "sent"
    return num_samples;
}
