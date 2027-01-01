# channel_usage and sdr_usage

`mantis::channel_usage`, `mantis::sdr_usage` ·
[channel_usage.h](../../include/mantis/lib/classes/mchannel/channel_usage.h) · in Python `mantis.channel_usage`,
`mantis.sdr_usage`

What the channels of an SDR are used for right now. [`get_channel_usage(params)`](entry_points.md) gives you an `sdr_usage`, and
`get_usage()` of a [channel](i_channel.md) tells only about that one.

| Usage    | Meaning                                                                                                    |
|----------|------------------------------------------------------------------------------------------------------------|
| `FREE`   | can be taken                                                                                               |
| `SINGLE` | taken alone, with `get_tx_channel` or `get_rx_channel`                                                     |
| `PIPE`   | part of a [pipe](mpipe.md)                                                                                 |
| `DEAD`   | nobody asked for it, but the SDR can't work without it. See [dead channels](mpipe.md#dead-channels)        |

`sdr_usage` has a list of these for `tx` and `rx`, by channel number, and the numbers of the GPIO pins in use in `gpio`.

```cpp
#include <mantis/mantis.h>

mantis::params::msdr_params params; // behaves like a B210
mantis::params::msdr_params::from_str(
    "name=demo;type=b200;filename=demo.fc32;tx_channel_count=2;rx_channel_count=2", params);
mantis::init(1, params);

mantis::params::pipe_init_params pipe_params{.tx_chan_num = 1, .rx_chan_num = 2, .source_params = params};
auto [pipe_err, pipe] = mantis::open_pipe(pipe_params);

const auto [err, usage] = mantis::get_channel_usage(params);
assert(mantis::errors::succeeded(err));
for (const auto state : usage.tx) {
    std::cout << mantis::to_string(state) << " "; // pipe dead
}
assert(usage.tx[1] == mantis::channel_usage::DEAD); // a B210 can't run 3 channels
```

```python
import mantis

err, params = mantis.msdr_params.from_str(  # behaves like a B210
    "name=demo;type=b200;filename=demo.fc32;tx_channel_count=2;rx_channel_count=2"
)
mantis.init(1, params)

pipe_params = mantis.pipe_init_params()
pipe_params.source_params = params
pipe_params.tx_chan_num = 1
pipe_params.rx_chan_num = 2
err, pipe = mantis.open_pipe(pipe_params)

err, usage = mantis.get_channel_usage(params)
assert usage.tx == [mantis.channel_usage.PIPE, mantis.channel_usage.DEAD]  # a B210 can't run 3 channels
```

## Good to know

- It is a snapshot. Someone may take a channel right after you looked, so don't ask whether a channel is free before you take
  it. Just take it, and check the error
- A free channel isn't always one you can take, because of the [rules of the SDR](channel_allocator.md#rules)
- It only knows this process. What other programs do with the radio isn't included
- `channel_usage` is set by the [channel_allocator](channel_allocator.md). Internal code has to use it, and not
  `use_count()`, to tell whether a channel is in use

## See also

[mpipe](mpipe.md) · [i_channel](i_channel.md) · [msdr_control](msdr_control.md) for the pins
