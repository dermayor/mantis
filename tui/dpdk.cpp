#include "dpdk.h"
#include "../engine/stream.h"
#include <array>
#include <cstdio>
#include <filesystem>
#include <memory>
#include <sstream>
#include <unistd.h>

namespace {
    //! 'text', which the shell takes literally
    std::string quote(const std::string& text) {
        std::string quoted = "'";
        for (const char c : text) {
            quoted += c == '\'' ? std::string("'\\''") : std::string(1, c);
        }
        return quoted + "'";
    }
} // namespace

std::optional<std::string> mantis::tui::find_script(const std::string& name) {
#ifdef __linux__
    for (const std::string dir : {MANTIS_INSTALLED_SCRIPTS, MANTIS_SOURCE_SCRIPTS}) {
        std::error_code ec;
        if (const std::string path = dir + "/" + name; std::filesystem::is_regular_file(path, ec)) {
            return path;
        }
    }
#endif
    return std::nullopt;
}

std::vector<mantis::tui::network_card> mantis::tui::parse_cards(const std::string& output) {
    std::vector<network_card> cards;
    std::istringstream lines(output);
    for (std::string line; std::getline(lines, line);) {
        std::vector<std::string> fields;
        std::istringstream stream(line);
        for (std::string field; std::getline(stream, field, '\t');) {
            fields.push_back(field);
        }
        if (fields.size() == 5) {
            cards.push_back({fields[0], fields[1], fields[2], fields[3], fields[4]});
        }
    }
    return cards;
}

mantis::tui::dpdk_info mantis::tui::check_dpdk() {
    dpdk_info info;
    info.status = engine::get_dpdk_status_safely();
    const auto script = find_script("configure_dpdk.sh");
    if (!script) {
        info.problem = "configure_dpdk.sh wasn't found. It is only available on Linux";
        return info;
    }

    const auto close = [](FILE* file) { pclose(file); };
    const std::unique_ptr<FILE, decltype(close)> process(
        popen(("bash " + quote(*script) + " --list 2>/dev/null").c_str(), "r"), close);
    if (process == nullptr) {
        info.problem = "couldn't run " + *script;
        return info;
    }
    std::string output;
    std::array<char, 1024> buff{};
    while (const size_t size = fread(buff.data(), 1, buff.size(), process.get())) {
        output.append(buff.data(), size);
    }
    info.cards = parse_cards(output);
    if (info.cards.empty()) {
        info.problem = "No network cards found";
    }
    return info;
}

std::string mantis::tui::make_command(const std::string& script, const std::vector<std::string>& args) {
    std::string command = geteuid() == 0 ? "bash " : "sudo bash ";
    command += quote(script);
    for (const auto& arg : args) {
        command += " " + quote(arg);
    }
    return command + " 2>&1";
}
