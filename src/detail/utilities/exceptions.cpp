#include "mantis/detail/utilities/exceptions.h"

mantis::runtime_error::runtime_error(const std::string& what) : std::runtime_error(what) {}
