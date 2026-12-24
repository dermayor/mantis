#pragma once

#include <memory>
#include <pybind11/pybind11.h>
#include <vector>

namespace py = pybind11;

//! the metadata structs only hold a pointer, so keep the array alive for as long as the (python) metadata object is
inline size_t* store_eov_positions(const py::object& metadata, std::vector<size_t> values) {
    auto storage = std::make_unique<std::vector<size_t>>(std::move(values));
    size_t* data = storage->data();
    py::capsule owner(storage.get(), [](void* ptr) { delete static_cast<std::vector<size_t>*>(ptr); });
    storage.release();
    py::setattr(metadata, "_eov_storage", owner);
    return data;
}
