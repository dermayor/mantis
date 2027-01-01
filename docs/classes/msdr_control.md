# msdr_control

`mantis::go::msdr_control` · [msdr_control.h](../../include/mantis/lib/classes/msdr/msdr_control.h) · in Python
`mantis.msdr_control`

For the parts of an SDR that don't belong to any of its channels. So far that is GPIO. You don't create one: every
[channel](i_channel.md) and every [pipe](mpipe.md) has it, as `get_control()`.

```cpp
#include <mantis/mantis.h>

mantis::params::msdr_params params;
mantis::params::msdr_params::from_str("name=demo;filename=demo.fc32;gpio_pin_num=8", params);
mantis::init(1, params);
auto [err, channel] = mantis::get_tx_channel(params, 0);
assert(mantis::errors::succeeded(err));

const auto control = channel->get_control();
assert(control->has_gpio() && control->get_gpio_pins().size() == 8);

auto [pin_err, pin] = control->get_gpio(3);              // a single pin
auto [group_err, group] = control->get_gpio_group({0, 1}); // several. All of them, or none
assert(pin != nullptr && group != nullptr);
```

```python
import mantis

err, params = mantis.msdr_params.from_str("name=demo;filename=demo.fc32;gpio_pin_num=8")
mantis.init(1, params)
err, channel = mantis.get_tx_channel(params, 0)

control = channel.get_control()
assert control.has_gpio() and control.get_gpio_pins() == list(range(8))

err, pin = control.get_gpio(3)  # a single pin
err, group = control.get_gpio_group([0, 1])  # several. All of them, or none
```

What to do with them is in [gpio_pin and gpio_group](gpio.md).

## One SDR, several controls

Every time a channel or pipe is taken it gets a new control. All controls of an SDR share the same pins, so what you take through
one is in use for all:

```cpp
auto [rx_err, rx] = mantis::get_rx_channel(params, 0);
assert(rx->get_control()->get_gpio(3).first == mantis::errors::error_code::GPIO_IN_USE);
```

Which one you use only decides **how long you keep the pin**: a control stops working once the channel or pipe it came from is
closed, and everything taken through it is freed. Holding on to the control doesn't change that:

```cpp
channel.reset();
assert(!pin->is_valid());
assert(control->get_gpio(4).first == mantis::errors::error_code::CHANNEL_CLOSED);
assert(mantis::errors::succeeded(rx->get_control()->get_gpio(3).first)); // free again
```

So take a pin through the channel that it has to do with, such as the tx channel whose amplifier it switches.

## Errors

| Error              | Reason                                                                   |
|--------------------|--------------------------------------------------------------------------|
| `GPIO_UNAVAILABLE` | the SDR has no pins, or Mantis doesn't support those of this model       |
| `INVALID_GPIO`     | no pin with this number. They don't always start at 0, see `get_gpio_pins` |
| `GPIO_IN_USE`      | someone else has it                                                      |
| `INVALID_ARGUMENT` | a group without pins, or with the same one twice                         |
| `CHANNEL_CLOSED`   | the channel or pipe of this control is gone                              |
| `INVALID_SDR`      | the radio is gone                                                        |

## Threads

Thread safe. It doesn't wait for streaming, so a pin can change in the middle of a `send`.

## See also

[gpio_pin and gpio_group](gpio.md) · [gpio_bank](gpio_bank.md), which does the work ·
[which SDR has which pins](../../README.md#gpio)
