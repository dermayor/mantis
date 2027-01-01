# i_gpio

`mantis::interfaces::i_gpio` · [i_gpio.h](../../include/mantis/lib/driver_specific/interfaces/i_gpio.h)

What a driver implements so that its SDRs have GPIO pins. It is small on purpose: who owns a pin, whether it exists, and whether
it's an output are all checked by the [gpio_bank](gpio_bank.md) before the driver is called. The ones that exist are
[`uhd_gpio`](uhd_gpio.md) and [`virtual_gpio`](virtual_device_finder.md#virtual_gpio).

Bit `n` of every mask is pin number `n`, so numbers go up to 31.

```cpp
#include <mantis/lib/classes/msdr/msdr.h>
#include <mantis/lib/driver_specific/interfaces/i_gpio.h>

//! four pins, two of which are connected to each other
class my_gpio : public mantis::interfaces::i_gpio {
  public:
    [[nodiscard]] std::vector<size_t> get_pins() const override { return {2, 3, 4, 5}; }
    void set_inputs(uint32_t mask) override { this->outputs &= ~mask; }
    void set_outputs(uint32_t mask, uint32_t new_levels) override {
        this->write(mask, new_levels); // the level first, so that it's never wrong
        this->outputs |= mask;
    }
    void write(uint32_t mask, uint32_t new_levels) override {
        this->levels = (this->levels & ~mask) | (new_levels & mask);
    }
    [[nodiscard]] uint32_t read() override {
        const uint32_t driven = this->levels & this->outputs;
        return driven | (driven >> 2 & 1) << 3; // pin 3 follows pin 2
    }

  private:
    uint32_t levels = 0;
    uint32_t outputs = 0;
};

mantis::go::msdr sdr;
sdr.set_gpio(std::make_unique<my_gpio>()); // that's all
assert(sdr.get_params().is_gpio_capable && sdr.get_params().gpio_pin_num == 4);
```

## Rules

- **Pins are inputs when the SDR is opened.** The bank never turns one into an input that it didn't make an output itself
- `set_outputs` must never show the wrong level, not even for a moment. So set the level before the direction
- `write` changes all pins of the mask at once, if the hardware can
- `read` returns all pins, also outputs. Extra bits are ignored
- `get_pins` is in ascending order, and may not change
- No locks needed. All calls come from the bank while it holds its lock
- Throw on failure. Users get `GPIO_FAILURE`, and the message is printed

Call `set_gpio` before anyone can take channels, which means in the function that creates the [msdr](msdr.md). Without it the SDR
simply has no GPIO.

## See also

[gpio_bank](gpio_bank.md) · [msdr](msdr.md) · [gpio_pin and gpio_group](gpio.md), what users see ·
[diagram](../architecture/README.md#gpio)
