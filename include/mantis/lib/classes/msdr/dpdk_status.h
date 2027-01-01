#pragma once

#include <cstddef>
#include <mantis/config.h>
#include <string>

namespace mantis {
    /**
     * @brief whether DPDK can be used on this computer, and what is missing if not. See get_dpdk_status()
     * @note only covers what can be checked without starting DPDK. The network card and uhd.conf are checked by UHD,
     * once an SDR is opened
     */
    struct MANTIS_API dpdk_status {
        bool enabled = false;       //!< USE_DPDK of the config. Can be overridden by msdr_params::use_dpdk
        bool built = false;         //!< mantis was built with MANTIS_DPDK
        bool uhd_supported = false; //!< the installed UHD was built with DPDK. Depends on the library, not the headers
        size_t hugepages_mb = 0;    //!< memory reserved as hugepages, in MiB. DPDK can't start without any
        std::string version;        //!< version of the DPDK library in use, empty if not built with it
        std::string problem;        //!< the first thing that keeps DPDK from working, empty if there is none

        //! whether everything that can be checked is in place
        [[nodiscard]] bool is_usable() const { return this->problem.empty(); }
    };
} // namespace mantis
