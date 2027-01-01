#pragma once

#include "mantis/mantis.h"
#include <pybind11/pybind11.h>
#include <sstream>

namespace py = pybind11;

void bind_msdr_params(py::module_& m) {
    py::class_<mantis::params::msdr_params> cl(
        m, "msdr_params", "struct that contains all the parameters needed to find, init, and configure an SDR.");

    cl.def(py::init<>())
        .def("get_find_args", &mantis::params::msdr_params::get_find_args)
        .def("get_config_args", &mantis::params::msdr_params::get_config_args);

#define PARAM(name, default_val) cl.def_readwrite(#name, &mantis::params::msdr_params::name);

    MSDR_SEARCH_PARAMS
    MSDR_CONFIG_PARAMS

#undef PARAM

#define PARAM(name, type, default_val) cl.def_readwrite(#name, &mantis::params::msdr_params::name);
    MSDR_SPECIFIC_PARAMS
#undef PARAM

    cl.def_readwrite("use_dpdk", &mantis::params::msdr_params::use_dpdk,
                     "1 or 0 to use DPDK or not, empty to use USE_DPDK of the config. uses_dpdk is the result");

    py::class_<mantis::dpdk_status>(m, "dpdk_status", "whether DPDK can be used, and what is missing if not")
        .def_readonly("enabled", &mantis::dpdk_status::enabled, "USE_DPDK of the config")
        .def_readonly("built", &mantis::dpdk_status::built, "mantis was built with DPDK")
        .def_readonly("uhd_supported", &mantis::dpdk_status::uhd_supported, "the installed UHD was built with DPDK")
        .def_readonly("hugepages_mb", &mantis::dpdk_status::hugepages_mb, "memory reserved for DPDK, in MiB")
        .def_readonly("version", &mantis::dpdk_status::version, "version of DPDK, empty if not built with it")
        .def_readonly("problem", &mantis::dpdk_status::problem, "what keeps DPDK from working, empty if nothing does")
        .def("is_usable", &mantis::dpdk_status::is_usable);

    // virtual params
    py::class_<mantis::params::msocket_params>(m, "msocket_params", "socket params of virtual SDRs")
        .def(py::init<>())
        .def_readwrite("host", &mantis::params::msocket_params::host)
        .def_readwrite("port", &mantis::params::msocket_params::port)
        .def_readwrite("type", &mantis::params::msocket_params::type);

    cl.def_readonly("is_virtual", &mantis::params::msdr_params::is_virtual)
        .def_readwrite("filename", &mantis::params::msdr_params::filename)
        .def_readwrite("socket_params", &mantis::params::msdr_params::socket_params)
        .def_readwrite("tx_channel_count", &mantis::params::msdr_params::tx_channel_count)
        .def_readwrite("rx_channel_count", &mantis::params::msdr_params::rx_channel_count);

    // 3. Add the static methods
    cl.def_static("compare", &mantis::params::msdr_params::compare, py::arg("specific"), py::arg("generic"));

    cl.def_static(
        "from_str",
        [](const std::string& args, const std::string& delimiter) {
            mantis::params::msdr_params p;
            auto err = mantis::params::msdr_params::from_str(args, p, delimiter);
            return py::make_tuple(err, p);
        },
        py::arg("args"), py::arg("delimiter") = ";");

    cl.def("__repr__", [](const mantis::params::msdr_params& p) {
        std::stringstream ss;
        ss << p;
        return ss.str();
    });
}