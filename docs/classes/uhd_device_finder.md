# uhd_device_finder

`mantis::driver_impl::uhd_i::uhd_device_finder` ·
[uhd_device_finder.h](../../include/mantis/detail/driver_impl/uhd/interface_impl/uhd_device_finder.h) · internal, only built with UHD

The [device finder](i_device_finder.md) of USRPs. It asks UHD what is attached, leaves out what Mantis already manages, and opens the
rest.

## Opening a radio

1. `find_unused_addresses` passes the search fields of the [params](msdr_params.md#fields) to `uhd::device::find`
2. The `type` of a result chooses a class from the table below. Types that aren't there use `unknown`
3. That class checks `master_clock_rate`, and refuses with `INVALID_MCR` **before** the radio is opened
4. `uhd_utils::init` opens it with the config fields, and sets the clock and time source
5. `uhd_utils::make_msdr` creates the [msdr](msdr.md) with its [channels](uhd_channels.md), [GPIO](uhd_gpio.md) and
   [stream factory](uhd_streams.md). No stream is created yet

If one of several radios fails, those that were opened are closed again. Only when all were asked for (0) the others are kept.

`initialized_devices` remembers what is open, as a `weak_ptr` by address. So a radio can be found again as soon as its msdr is gone,
without anybody telling the finder.

## Supported devices

`i_uhd_supported_device<T>` ([header](../../include/mantis/detail/driver_impl/uhd/supported_device_types/i_uhd_supported_device.h)) is the
base of a small class for each series. They check the params, and say how many channels to use:

| Class     | Radios                               | `master_clock_rate`                   | If empty                    | Channels             |
|-----------|--------------------------------------|---------------------------------------|-----------------------------|----------------------|
| `b200`    | B200, B210, B200mini, B205mini       | 5e6 to 61.44e6                        | UHD adapts it to the rates  | all                  |
| `x300`    | X300, X310                           | 200e6 or 184.32e6                     | UHD's default               | all                  |
| `x400`    | X4xx                                 | 250e6 or 245.76e6                     | UHD's default               | all                  |
| `unknown` | everything else, with a warning      | anything                              | UHD's default               | only the first tx and rx |

**An X410 or X440 doesn't use `x400` yet.** UHD calls their type `x4xx`, which isn't in `builders`, so they are opened as `unknown` with one
channel in each direction. This is known, see [HANDOFF](../../HANDOFF.md): a fix has to consider that the X440 has other clock rates.

With two channels in a direction a B210 only goes up to 30.72e6. That is checked when they are taken, as it isn't known before. See
the [rules](channel_allocator.md#rules).

To add a series, write such a class, and add it to `builders` in `uhd_device_finder.cpp`. Anything it can't do belongs in the rules.

## uhd_utils

[uhd_utils.h](../../include/mantis/detail/driver_impl/uhd/utilities/uhd_utils.h): what several of these classes need. Besides `init` and
`make_msdr` from above:

| Function               | What it does                                                                           |
|------------------------|----------------------------------------------------------------------------------------|
| `healthcheck`          | reads the time of the radio, false if that throws                                      |
| `validate_sample_size` | throws if samples don't have the size that the streamer expects                        |
| `get_rates`            | a list of rates from UHD's ranges                                                      |
| `parse_mcr`            | `master_clock_rate` as a number, or the given default if it's empty. `nullopt` if it isn't a number |

## DPDK

[dpdk_utils](dpdk_utils.md) decides whether to use it. The finder then adds `use_dpdk=1`, both when searching (only if the address is
known, as UHD can't search otherwise) and when opening.

## See also

[i_device_finder](i_device_finder.md) · [device_manager](device_manager.md#opening-sdrs) · [uhd_channels](uhd_channels.md) ·
[initialization](../architecture/README.md#initialization)
