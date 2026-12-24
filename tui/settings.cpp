#include "settings.h"
#include "stream.h"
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

        // write to the side and rename, so that the config is never left half written
        std::error_code ec;
        auto target = std::filesystem::weakly_canonical(path, ec); // replace what a symlink points to, not the symlink
        if (ec) {
            target = path;
        }
        std::filesystem::create_directories(target.parent_path(), ec);
        const std::string temp = target.string() + ".tmp";
        {
            std::ofstream file(temp, std::ios::trunc);
            file << data.dump(2) << "\n";
            file.close();
            if (!file) {
                std::filesystem::remove(temp, ec);
                throw mantis::runtime_error("Failed to write " + temp);
            }
        }
        std::filesystem::rename(temp, target, ec);
        if (ec) {
            throw mantis::runtime_error("Failed to write " + path + ": " + ec.message());
        }
        apply_config(data);
    }
} // namespace mantis::tui
