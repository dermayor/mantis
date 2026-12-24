//
// Created by Jon Kler on 3/23/25.
//

#ifndef MANTIS_EXCEPTIONS_H
#define MANTIS_EXCEPTIONS_H

#include <mantis/config.h>
#include <stdexcept>
#include <string>

namespace mantis {
    //! General purpose runtime_error for mantis. All normal operations should be caught and handled with an error code,
    //! this is for fatal errors
    class MANTIS_API runtime_error : public std::runtime_error {
      public:
        explicit runtime_error(const std::string& what = "");
    };
} // namespace mantis
#endif // MANTIS_EXCEPTIONS_H
