# uhd_gpio

`mantis::driver_impl::uhd_i::uhd_gpio` ·
[uhd_gpio.h](../../include/mantis/detail/driver_impl/uhd/interface_impl/uhd_gpio.h) · internal, only built with UHD

The [GPIO pins](i_gpio.md) of a USRP. `make` creates one when the radio is opened, or returns a `nullptr` if it has no pins that we
know of. A failure there is only a warning, as the rest of the radio works without them.

## Which pins

| Radios             | Pins    | How we know                                                                                       |
|--------------------|---------|---------------------------------------------------------------------------------------------------|
| B210               | 0 to 9  | by the product name. UHD always claims that there are 32, and there is no way to ask              |
| B200               | 8 and 9 | same                                                                                              |
| B200mini, B205mini | 0 to 7  | same                                                                                              |
| X300, X310         | 0 to 11 | UHD is asked. Both radios inside have pins but share one connector, so all are switched to radio A |
| others             | none    |                                                                                                   |

Connectors and voltages are in the [README](../../README.md#gpio). Boards of the B200 and B210 before revision 6 have no connector, which
can't be detected.

## How it works

All pins belong to the bank that UHD calls `FP0`, which has registers with a bit for each pin:

- `CTRL` 0: controlled by hand. 1 would let the radio switch the pin while it sends or receives (ATR), which Mantis doesn't support
- `OUT`: the level. `DDR`: 1 for an output
- `READBACK`: the current levels

`set_outputs` writes `DDR` last, so that a pin never shows the wrong level. Each write only changes the bits of the mask, but UHD does
that by writing back what it knows about the others. Hence the lock of the [gpio_bank](gpio_bank.md#one-lock-for-everything).

> Not tested with an actual radio yet. The pin numbers are from UHD's manual and FPGA source.

## See also

[i_gpio](i_gpio.md) · [gpio_pin and gpio_group](gpio.md) · [uhd_device_finder](uhd_device_finder.md)
