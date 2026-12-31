#pragma once

#include "mantis/mantis.h"
#include <pybind11/pybind11.h>
#include <pybind11/stl.h>
#include <stdexcept>
#include <vector>

namespace py = pybind11;

//! channels read/write memory linearly, so make sure that the buffer is actually linear
inline py::buffer_info request_contiguous(const py::buffer& buffer, bool writable) {
    py::buffer_info info = buffer.request(writable);
    py::ssize_t expected_stride = info.itemsize;
    for (py::ssize_t dim = info.ndim - 1; dim >= 0; dim--) {
        if (info.shape[dim] > 1 && info.strides[dim] != expected_stride) {
            throw py::value_error("buffer must be C-contiguous");
        }
        expected_stride *= info.shape[dim];
    }
    return info;
}

//! split a (channels x samples) array into a pointer for each channel. A single channel may be given as a 1d array
template <typename Ptr>
std::vector<Ptr> split_channels(const py::buffer_info& info, size_t channels, size_t& o_samples) {
    const bool flat = info.ndim == 1 && channels == 1;
    if (!flat && (info.ndim != 2 || static_cast<size_t>(info.shape[0]) != channels)) {
        throw py::value_error("expected an array of shape (" + std::to_string(channels) + ", num_samples)");
    }
    o_samples = flat ? info.shape[0] : info.shape[1];

    std::vector<Ptr> buffs;
    for (size_t channel = 0; channel < channels; channel++) {
        buffs.push_back(static_cast<Ptr>(info.ptr) + channel * o_samples * info.itemsize);
    }
    return buffs;
}

// Template helper to bind common i_channel methods
template <typename T, typename Holder>
void bind_common_channel_methods(py::class_<mantis::interfaces::i_channel<T>, Holder>& cl) {
    cl.def("healthcheck", &mantis::interfaces::i_channel<T>::healthcheck, py::call_guard<py::gil_scoped_release>())
        .def("sync", &mantis::interfaces::i_channel<T>::sync, py::arg("time_stamp"),
             py::call_guard<py::gil_scoped_release>())
        .def("get_time_now", &mantis::interfaces::i_channel<T>::get_time_now)
        .def("get_channel_num", &mantis::interfaces::i_channel<T>::get_channel_num)
        .def("get_usage", &mantis::interfaces::i_channel<T>::get_usage, "what the channel is currently used for")
        .def("get_control", &mantis::interfaces::i_channel<T>::get_control,
             "Controls what belongs to the whole SDR, i.e. GPIO. Stops working once the channel is closed.")
        .def("has_gpio", &mantis::interfaces::i_channel<T>::has_gpio, "Whether the SDR has GPIO pins.")
        .def("is_valid", &mantis::interfaces::i_channel<T>::is_valid)
        .def("invalidate", &mantis::interfaces::i_channel<T>::invalidate)
        .def("set_rate", &mantis::interfaces::i_channel<T>::set_rate)
        .def("get_rate", &mantis::interfaces::i_channel<T>::get_rate)
        .def("set_freq", &mantis::interfaces::i_channel<T>::set_freq, py::arg("freq"), py::arg("lo") = py::none())
        .def("get_freq", &mantis::interfaces::i_channel<T>::get_freq)
        .def("set_gain", &mantis::interfaces::i_channel<T>::set_gain)
        .def("get_gain", &mantis::interfaces::i_channel<T>::get_gain)
        .def("get_valid_sample_rates", &mantis::interfaces::i_channel<T>::get_valid_sample_rates)
        .def("set_clock_source", &mantis::interfaces::i_channel<T>::set_clock_source)
        .def("set_time_source", &mantis::interfaces::i_channel<T>::set_time_source)
        .def("can_set_power_ref", &mantis::interfaces::i_channel<T>::can_set_power_ref)
        .def("set_power_ref", &mantis::interfaces::i_channel<T>::set_power_ref)
        .def("get_power_ref", &mantis::interfaces::i_channel<T>::get_power_ref)
        .def("get_params", &mantis::interfaces::i_channel<T>::get_params, py::return_value_policy::reference_internal);
}
