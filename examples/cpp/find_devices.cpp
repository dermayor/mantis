#include <boost/program_options.hpp>
#include <iostream>
#include <mantis/mantis.h>

#include <mantis/detail/utilities/exceptions.h>
#include <mantis/detail/utilities/prints.h> // This should NOT be included by third party users

namespace po = boost::program_options;

static std::string program_description = "Find all connected devices matching arguments.";

int main(int argc, char** argv) {
    po::options_description desc(program_description + "\nOptions");
    desc.add_options()("help,h", "produce help message")("args", po::value<std::string>(),
                                                         "device args str. Leave empty to find all");

    po::variables_map vm;
    po::store(po::parse_command_line(argc, argv, desc), vm);

    if (vm.count("help")) {
        std::cout << desc << "\n";
        return EXIT_SUCCESS;
    }

    po::notify(vm);

    mantis::utils::pversion();

    mantis::params::msdr_params params{};
    if (vm.count("args")) {
        if (!mantis::errors::succeeded(mantis::params::msdr_params::from_str(vm["args"].as<std::string>(), params))) {
            throw mantis::runtime_error("Could not parse arg string: " + vm["args"].as<std::string>());
        }
    }

    auto found_devices = mantis::find(params);

    if (found_devices.empty()) {
        std::cout << "No Devices Found\n";
        return EXIT_SUCCESS;
    }

    size_t i = 0;
    for (const auto& device_params : found_devices) {
        std::cout << "=================================\n";
        std::cout << "Mantis Device " << i++ << "\n";
        std::cout << "=================================\n";
        std::cout << device_params << std::endl;
        std::cout << "\n\n";
    }

    return EXIT_SUCCESS;
}
