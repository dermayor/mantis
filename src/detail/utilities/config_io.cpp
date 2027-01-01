#include "mantis/detail/utilities/config_io.h"
#include "mantis/detail/utilities/exceptions.h"
#include "mantis/detail/utilities/prints.h"
#include <cmath>
#include <cstdlib>
#include <sys/socket.h>

namespace {
    //! a value for every config variable, starting from the current ones
    struct values {
#define CONFIG_VAR(name, type, default_val) type name = mantis::config::name;
        MANTIS_CONFIG_VARS
#undef CONFIG_VAR
    };

    /**
     * @brief read and validate config variables, without changing them. Variables missing from data keep their current
     * value
     * @throw mantis::runtime_error describing the first problem
     */
    values parse(const nlohmann::json& data) {
        if (!data.is_object()) {
            throw mantis::runtime_error("Invalid config: not a json object");
        }

        values parsed;
#define CONFIG_VAR(name, type, default_val)                                                                            \
    try {                                                                                                              \
        if (data.contains(#name))                                                                                      \
            parsed.name = data.at(#name).get<type>();                                                                  \
    } catch (const nlohmann::json::exception& e) {                                                                     \
        throw mantis::runtime_error(std::string("Failed parsing json field: " #name " - ") + e.what());                \
    }
        MANTIS_CONFIG_VARS
#undef CONFIG_VAR

        const auto require = [](bool condition, const std::string& message) {
            if (!condition) {
                throw mantis::runtime_error("Invalid config: " + message);
            }
        };
        const auto is_mode = [](const std::string& mode) { return mode == "FILE" || mode == "SOCKET"; };

        require(is_mode(parsed.DEFAULT_VIRTUAL_TX_MODE), "DEFAULT_VIRTUAL_TX_MODE must be FILE or SOCKET");
        require(is_mode(parsed.DEFAULT_VIRTUAL_RX_MODE), "DEFAULT_VIRTUAL_RX_MODE must be FILE or SOCKET");
        require(parsed.DEFAULT_VIRTUAL_PORT > 0 && parsed.DEFAULT_VIRTUAL_PORT <= 65535,
                "DEFAULT_VIRTUAL_PORT must be between 1 and 65535");
        require(parsed.SOCKET_TYPE == SOCK_STREAM || parsed.SOCKET_TYPE == SOCK_DGRAM,
                "SOCKET_TYPE must be 1 (TCP) or 2 (UDP)");
        require(parsed.MONITOR_THREAD_SLEEP_TIME > 0, "MONITOR_THREAD_SLEEP_TIME must be positive");
        require(parsed.CPU_SAMPLE_FORMAT == "fc32" || parsed.CPU_SAMPLE_FORMAT == "fc64",
                "CPU_SAMPLE_FORMAT must be fc32 or fc64");
        require(std::isfinite(parsed.DEFAULT_TIMEOUT) && parsed.DEFAULT_TIMEOUT > 0,
                "DEFAULT_TIMEOUT must be a positive number of seconds");
        return parsed;
    }
} // namespace

std::string mantis::config::get_path() {
    if (const char* path = std::getenv("MANTIS_CONFIG_FILE"); path != nullptr) {
        return path;
    }
    const char* home = std::getenv("HOME");
    return std::string(home != nullptr ? home : "") + "/.config/mantis/mantis-config.json";
}

void mantis::config::check(const nlohmann::json& data) { (void)parse(data); }

void mantis::config::apply(const nlohmann::json& data) {
    const values parsed = parse(data);
#define CONFIG_VAR(name, type, default_val) config::name = parsed.name;
    MANTIS_CONFIG_VARS
#undef CONFIG_VAR

    if (config::FORCE_VIRTUAL && !config::ALLOW_VIRTUAL) {
        utils::pwarn("FORCE_VIRTUAL has no effect without ALLOW_VIRTUAL");
    }
}
