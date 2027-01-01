#include "mantis/detail/driver_impl/uhd/utilities/dpdk_utils.h"
#include <atomic>
#include <filesystem>
#include <fstream>
#include <set>
#include <uhd/build_info.hpp>

#ifdef M_DPDK
#include <rte_version.h>
#endif

std::string mantis::driver_impl::uhd_i::hugepages_dir = "/sys/kernel/mm/hugepages";

namespace {
    std::atomic<bool> started{false}; // UHD was told to use DPDK, by this process

    /**
     * @brief MiB of hugepages of all sizes
     * @param file nr_hugepages for all of them, or free_hugepages
     */
    size_t get_hugepages_mb(const std::string& file) {
        namespace fs = std::filesystem;
        size_t total_kb = 0;
        std::error_code ec;
        for (fs::directory_iterator it(mantis::driver_impl::uhd_i::hugepages_dir, ec), end; !ec && it != end;
             it.increment(ec)) {
            static const std::string prefix = "hugepages-"; // hugepages-2048kB
            const std::string name = it->path().filename().string();
            size_t count = 0;
            if (name.starts_with(prefix) && std::ifstream(it->path() / file) >> count) {
                total_kb += count * std::strtoul(name.c_str() + prefix.size(), nullptr, 10);
            }
        }
        return total_kb / 1024;
    }
} // namespace

mantis::dpdk_status mantis::driver_impl::uhd_i::get_dpdk_status() {
    dpdk_status status;
    status.enabled = config::USE_DPDK;
    status.uhd_supported = uhd::build_info::enabled_components().find("DPDK") != std::string::npos;
    status.hugepages_mb = get_hugepages_mb("nr_hugepages");
#ifdef M_DPDK
    status.built = true;
    status.version = rte_version();
#endif

    if (!status.built) {
#ifdef __linux__
        status.problem = "mantis was built without DPDK, build it using -DMANTIS_DPDK=ON";
#else
        status.problem = "DPDK is only available on Linux"; // cmake refuses MANTIS_DPDK elsewhere
#endif
    } else if (!status.uhd_supported) {
        status.problem = "the installed UHD was built without DPDK, see scripts/install_dpdk.sh";
    } else if (status.hugepages_mb == 0) {
        status.problem = "no hugepages are reserved, see scripts/configure_dpdk.sh";
    } else if (!started && get_hugepages_mb("free_hugepages") == 0) {
        // UHD tries to start DPDK once for every kind of device. Without free pages the first one fails, and the second
        // never returns (seen with UHD 4.6 and DPDK 23.11)
        status.problem =
            "all hugepages are in use by other programs, or by files of ones that crashed (/dev/hugepages)";
    }
    return status;
}

void mantis::driver_impl::uhd_i::set_dpdk_started() { started = true; }

bool mantis::driver_impl::uhd_i::is_dpdk_requested(const params::msdr_params& params) {
    return params::parse_use_dpdk(params.use_dpdk).value_or(config::USE_DPDK);
}

bool mantis::driver_impl::uhd_i::supports_dpdk(const uhd::device_addr_t& address) {
    static const std::set<std::string> types = {"x300", "x4xx", "n3xx"};
    const std::string type = address.get("type", "");
    if (address.has_key("resource")) { // x300 over PCIe
        return false;
    }
    // the e310 is an e3xx too, but only the e320 has a fast enough port
    return types.contains(type) || (type == "e3xx" && address.get("product", "").starts_with("e320"));
}

bool mantis::driver_impl::uhd_i::is_dpdk_search(const params::msdr_params& params) {
    if (params.addr.empty() || !is_dpdk_requested(params)) {
        return false;
    }
    uhd::device_addr_t address;
    address["type"] = params.type;
    address["product"] = params.product;
    return params.type.empty() || params.type == "e3xx" || supports_dpdk(address);
}
