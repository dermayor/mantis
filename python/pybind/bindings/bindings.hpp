#pragma once

#include "../mchannel/mchannel.hpp"
#include "mantis/lib/bindings.h"
#include <pybind11/pybind11.h>
#include <pybind11/stl.h>

namespace py = pybind11;

inline void bind_channel_usage(py::module_& m) {
    using mantis::channel_usage;
    py::enum_<channel_usage>(m, "channel_usage", "what a channel (port) of an SDR is currently used for")
        .value("FREE", channel_usage::FREE, "can be taken")
        .value("SINGLE", channel_usage::SINGLE, "taken on its own")
        .value("PIPE", channel_usage::PIPE, "part of a pipe")
        .value("DEAD", channel_usage::DEAD, "only on because the SDR can't work without it, can't be used");

    py::class_<mantis::sdr_usage>(m, "sdr_usage",
                                  "usage of all channels of an SDR, by channel number, and of its GPIO pins")
        .def_readonly("tx", &mantis::sdr_usage::tx)
        .def_readonly("rx", &mantis::sdr_usage::rx)
        .def_readonly("gpio", &mantis::sdr_usage::gpio, "numbers of the GPIO pins that are in use");
}

inline void bind_mpipe(py::module_& m) {
    py::class_<mantis::params::pipe_init_params>(m, "pipe_init_params", "parameters used to open an mpipe")
        .def(py::init<>())
        .def_readwrite("tx_chan_num", &mantis::params::pipe_init_params::tx_chan_num)
        .def_readwrite("rx_chan_num", &mantis::params::pipe_init_params::rx_chan_num)
        .def_readwrite("tx_channels", &mantis::params::pipe_init_params::tx_channels,
                       "specific tx channels, instead of tx_chan_num")
        .def_readwrite("rx_channels", &mantis::params::pipe_init_params::rx_channels,
                       "specific rx channels, instead of rx_chan_num")
        .def_readwrite("source_params", &mantis::params::pipe_init_params::source_params);

    using mantis::go::mpipe;
    const auto no_gil = py::call_guard<py::gil_scoped_release>();
    py::class_<mpipe, std::shared_ptr<mpipe>>(
        m, "mpipe", "a group of tx and rx channels of the same SDR, which are streamed together and stay aligned")
        .def("get_tx_channels", &mpipe::get_tx_channels)
        .def("get_rx_channels", &mpipe::get_rx_channels)
        .def("get_dead_tx_channels", &mpipe::get_dead_tx_channels,
             "Numbers of tx channels which are only on because the SDR can't work without them.")
        .def("get_dead_rx_channels", &mpipe::get_dead_rx_channels,
             "Numbers of rx channels which are only on because the SDR can't work without them.")
        .def("get_control", &mpipe::get_control,
             "Controls what belongs to the whole SDR, i.e. GPIO. Stops working once the pipe is closed.")
        .def("has_gpio", &mpipe::has_gpio, "Whether the SDR has GPIO pins.")
        .def("is_valid", &mpipe::is_valid)
        .def(
            "send",
            [](mpipe& self, const py::buffer& buffer, mantis::go::mtx_metadata& metadata) {
                const auto info = request_contiguous(buffer, false);
                size_t samples = 0;
                const auto buffs = split_channels<const char*>(info, self.get_tx_channels().size(), samples);
                py::gil_scoped_release release; // blocking
                return self.send(buffs, info.itemsize, samples, metadata);
            },
            py::arg("buffer"), py::arg("metadata"),
            "Send an array of shape (tx channels, samples). Returns number of samples sent by each channel.")
        .def(
            "receive",
            [](mpipe& self, const py::buffer& buffer, mantis::go::mrx_metadata& metadata) {
                const auto info = request_contiguous(buffer, true);
                size_t samples = 0;
                const auto buffs = split_channels<char*>(info, self.get_rx_channels().size(), samples);
                py::gil_scoped_release release; // blocking
                return self.receive(buffs, info.itemsize, samples, metadata);
            },
            py::arg("buffer"), py::arg("metadata"),
            "Receive into an array of shape (rx channels, samples). Returns number of samples received by each "
            "channel.")
        .def(
            "recv_async_message",
            [](mpipe& self, mantis::go::async_mtx_metadata& message, std::optional<double> timeout) {
                return self.recv_async_message(message, timeout.value_or(mantis::config::DEFAULT_TIMEOUT));
            },
            py::arg("message"), py::arg("timeout") = py::none(), no_gil,
            "Returns TIMEOUT if there was no message. Without a timeout (in seconds) DEFAULT_TIMEOUT of the config is "
            "used.")
        .def("start", &mpipe::start, py::arg("start_time") = py::none(), no_gil,
             "Receive continuously: from now on no samples are lost between calls to receive.")
        .def("stop", &mpipe::stop, no_gil, "Stop receiving continuously, dropping samples which weren't received yet.")
        .def("set_tx_rate", &mpipe::set_tx_rate, py::arg("rate"), "Returns actual rate of each channel.")
        .def("set_tx_freq", &mpipe::set_tx_freq, py::arg("freq"), py::arg("lo") = py::none(),
             "Returns actual freq of each channel.")
        .def("set_tx_gain", &mpipe::set_tx_gain, py::arg("gain"), "Returns actual gain of each channel.")
        .def("set_rx_rate", &mpipe::set_rx_rate, py::arg("rate"), "Returns actual rate of each channel.")
        .def("set_rx_freq", &mpipe::set_rx_freq, py::arg("freq"), py::arg("lo") = py::none(),
             "Returns actual freq of each channel.")
        .def("set_rx_gain", &mpipe::set_rx_gain, py::arg("gain"), "Returns actual gain of each channel.");
}

