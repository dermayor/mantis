#pragma once

#include "eov_storage.hpp"
#include "mantis/mantis.h"
#include <pybind11/pybind11.h>
#include <pybind11/stl.h>

namespace py = pybind11;

void bind_tx_metadata(py::module_& m) {

    // 1. Bind mtx_metadata
    py::class_<mantis::go::mtx_metadata>(m, "mtx_metadata", py::dynamic_attr())
        .def(py::init<>())
        .def_readwrite("timeout", &mantis::go::mtx_metadata::timeout,
                       "in seconds, None to use DEFAULT_TIMEOUT of the config.")
        .def_readwrite("start_of_burst", &mantis::go::mtx_metadata::start_of_burst)
        .def_readwrite("end_of_burst", &mantis::go::mtx_metadata::end_of_burst)

        // Prefer set_time_spec over modifying these directly
        .def_readwrite("has_time_spec", &mantis::go::mtx_metadata::has_time_spec)
        .def_readwrite("time_spec", &mantis::go::mtx_metadata::time_spec)

        .def("set_time_spec", &mantis::go::mtx_metadata::set_time_spec, py::arg("time_spec"),
             "Sets the transmission time and updates the has_time_spec flag.")

        // I honestly have no idea what this does at this time :)!
        // Handling the raw pointer eov_positions for Python
        // It's safer to expose this as a list/vector getter/setter
        .def_property(
            "eov_positions",
            [](const mantis::go::mtx_metadata& self) {
                std::vector<size_t> vec;
                if (self.eov_positions && self.eov_positions_size > 0) {
                    vec.assign(self.eov_positions, self.eov_positions + self.eov_positions_size);
                }
                return vec;
            },
            [](py::object self, std::vector<size_t> values) {
                auto& metadata = self.cast<mantis::go::mtx_metadata&>();
                metadata.eov_positions_size = values.size();
                metadata.eov_positions = store_eov_positions(self, std::move(values));
            });
}