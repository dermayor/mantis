#pragma once

/**
 * @file
 * @brief reading and writing the config file for mantis-tui
 */
#include <deque>
#include <string>

namespace mantis::tui {
    //! a single variable of the config file, in a form which can be edited
    struct setting {
        enum class kind { BOOL, INT, DOUBLE, STRING };

        std::string name;
        kind type;
        bool flag = false; // value of BOOL
        std::string text;  // value of anything else
    };

    //! deque, as the ui holds pointers to the values
    using settings = std::deque<setting>;

    /**
     * @brief read the config file. Variables which aren't in it get their default value
     * @throw mantis::runtime_error if the file is invalid
     */
    settings load_settings(const std::string& path);

    /**
     * @brief validate, apply, and write settings to the config file. Anything else in the file is kept as is
     * @throw mantis::runtime_error if a value is invalid or the file can't be written
     */
    void save_settings(const settings& values, const std::string& path);
} // namespace mantis::tui
