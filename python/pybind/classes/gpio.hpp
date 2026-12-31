#pragma once

#include "mantis/mantis.h"
#include <pybind11/pybind11.h>
#include <pybind11/stl.h>

namespace py = pybind11;

//! GPIO pins, and the control that they are taken from. They belong to whoever refers to them, as in C++
inline void bind_gpio(py::module_& m) {
    using mantis::go::gpio_group;
    using mantis::go::gpio_pin;
    using mantis::go::msdr_control;
    const auto no_gil = py::call_guard<py::gil_scoped_release>(); // all of these wait for the device

    py::class_<gpio_pin, std::shared_ptr<gpio_pin>>(m, "gpio_pin",
                                                    "a GPIO pin which is in use for as long as something refers to it. "
                                                    "It turns back into an input once nothing does, "
                                                    "or once the channel it was taken through is closed")
        .def("get_number", &gpio_pin::get_number)
        .def("is_valid", &gpio_pin::is_valid, no_gil)
        .def("set_output", &gpio_pin::set_output, py::arg("level"), no_gil,
             "Turn the pin into an output which starts at this level.")
        .def("set_input", &gpio_pin::set_input, no_gil)
        .def("write", &gpio_pin::write, py::arg("level"), no_gil,
             "Change the level of an output. GPIO_NOT_OUTPUT if it is an input.")
        .def("read", &gpio_pin::read, no_gil, "Returns (error_code, level).");

    py::class_<gpio_group, std::shared_ptr<gpio_group>>(m, "gpio_group",
                                                        "several GPIO pins which belong together, see gpio_pin")
        .def("get_pins", &gpio_group::get_pins, "Pin numbers, in the order they were asked for.")
        .def("is_valid", &gpio_group::is_valid, no_gil)
        .def("set_output_all", &gpio_group::set_output_all, py::arg("level"), no_gil,
             "Turn all pins into outputs which start at this level.")
        .def("set_input_all", &gpio_group::set_input_all, no_gil)
        .def("write_all", &gpio_group::write_all, py::arg("level"), no_gil, "Give all pins the same level, at once.")
        .def("write_levels", &gpio_group::write_levels, py::arg("levels"), no_gil,
             "Give every pin a level of its own, at once. In the order of get_pins.")
        .def("read_all", &gpio_group::read_all, no_gil, "Returns (error_code, list of levels).")
        .def("set_output", &gpio_group::set_output, py::arg("num"), py::arg("level"), no_gil)
        .def("set_input", &gpio_group::set_input, py::arg("num"), no_gil)
        .def("write", &gpio_group::write, py::arg("num"), py::arg("level"), no_gil)
        .def("read", &gpio_group::read, py::arg("num"), no_gil, "Returns (error_code, level).");

    py::class_<msdr_control, std::shared_ptr<msdr_control>>(
        m, "msdr_control", "controls what belongs to a whole SDR and not to one of its channels, i.e. GPIO")
        .def("has_gpio", &msdr_control::has_gpio, "Whether the SDR has GPIO pins.")
        .def("get_gpio_pins", &msdr_control::get_gpio_pins, "Numbers of all pins, which don't always start at 0.")
        .def("get_gpio", &msdr_control::get_gpio, py::arg("num"), no_gil, "Returns (error_code, gpio_pin).")
        .def("get_gpio_group", &msdr_control::get_gpio_group, py::arg("nums"), no_gil,
             "Take several pins, or none if one of them can't be. Returns (error_code, gpio_group).");
}
