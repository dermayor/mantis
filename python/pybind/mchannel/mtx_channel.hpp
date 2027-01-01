#pragma once

#include "mantis/mantis.h"
#include "mchannel.hpp"
#include <pybind11/pybind11.h>

namespace py = pybind11;

void bind_tx_channel(py::module_& m) {
    // 2. TX Channel Binding
    auto tx = py::class_<mantis::go::mtx_channel, std::shared_ptr<mantis::go::mtx_channel>>(m, "mtx_channel");
    tx.def(
          "send",
          [](mantis::go::mtx_channel& self, py::buffer b, mantis::go::mtx_metadata& meta) -> size_t {
              py::buffer_info info = request_contiguous(b, false);
              py::gil_scoped_release release; // blocking
              return self.send(static_cast<const char*>(info.ptr), info.itemsize, info.size, meta);
          },
          py::arg("buffer"), py::arg("metadata"),
          "send(buffer: buffer, metadata: mantis.mtx_metadata) -> int\n\nReturns number of samples sent.")

        .def(
            "recv_async_message",
            [](mantis::go::mtx_channel& self, mantis::go::async_mtx_metadata& msg,
               std::optional<double> timeout) {
                py::gil_scoped_release release; // blocking
                return self.recv_async_message(msg, timeout.value_or(mantis::config::DEFAULT_TIMEOUT));
            },
            py::arg("message"), py::arg("timeout") = py::none(),
            "recv_async_message(message: mantis.async_mtx_metadata, timeout: float | None = None) -> "
            "errors.error_code\n\nReturns TIMEOUT if there was no message. Without a timeout (in seconds) "
            "DEFAULT_TIMEOUT of the config is used.");
    bind_common_channel_methods(tx);
}