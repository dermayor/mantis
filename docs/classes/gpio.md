# gpio_pin and gpio_group

`mantis::go::gpio_pin`, `mantis::go::gpio_group` · [gpio_pin.h](../../include/mantis/lib/classes/gpio/gpio_pin.h),
[gpio_group.h](../../include/mantis/lib/classes/gpio/gpio_group.h) · in Python `mantis.gpio_pin`, `mantis.gpio_group`

Pins on the connector of an SDR that are either high or low. Use them to switch an amplifier or an antenna, or to read a button.
You take them from an [msdr_control](msdr_control.md). A `gpio_pin` is a single one, a `gpio_group` several that belong together
and can change at the same moment.

> Not tested with an actual radio yet, only on a fake one and on virtual SDRs.

## A single pin

```cpp
#include <mantis/mantis.h>
using ec = mantis::errors::error_code;

mantis::params::msdr_params params;
mantis::params::msdr_params::from_str("name=demo;filename=demo.fc32;gpio_pin_num=8", params);
mantis::init(1, params);
auto [err, channel] = mantis::get_tx_channel(params, 0);
auto [pin_err, pin] = channel->get_control()->get_gpio(3);
assert(pin_err == ec::SUCCESS);

assert(pin->write(true) == ec::GPIO_NOT_OUTPUT); // every pin starts as an input
pin->set_output(false);                          // an output, which is low from the start
pin->write(true);                                // high
const auto [read_err, level] = pin->read();      // works for outputs too
assert(read_err == ec::SUCCESS && level);
```

```python
import mantis

ec = mantis.errors.error_code

err, params = mantis.msdr_params.from_str("name=demo;filename=demo.fc32;gpio_pin_num=8")
mantis.init(1, params)
err, channel = mantis.get_tx_channel(params, 0)
err, pin = channel.get_control().get_gpio(3)
assert err == ec.SUCCESS

assert pin.write(True) == ec.GPIO_NOT_OUTPUT  # every pin starts as an input
pin.set_output(False)  # an output, which is low from the start
pin.write(True)  # high
err, level = pin.read()  # works for outputs too
assert err == ec.SUCCESS and level
```

`set_output` needs a level, because the pin must never have the wrong one, not even for a moment.

## A group

```cpp
auto [group_err, group] = channel->get_control()->get_gpio_group({5, 0, 1});
assert(group_err == ec::SUCCESS);
group->set_output_all(false);
group->write_levels({true, false, true}); // pins 5, 0 and 1, all at once
group->write(0, true);                    // only pin 0. By its number, not by its place in the group
assert((group->read_all().second == std::vector<bool>{true, true, true}));
```

```python
err, group = channel.get_control().get_gpio_group([5, 0, 1])
assert err == ec.SUCCESS
group.set_output_all(False)
group.write_levels([True, False, True])  # pins 5, 0 and 1, all at once
group.write(0, True)  # only pin 0. By its number, not by its place in the group
assert group.read_all() == (ec.SUCCESS, [True, True, True])
```

- `write_all` and `write_levels` change all pins or none: if one of them is an input you get `GPIO_NOT_OUTPUT`, and nothing
  happens
- Some pins of a group may be inputs and others outputs. Then use the functions that take a number
- A number that isn't in the group is `INVALID_GPIO`, even if the SDR has that pin

## How long they work

A pin is yours until its pointer is gone **or** the channel it was taken through is closed, whichever comes first. Then it turns
back into an input, and others can take it. So keep both for as long as you need it:

```cpp
channel.reset();
assert(!pin->is_valid());
assert(pin->write(false) == ec::CHANNEL_CLOSED);
```

- If a pin switches an amplifier, wait for the [end of the burst](async_mtx_metadata.md#waiting-for-the-end-of-a-burst) before you
  close anything
- An input isn't the same as low. Some pins have a pull-up, so what is connected may see a high one. Add a resistor if the
  state before and after your program matters
- If the program is killed, outputs stay as they are until the SDR is opened again

## Errors

All functions return an [error_code](errors.md), and it is easy to forget to look at it: `read` gives you `false` on failure,
which is a level too.

| Error             | Reason                                                       |
|-------------------|--------------------------------------------------------------|
| `GPIO_NOT_OUTPUT` | `write` to an input                                          |
| `INVALID_GPIO`    | the number isn't part of the group                           |
| `INVALID_ARGUMENT`| `write_levels` with the wrong number of levels               |
| `CHANNEL_CLOSED`  | the channel or pipe was closed                               |
| `INVALID_SDR`     | the radio is gone                                            |
| `GPIO_FAILURE`    | the driver failed, the log says why                          |

## Threads

Thread safe, and independent of streaming. They aren't timed though: a write happens when it reaches the radio, not at a
[time](time_tag.md), and not together with a sample.

## See also

[msdr_control](msdr_control.md) · [gpio_bank](gpio_bank.md) · [pins and voltages of each radio](../../README.md#gpio) ·
[states of a pin](../architecture/README.md#gpio)
