#pragma once

#include <mantis/config.h>
#include <nlohmann/json.hpp>
#include <string>

namespace mantis::config {
    //! path of the config file: MANTIS_CONFIG_FILE env var if set, ~/.config/mantis/mantis-config.json otherwise
    std::string MANTIS_API get_path();

    /**
     * @brief check config without applying it
     * @throw mantis::runtime_error describing the first problem
     */
    void MANTIS_API check(const nlohmann::json& data);

    //! check config, and if valid set all config variables which are given in it. All or nothing. throws like check()
    void MANTIS_API apply(const nlohmann::json& data);
} // namespace mantis::config
