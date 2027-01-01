# virtual_device_finder

`mantis::driver_impl::virtual_i::virtual_device_finder` ·
[virtual_device_finder.h](../../include/mantis/detail/driver_impl/virtual/interface_impl/virtual_device_finder.h) · internal

The [device finder](i_device_finder.md) of virtual SDRs. There is nothing to find, so `init` creates as many as were asked for, and
`find_unused` is always empty.

- What isn't in the params gets its default here: type `virtual`, and 1 tx and 1 rx channel
- If one can't be created, none are, and the result is `SDR_INIT_FAILURE`. Usually the port is taken or the directory doesn't exist
- Several at once (`init(2, params)`) get the same params. With a `port` that fails, as both want to bind it. With a `filename` they
  overwrite each other's file. So give neither, or create them one by one

Whether virtual SDRs may be used at all is decided before, by the [device_manager](device_manager.md#opening-sdrs).

## virtual_gpio

[virtual_gpio.h](../../include/mantis/detail/driver_impl/virtual/interface_impl/virtual_gpio.h)

The [GPIO pins](i_gpio.md) of a virtual SDR: a number in memory. They start at 0, and there are as many as `gpio_pin_num` says.
Outputs read back what was written to them, and inputs are always low, as nothing is connected.

## virtual_utils

[virtual_utils.h](../../include/mantis/detail/driver_impl/virtual/utilities/virtual_utils.h)

Functions that create a [virtual channel](virtual_channels.md). They decide between file and socket, and fill in what is missing:

| Function                                                      | For                                                                    |
|---------------------------------------------------------------|------------------------------------------------------------------------|
| `make_virtual_mtx_channel`, `make_virtual_mrx_channel`        | SDRs made from params. All channels share these, so each gets a file or port of its own if there are several |
| `virtual_mtx_channel_from_json`, `virtual_mrx_channel_from_json` | channels in `VIRTUAL_MSDRS`, which have settings of their own. `MODE` decides, a `FILENAME` alone doesn't |
| `get_formatted_filename`                                      | the end of a default filename                                          |

A default filename has the number of the SDR in it, counted since the start of the program and including real ones. So it depends on
the order in which SDRs are opened. Set `filename` if you want to find it again. Default ports work the same way: each channel takes
the next one, and they aren't reused.

## See also

[i_device_finder](i_device_finder.md) · [msdr](msdr.md#creating-one) ·
[how the mode is chosen](../architecture/README.md#virtual-channel-mode-selection)
