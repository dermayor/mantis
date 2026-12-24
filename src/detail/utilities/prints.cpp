#include "mantis/detail/utilities/prints.h"
#include "mantis/version.h"
#include <iostream>
#include <mutex>

//! guards handler, as anything may print from any thread
static std::mutex handler_lock;
static mantis::utils::print_handler handler;

//! returns true if the message was handled
static bool handle(mantis::utils::print_level level, const std::string& message) {
    std::lock_guard guard(handler_lock);
    if (handler) {
        handler(level, message);
        return true;
    }
    return false;
}

void mantis::utils::set_print_handler(print_handler new_handler) {
    std::lock_guard guard(handler_lock);
    handler = std::move(new_handler);
}

void mantis::utils::pwarn(const std::string& warning) {
    if (!handle(print_level::WARNING, warning)) {
        std::cerr << "\033[33m[MANTIS][WARNING] " << warning << "\033[0m" << std::endl;
    }
}

void mantis::utils::perror(const std::string& error) {
    if (!handle(print_level::ERROR, error)) {
        std::cerr << "\033[31m[MANTIS][ERROR] " << error << "\033[0m" << std::endl;
    }
}

void mantis::utils::pinfo(const std::string& message) {
    if (!handle(print_level::INFO, message)) {
        std::cout << "\033[32m[MANTIS][INFO] " << message << "\033[0m" << std::endl;
    }
}

void mantis::utils::pversion() { std::cout << "\033[32m[MANTIS VERSION] " << MANTIS_VERSION << "\033[0m" << std::endl; }
