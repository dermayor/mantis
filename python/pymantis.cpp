#include "pybind/bindings/bindings.hpp"
#include "pybind/classes/async_mtx_metadata.hpp"
#include "pybind/classes/gpio.hpp"
#include "pybind/classes/mrx_metadata.hpp"
#include "pybind/classes/mtx_metadata.hpp"
#include "pybind/classes/time_tag.hpp"
#include "pybind/errors/error_codes.hpp"
#include "pybind/errors/metadata_errors.hpp"
#include "pybind/mchannel/mrx_channel.hpp"
#include "pybind/mchannel/mtx_channel.hpp"
#include "pybind/msdr/msdr_params.hpp"
#include "pybind/utilities/general.hpp"
#include "pybind/utilities/prints.hpp"
#include <mantis/mantis.h>
#include <pybind11/pybind11.h>

namespace py = pybind11;

PYBIND11_MODULE(mantis, m) {
    m.attr("__version__") = MANTIS_VERSION;
    // classes
    bind_time_tag(m);
    bind_errors(m);
    bind_metadata_errors(m);
    bind_msdr_params(m);
    bind_tx_metadata(m);
    bind_async_tx_metadata(m);
    bind_rx_metadata(m);
    bind_channel_usage(m);
    bind_gpio(m);
    bind_tx_channel(m);
    bind_rx_channel(m);
    bind_mpipe(m);

    // api. last, so that all types in its signatures are already known
    bind_api_bindings(m);

    // detail
    py::module_ detail = m.def_submodule("detail", "internal mantis functions, not intended for third party users");
    py::module_ utils = detail.def_submodule("utils", "internal mantis utility functions");

    bind_prints(utils);
    bind_general(utils);
}
