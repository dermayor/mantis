#pragma once

#include "mantis/mantis.h"
#include "mchannel.hpp"
#include <pybind11/pybind11.h>

namespace py = pybind11;

void bind_rx_channel(py::module_& m) {
    auto rx = py::class_<mantis::go::mrx_channel, std::shared_ptr<mantis::go::mrx_channel>>(m, "mrx_channel");
    rx.def(
        "receive",
        [](mantis::go::mrx_channel& self, py::buffer b, mantis::go::mrx_metadata& meta) -> size_t {
            /* Request a buffer descriptor from Python (e.g. a NumPy array) */
            py::buffer_info info = request_contiguous(b, true);

            /* info.size is total elements, info.itemsize is size of one T (e.g. 8 for complex float) */
            /* We use the buffer's internal count to determine how many samples to read */
            py::gil_scoped_release release; // blocking
            return self.receive(static_cast<char*>(info.ptr), info.itemsize, info.size, meta);
        },
        py::arg("buffer"), py::arg("metadata"),
        "receive(buffer: buffer, metadata: mantis.mrx_metadata) -> int\n\nReturns number of samples received, errors "
        "can be read from metadata.code");
    rx.def("start", &mantis::go::mrx_channel::start, py::arg("start_time") = py::none(),
           py::call_guard<py::gil_scoped_release>(),
           "Receive continuously: from now on no samples are lost between calls to receive.");
    rx.def("stop", &mantis::go::mrx_channel::stop, py::call_guard<py::gil_scoped_release>(),
           "Stop receiving continuously, dropping samples which weren't received yet.");
    bind_common_channel_methods(rx);
}