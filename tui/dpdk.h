#pragma once

/**
 * @file
 * @brief what the DPDK page of mantis-tui knows and does. Anything that changes the computer is left to
 * scripts/configure_dpdk.sh, which has the checks for it
 */
#include <mantis/mantis.h>
#include <optional>
#include <string>
#include <vector>

namespace mantis::tui {
    //! a network card, as listed by configure_dpdk.sh
    struct network_card {
        std::string pci;       // address, i.e. 0000:01:00.0
        std::string interface; // i.e. enp1s0. Empty while DPDK uses the card
        std::string driver;
        std::string state;       // ready (for DPDK), free, or busy: can't be used
        std::string description; // why it is in that state
    };

    //! everything the page shows
    struct dpdk_info {
        dpdk_status status;
        std::vector<network_card> cards;
        std::string problem; // why there are no cards, if the script couldn't be run
    };

    /**
     * @brief find one of the scripts of mantis: installed ones first, then those of the source that this was built from
     * @return nullopt if there is none, or on macOS where they don't work
     */
    std::optional<std::string> find_script(const std::string& name);

    //! parse the output of configure_dpdk.sh --list. Lines which aren't valid are skipped
    std::vector<network_card> parse_cards(const std::string& output);

    //! run configure_dpdk.sh --list, and check the rest. Takes a moment, and waits for a running scan
    dpdk_info check_dpdk();

    //! shell command which runs script as root. All arguments are quoted, and all of its output goes to stdout
    std::string make_command(const std::string& script, const std::vector<std::string>& args);
} // namespace mantis::tui
