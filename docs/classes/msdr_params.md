# msdr_params

`mantis::params::msdr_params` · [msdr_params.h](../../include/mantis/lib/classes/msdr/msdr_params.h) · in Python
`mantis.msdr_params`

Describes an SDR. The same struct is used for four things:

- what to look for (`find`, `init`)
- how to set it up once it's found (`init`)
- which of the open SDRs you mean (`get_tx_channel`, `open_pipe`, `release`...)
- what you got (`get_connected`, `get_params` of a channel)

Most fields are strings, as they are passed on to the driver as they are. Empty means "don't care".

## From a string

`from_str` reads `name=value` pairs, separated by `;` unless you choose something else. It is also what `-a` of the `mantis`
command takes.

```cpp
#include <mantis/mantis.h>
using mantis::params::msdr_params;

msdr_params params;
const auto err = msdr_params::from_str("type=b200;serial=31ABC;clock_source=external", params);
assert(mantis::errors::succeeded(err));
assert(params.serial == "31ABC");

params.master_clock_rate = "30.72e6"; // a string. Or set the fields yourself
```

```python
import mantis

err, params = mantis.msdr_params.from_str("type=b200;serial=31ABC;clock_source=external")
assert err == mantis.errors.error_code.SUCCESS
assert params.serial == "31ABC"

params.master_clock_rate = "30.72e6"  # a string. Or set the fields yourself
```

- It accepts all search and config fields below, `use_dpdk`, `filename`, `host`, `port`, `socket_type`, `tx_channel_count`,
  `rx_channel_count` and `gpio_pin_num`
- **A misspelled name is only a warning**, and the rest is used. A missing or invalid value is `INVALID_ARGUMENT`, and the params
  stay as they were
- In C++ it only changes the fields that are in the string, so you can call it on params that have some already. Python
  always starts with new ones

## Fields

**Search**: which SDR.

