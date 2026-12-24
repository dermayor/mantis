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