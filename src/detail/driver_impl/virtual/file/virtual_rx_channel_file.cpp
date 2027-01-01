#include "mantis/detail/driver_impl/virtual/file/virtual_rx_channel_file.h"
#include "mantis/detail/utilities/prints.h"
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <thread>

//! don't let callers that receive in a loop spin when there is nothing to receive
static constexpr double MAX_NO_DATA_SLEEP_S = 0.1;

mantis::driver_impl::virtual_i::virtual_rx_channel_file::virtual_rx_channel_file(
    params::msdr_params _params, params::mchannel_params _channel_params)
    : virtual_rx_channel(std::move(_params), _channel_params) {

    if (!this->open_file()) {
        utils::pwarn("Failed to open file: " + this->get_params().filename + ", will retry on receive");
    }
}

bool mantis::driver_impl::virtual_i::virtual_rx_channel_file::open_file() {
    const auto& filename = this->get_params().filename;
    std::error_code ec;
    // a directory can be opened, but not read
    if (!this->input_file.is_open() && !std::filesystem::is_directory(filename, ec)) {
        this->input_file.clear();
        this->input_file.open(filename, std::ios::binary | std::ios::in);
    }
    return this->input_file.is_open();
}

size_t mantis::driver_impl::virtual_i::virtual_rx_channel_file::read(char* data, size_t sample_size, size_t num_samples,
                                                                     double timeout) {
    const size_t bytes_needed = sample_size * num_samples;
    size_t total_read = 0;

    if (bytes_needed > 0 && this->open_file()) {
        bool from_start = this->input_file.tellg() == std::streampos(0);
        while (total_read < bytes_needed) {
            this->input_file.read(data + total_read, static_cast<std::streamsize>(bytes_needed - total_read));
            size_t bytes_read = this->input_file.gcount();
            bytes_read -= bytes_read % sample_size; // drop partial samples at the end of the file
            total_read += bytes_read;

            if (total_read == bytes_needed) {
                break;
            }
            if (from_start && bytes_read == 0) { // not even a single sample in the whole file
                break;
            }
            this->input_file.clear();
            this->input_file.seekg(0, std::ios::beg);
            from_start = true;
        }
        this->input_file.clear();
        if (total_read < bytes_needed) {
            this->input_file.seekg(0, std::ios::beg);
        }
    }

    if (total_read == 0 && bytes_needed > 0) {
        const double sleep = std::isnan(timeout) ? 0.0 : std::clamp(timeout, 0.0, MAX_NO_DATA_SLEEP_S);
        std::this_thread::sleep_for(std::chrono::duration<double>(sleep));
    }
    return total_read / sample_size;
}
