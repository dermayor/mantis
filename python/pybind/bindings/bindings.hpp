#pragma once

#include "mantis/lib/bindings.h"
#include <pybind11/pybind11.h>
#include <pybind11/stl.h>

namespace py = pybind11;

void bind_api_bindings(py::module_& m) {
    // 2. Initialization methods
    m.def("init", &mantis::init, py::arg("num"), py::arg("msdr_params"),
          "Connect and initialize a requested number of SDRs.");

    m.def("init_all", &mantis::init_all, py::arg("msdr_params"),
          "Initialize all supported SDRs connected to the system.");

    // 3. Channel Acquisition (Returns a pair/tuple in Python)
    m.def("get_tx_channel", &mantis::get_tx_channel, py::arg("msdr_params"), py::arg("channel_num"),
          "Returns (error_code, mtx_channel) for the requested SDR and channel.");

    m.def("get_rx_channel", &mantis::get_rx_channel, py::arg("msdr_params"), py::arg("channel_num"),
          "Returns (error_code, mrx_channel) for the requested SDR and channel.");

    // 4. Discovery
    m.def("find", &mantis::find, py::arg("params"), "Returns a list of devices found on the machine.");

    m.def("get_connected", &mantis::get_connected,
          "Returns a list of params of devices currently being managed by mantis.");
}
