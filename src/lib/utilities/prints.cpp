//
// Created by Jon Kler on 6/5/25.
//

#include "mantis/lib/utilities/prints.h"
#include "mantis/version.h"

#include <iostream>

void mantis::utils::pwarn(const std::string& warning) {
    std::cerr << "\o{33}[33m[WARNING] [MANTIS] " << warning << "\o{33}[0m\n";
}

void mantis::utils::perror(const std::string& error) {
    std::cerr << "\o{33}[31m[ERROR] [MANTIS] " << error << "\o{33}[0m\n";
}

void mantis::utils::pinfo(const std::string& message) {
    std::cout << "\o{33}[32m[INFO] [MANTIS] " << message << "\o{33}[0m\n";
}

void mantis::utils::pdebug([[maybe_unused]] std::string_view message) {
#ifndef NDEBUG
    std::cout << "\o{33}[36m[DEBUG] [MANTIS] " << message << "\o{33}[0m\n";
#endif
}

void mantis::utils::pversion() {
    std::cout << "\o{33}[32m[MANTIS VERSION] " << MANTIS_VERSION << "\o{33}[0m" << std::endl;
}
