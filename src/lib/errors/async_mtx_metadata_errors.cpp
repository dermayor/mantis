//
// Created by Jon Kler on 6/8/25.
//

#include <mantis/lib/errors/async_mtx_metadata_errors.h>

const std::unordered_map<mantis::metadata_errors::async_mtx_metadata_error_codes, std::string>&
mantis::metadata_errors::get_mtx_metadata_err_code_map() {

    static const std::unordered_map<mantis::metadata_errors::async_mtx_metadata_error_codes, std::string> err_map = {
        {async_mtx_metadata_error_codes::BURST_ACK, "Burst Successfully transmitted"},
        {async_mtx_metadata_error_codes::BUFFER_UNDERFLOW, "Underflow, Not receiving samples fast enough"},
        {async_mtx_metadata_error_codes::SEQ_ERROR, "Packet loss between host and device"},
        {async_mtx_metadata_error_codes::LATE, "Packet was Late, expired timespec"},
        {async_mtx_metadata_error_codes::UNDERFLOW_IN_PACKET, "Underflow in packet"},
        {async_mtx_metadata_error_codes::SEQ_ERROR_IN_BURST, "Packet loss in burst"},
        {async_mtx_metadata_error_codes::USER_PAYLOAD, "Custom user payload"}};
    return err_map;
}

std::string mantis::metadata_errors::mantis_errno(async_mtx_metadata_error_codes err) {
    const auto& map = get_mtx_metadata_err_code_map();
    if (const auto it = map.find(err); it != map.end()) {
        return it->second;
    }

    // codes are bit flags, so this may be several of them masked together
    const int raw = static_cast<int>(err);
    int remaining = raw;
    std::string message;
    for (int bit = 0x1; bit <= 0x40; bit <<= 1) {
        if (remaining & bit) {
            message += (message.empty() ? "" : " | ") + map.at(static_cast<async_mtx_metadata_error_codes>(bit));
            remaining &= ~bit;
        }
    }

    if (message.empty() || remaining != 0) {
        return "Unknown async metadata code: " + std::to_string(raw);
    }
    return message;
}