| Field                 | Example        | Notes                                                                          |
|-----------------------|----------------|--------------------------------------------------------------------------------|
| `type`                | `b200`, `x300` | the series. `b200` also is B210, B200mini and B205mini. A virtual SDR with this type gets [its rules](channel_allocator.md#rules) |
| `serial`              | `31ABC`        | the best way to name one radio                                                 |
| `name`                |                | name that was written to the radio, or anything you like for a virtual SDR     |
| `product`             | `B210`         |                                                                                |
| `addr`                | `192.168.40.2` | of a networked radio                                                           |
| `fpga`                | `HG`           | image on the radio                                                             |

**Config**: how to set it up. Only used when the SDR is opened.

| Field                              | Default      | Notes                                                                           |
|------------------------------------|--------------|---------------------------------------------------------------------------------|
| `master_clock_rate`                | empty        | Hz. Empty leaves it to UHD. [What each series allows](uhd_device_finder.md#supported-devices) |
| `send_buff_size`, `recv_buff_size` | `24862979`   | bytes                                                                           |
| `clock_source`, `time_source`      | `internal`   | i.e. `external` or `gpsdo`                                                      |
| `mgmt_addr`, `second_addr`         | empty        | see [DPDK](../../README.md#dpdk)                                                |

**Virtual**: inherited from `virtual_msdr_params`, and ignored by radios.

| Field                                  | Default      | Notes                                                                       |
|----------------------------------------|--------------|-----------------------------------------------------------------------------|
| `filename`                             | empty        | the file it reads and writes. Wins over the socket                          |
| `socket_params`                        | unset        | see [below](#msocket_params)                                                |
| `tx_channel_count`, `rx_channel_count` | `-1`, unset  | 1 each if you don't set them                                                |
| `gpio_pin_num`                         | 0            | pins of a virtual SDR, up to 32                                             |

**Result**: filled in by Mantis, setting them does nothing. `is_virtual`, `uses_dpdk`, `is_gpio_capable`,
`gpio_pin_num` (of a radio), `tx_channel_num` and `rx_channel_num`. `find` only fills in `uses_dpdk`, as the others are known
once the SDR is open.

`use_dpdk` (1, 0, or empty for `USE_DPDK` of the [config](config.md)) is what you ask for, and `uses_dpdk` what you got.

## Matching

`msdr_params::compare(specific, generic)` tells whether `generic`, an SDR, is what `specific` asks for: every field that is set
in `specific` has to be the same. It isn't symmetric.

```cpp
msdr_params wanted, sdr;
sdr.type = "b200";
sdr.serial = "31ABC";
assert(msdr_params::compare(wanted, sdr)); // no wishes, so anything fits
wanted.serial = "31ABC";
assert(msdr_params::compare(wanted, sdr));
assert(!msdr_params::compare(sdr, wanted)); // wanted has no type
```

**The config fields count too, and some of them aren't empty by default.** An SDR that was opened with a different
`clock_source` isn't found unless you say so again:

```cpp
msdr_params external;
msdr_params::from_str("name=demo;filename=demo.fc32;clock_source=external", external);
mantis::init(1, external);

msdr_params by_name;
by_name.name = "demo"; // and clock_source=internal, which is the default
assert(mantis::get_rx_channel(by_name, 0).first == mantis::errors::error_code::NO_MATCHING_SDR);
assert(mantis::errors::succeeded(mantis::get_rx_channel(external, 0).first));
```

```python
err, external = mantis.msdr_params.from_str("name=demo;filename=demo.fc32;clock_source=external")
mantis.init(1, external)

by_name = mantis.msdr_params()
by_name.name = "demo"  # and clock_source=internal, which is the default
assert mantis.get_rx_channel(by_name, 0)[0] == mantis.errors.error_code.NO_MATCHING_SDR
assert mantis.get_rx_channel(external, 0)[0] == mantis.errors.error_code.SUCCESS
```

So the simplest thing is to **use the same params for everything**, the ones you gave to `init`.

- All fields are compared as text: `30.72e6` isn't `30720000`
- Virtual fields only count while `ALLOW_VIRTUAL` is on
- `use_dpdk` and the result fields don't count. To find out whether you got a virtual SDR, look at `is_virtual`

## msocket_params

`mantis::params::msocket_params` · [msocket_params.h](../../include/mantis/detail/driver_impl/virtual/socket/net_utils/msocket_params.h)
· in Python `mantis.msocket_params`

The socket of a virtual SDR: `host` (an IPv4 address, names like `localhost` don't work), `port`, and `type` (1 for TCP, 2 for
UDP). What you don't set comes from the [config](config.md) when the SDR is created. C++ also has `domain`, `protocol` and
`flags`, which hardly anyone needs.

If a direction has more than one channel, the channel number is added to the port. Tx connects to the same ports that rx
listens on, so a virtual SDR with a port receives what it sends. See [virtual channels](virtual_channels.md#sockets).

## virtual_msdr_params

`mantis::params::virtual_msdr_params` ·
[virtual_msdr_params.h](../../include/mantis/detail/driver_impl/virtual/params/virtual_msdr_params.h)

Only the base of `msdr_params`, so that what belongs to virtual SDRs is in one place. You never use it on its own, and Python
doesn't have it. Its `compare` is a part of the one above.

## Notes

- `get_find_args` and `get_config_args` return what is passed to UHD, as `name=value,`. Printing the params shows all search and
  config fields
- It is a plain struct. Copy it freely
- To add a field, add a line to the macros `MSDR_SEARCH_PARAMS` or `MSDR_CONFIG_PARAMS`. Parsing, printing, comparing, the
  Python bindings and `VIRTUAL_MSDRS` of the config follow on their own

## See also

[entry points](entry_points.md#which-sdr-you-get) · [msdr](msdr.md) · [config](config.md) ·
[virtual SDRs in the README](../../README.md#virtual-functionality)
