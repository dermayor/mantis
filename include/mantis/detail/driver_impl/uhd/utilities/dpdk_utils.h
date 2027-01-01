#pragma once

#include <mantis/lib/classes/msdr/dpdk_status.h>
#include <mantis/lib/classes/msdr/msdr_params.h>
#include <string>
#include <uhd/types/device_addr.hpp>

/**
 * @file
 * @brief deciding whether an SDR should use DPDK, and whether it can. DPDK itself is only ever used by UHD
 */
namespace mantis::driver_impl::uhd_i {
    //! where the kernel lists hugepages. Only changed by tests
    extern std::string hugepages_dir;

    //! check what DPDK needs. Doesn't start it, as that takes all hugepages until the process exits
    [[nodiscard]] dpdk_status get_dpdk_status();

    //! must be called before telling UHD to use DPDK. From then on this process may be the one that uses the hugepages
    void set_dpdk_started();

    //! whether the user wants DPDK for SDRs that support it: use_dpdk of the params, or the config if it's unset
    [[nodiscard]] bool is_dpdk_requested(const params::msdr_params& params);

    /**
     * @brief whether UHD has a DPDK transport for this device. USB, PCIe and older networked devices don't
     * @param address as returned by uhd::device::find
     */
    [[nodiscard]] bool supports_dpdk(const uhd::device_addr_t& address);

    /**
     * @brief whether to look for the device using DPDK. Only if the user gave its address, as UHD can't discover
     * devices over DPDK. Without an address the usual search still finds USB devices, and networked ones that the
     * kernel can reach
     */
    [[nodiscard]] bool is_dpdk_search(const params::msdr_params& params);
} // namespace mantis::driver_impl::uhd_i
