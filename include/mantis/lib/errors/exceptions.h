#pragma once

#include <exception>
#include <mantis/config.h>
#include <string>

namespace mantis {
//! General purpose runtime_error for mantis. All normal operations should be caught and handled
//! with an error code, this is for fatal errors
class MANTIS_API runtime_error : public std::exception {
public:
    explicit runtime_error(std::string what = "");
    [[nodiscard]] const char* what() const noexcept override;

private:
    const std::string message;
};
}  // namespace mantis
