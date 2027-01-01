# gpio_bank, gpio_session and gpio_claim

`mantis::gpio` · [gpio_bank.h](../../include/mantis/detail/gpio/gpio_bank.h) · internal

Keep track of who uses which GPIO pin. They are the inside of [msdr_control](msdr_control.md) and
[gpio_pin / gpio_group](gpio.md):

| Class          | One for each                     | Knows                                         | Lives in                     |
|----------------|----------------------------------|-----------------------------------------------|------------------------------|
| `gpio_bank`    | SDR                              | which pins are taken, and which are outputs   | [msdr](msdr.md)              |
| `gpio_session` | channel or pipe that was taken   | its own pins, and whether it is still open    | `msdr_control`               |
| `gpio_claim`   | `gpio_pin` or `gpio_group`       | its pins                                      | the pin or group             |

A pin is free again once its claim is destroyed **or** its session is closed. Two levels are needed because these happen in any
order: a user may keep a pin for longer than the channel, or the other way around.

```cpp
#include <mantis/detail/driver_impl/virtual/interface_impl/virtual_gpio.h>
#include <mantis/detail/gpio/gpio_bank.h>
using ec = mantis::errors::error_code;
namespace gpio = mantis::gpio;

const auto bank = std::make_shared<gpio::gpio_bank>(
    std::make_unique<mantis::driver_impl::virtual_i::virtual_gpio>(8));
const auto session = std::make_shared<gpio::gpio_session>(bank);

auto [err, claim] = session->take({1, 2});
assert(err == ec::SUCCESS && claim->get_mask() == 0b110);
assert(claim->set_outputs(0b110, 0b010) == ec::SUCCESS); // pin 1 high, pin 2 low
assert(claim->write(0b1000, 0) == ec::INVALID_GPIO);     // pin 3 isn't part of it

session->close();
assert(bank->get_taken().empty());
assert(claim->write(0b010, 0) == ec::CHANNEL_CLOSED);    // harmless, whoever has pin 1 now
```

## One lock for everything

The lock of the bank is held during **every** call to the [driver](i_gpio.md). UHD changes a pin by reading all of them, changing some
bits, and writing all of them back. Two threads doing so at once would undo each other's work, even on different pins. It also means
that drivers need no lock.

The lock is taken while the stream lock is held (when a channel is closed), never the other way around. So nothing in here may take
or free channels.

## Details that are easy to break

- `outputs` is updated **before** `set_outputs` is called, as that may fail halfway. Otherwise a pin that did become an output would
  never be reset
- `free_pins` only resets pins that were outputs, and never throws. A failure is a warning, and the pins are free anyway
- Once an SDR is invalid, nothing is sent to it. `invalidate` doesn't take the lock, because a call to a dead device may hold it for
  a long time
- `close()` of the bank, called by the destructor of the msdr, lets go of the driver. So a pin that someone forgot about doesn't keep
  the device open. Using it returns `INVALID_SDR` or `CHANNEL_CLOSED`
- The order of checks in `take` decides which error users see if there are several

## See also

[msdr_control](msdr_control.md) · [gpio_pin and gpio_group](gpio.md) · [i_gpio](i_gpio.md) ·
[diagrams](../architecture/README.md#gpio)
