#include "settings.h"
#include "../engine/files.h"
#include "../engine/stream.h"
#include <charconv>
#include <filesystem>
#include <fstream>
#include <mantis/detail/utilities/config_io.h>
#include <mantis/detail/utilities/exceptions.h>
#include <nlohmann/json.hpp>

namespace mantis::tui {
    namespace {
        //! one overload for each type used by MANTIS_CONFIG_VARS
        setting make_setting(const char* name, bool value) {
            return {.name = name, .type = setting::kind::BOOL, .flag = value, .text = ""};
        }
        setting make_setting(const char* name, int value) {
            return {.name = name, .type = setting::kind::INT, .text = std::to_string(value)};
        }
        setting make_setting(const char* name, double value) { // the way json writes it: 0.1, and not 0.100000
            return {.name = name, .type = setting::kind::DOUBLE, .text = nlohmann::json(value).dump()};
        }
        setting make_setting(const char* name, const std::string& value) {
            return {.name = name, .type = setting::kind::STRING, .text = value};
        }

        /**
         * @brief read and validate the config file
         * @return ordered, so that saving doesn't shuffle the user's file. Empty object if there is no such file
         * @throw mantis::runtime_error if it exists but can't be read, or is invalid
         */
        nlohmann::ordered_json read_config(const std::string& path) {
            std::ifstream file(path);
            if (!file.is_open()) {
                if (std::filesystem::exists(path)) { // don't treat as empty, saving would lose what's in there
                    throw mantis::runtime_error("Failed to open " + path);
                }
                return nlohmann::ordered_json::object();
            }
            try {
                auto data = nlohmann::ordered_json::parse(file);
                config::check(data);
                return data;
            } catch (const nlohmann::json::exception& e) {
                throw mantis::runtime_error("Failed to parse " + path + ": " + e.what());
            }
        }
    } // namespace

    settings load_settings(const std::string& path) {
        const auto data = read_config(path);
        settings values;
#define CONFIG_VAR(name, type, default_val) values.push_back(make_setting(#name, data.value<type>(#name, default_val)));
        MANTIS_CONFIG_VARS
#undef CONFIG_VAR
        return values;
    }

    void save_settings(const settings& values, const std::string& path) {
        auto data = read_config(path);
        for (const auto& value : values) {
            if (value.type == setting::kind::BOOL) {
                data[value.name] = value.flag;
            } else if (value.type == setting::kind::STRING) {
                data[value.name] = value.text;
            } else if (value.type == setting::kind::DOUBLE) {
                // not from_chars, as the standard library of macOS doesn't have it for doubles
                const auto number = nlohmann::ordered_json::parse(value.text, nullptr, false);
                if (!number.is_number()) {
                    throw mantis::runtime_error(value.name + " must be a number");
                }
                data[value.name] = number;
            } else {
                int number{};
                const char* end = value.text.data() + value.text.size();
                const auto [ptr, err] = std::from_chars(value.text.data(), end, number);
                if (err != std::errc{} || ptr != end) {
                    throw mantis::runtime_error(value.name + " must be a whole number");
                }
                data[value.name] = number;
            }
        }
        config::check(data);

        engine::write_file_safely(path, data.dump(2) + "\n");
        engine::apply_config(data);
    }
} // namespace mantis::tui