void bind_api_bindings(py::module_& m) {
    // 2. Initialization methods
    m.def("init", &mantis::init, py::arg("num"), py::arg("msdr_params"), py::call_guard<py::gil_scoped_release>(),
          "Connect and initialize a requested number of SDRs.");

    m.def("init_all", &mantis::init_all, py::arg("msdr_params"), py::call_guard<py::gil_scoped_release>(),
          "Initialize all supported SDRs connected to the system.");

    // 3. Channel Acquisition (Returns a pair/tuple in Python)
    m.def("get_tx_channel", &mantis::get_tx_channel, py::arg("msdr_params"), py::arg("channel_num"),
          py::call_guard<py::gil_scoped_release>(),
          "Returns (error_code, mtx_channel) for the requested SDR and channel.");

    m.def("get_rx_channel", &mantis::get_rx_channel, py::arg("msdr_params"), py::arg("channel_num"),
          py::call_guard<py::gil_scoped_release>(),
          "Returns (error_code, mrx_channel) for the requested SDR and channel.");

    m.def("open_pipe", &mantis::open_pipe, py::arg("init_params"), py::call_guard<py::gil_scoped_release>(),
          "Returns (error_code, mpipe) of channels which all belong to the same SDR.");

    m.def("get_channel_usage", &mantis::get_channel_usage, py::arg("msdr_params"),
          py::call_guard<py::gil_scoped_release>(), "Returns (error_code, sdr_usage) of the first matching SDR.");

    m.def("release", &mantis::release, py::arg("msdr_params"), py::call_guard<py::gil_scoped_release>(),
          "Stop managing all matching SDRs, so that they can be found again. Their channels must not be in use.");

    // 4. Discovery
    m.def("find", &mantis::find, py::arg("params"), py::call_guard<py::gil_scoped_release>(),
          "Returns a list of devices found on the machine.");

    m.def("get_connected", &mantis::get_connected, py::call_guard<py::gil_scoped_release>(),
          "Returns a list of params of devices currently being managed by mantis.");

    m.def("get_dpdk_status", &mantis::get_dpdk_status, py::call_guard<py::gil_scoped_release>(),
          "Returns whether DPDK is enabled and can be used. Doesn't start it.");
}
