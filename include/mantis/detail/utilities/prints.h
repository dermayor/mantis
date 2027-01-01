#pragma once

#include <functional>
#include <mantis/config.h>
#include <string>

namespace mantis::utils {
    enum class print_level { INFO, WARNING, ERROR };

    using print_handler = std::function<void(print_level, const std::string&)>;

    /**
     * @brief redirect everything printed by pinfo, pwarn and perror, i.e. to a ui. Pass nullptr to print normally
     * again.
     * @note may be called from any thread. The handler must not print using these functions itself
     */
    void MANTIS_API set_print_handler(print_handler new_handler);

    //! pretty mantis warning print
    void MANTIS_API pwarn(const std::string& warning);

    //! pretty mantis error print
    void MANTIS_API perror(const std::string& error);

    //! pretty mantis info print
    void MANTIS_API pinfo(const std::string& message);

    //! print mantis version info
    void MANTIS_API pversion();
} // namespace mantis::utils
