# msdr

`mantis::go::msdr` · [msdr.h](../../include/mantis/lib/classes/msdr/msdr.h) · internal

One open SDR, whichever driver it is from. The [device_manager](device_manager.md) has a list of them. Users never see one, only its
channels, which is why there is no `get_sdr()`.

It knows little by itself and mostly holds what the driver put in:

| Part                                     | Set by                                         | Used by                                             |
|------------------------------------------|------------------------------------------------|-----------------------------------------------------|
| [params](msdr_params.md)                 | constructor                                    | matching, and the [rules](channel_allocator.md#rules) |
| [channels](i_channel.md) in two vectors  | driver                                         | [channel_allocator](channel_allocator.md)           |
| [stream factory](i_stream.md)            | `set_stream_factory`                           | channel_allocator                                   |
| [gpio_bank](gpio_bank.md)                | `set_gpio`, never a `nullptr`                  | channel_allocator, `get_usage`                      |
| stream lock                              | itself                                         | whoever takes or frees channels                     |

## Creating one

There is a constructor for each way an SDR comes to be:

| Constructor                           | For                                                                                     |
|---------------------------------------|-----------------------------------------------------------------------------------------|
| `msdr(params)`                        | a radio. The driver adds channels, the factory and GPIO afterwards                      |
| `msdr(params, tx, rx)`, `msdr(params, tx, rx, gpio_pins)` | a virtual SDR, complete with channels                               |
| `msdr(json)`                          | one of `VIRTUAL_MSDRS` in the [config](../../README.md#virtual_msdrs). The fields are those of the params in capital letters |
| `msdr()`                              | an empty one, for tests                                                                 |

Those for virtual SDRs throw if a port is taken, a directory doesn't exist, or there are more than 32 pins.

```cpp
#include <mantis/lib/classes/msdr/msdr.h>

mantis::params::msdr_params params;
params.filename = "demo.fc32";
mantis::go::msdr sdr(params, 1, 2); // 1 tx and 2 rx channels

assert(sdr.get_params().is_virtual);
assert(sdr.get_rx_channels()[1]->get_params().filename == "demo_rx_channel_1.fc32");
assert(sdr.get_usage().rx[0] == mantis::channel_usage::FREE);

sdr.invalidate();
assert(!sdr.get_tx_channels()[0]->is_valid());
```

## Params

`get_params()` is a copy of what the SDR was opened with. Call `update_channel_counts()` after adding channels, and use `set_gpio`
for the pins, as both keep the params up to date. Every channel has a copy of its own, made when it was created. So
`set_clock_source` of a channel doesn't change the params of the msdr, and the SDR is still found by the old ones.

## Channels are only lent

The pointers in `get_tx_channels()` and `get_rx_channels()` aren't the ones that users get. Those are made by the channel_allocator,
and also keep a [lease](channel_allocator.md#the-lease) alive. Never give out a pointer from these vectors, as nobody would notice
when it is gone. To find out whether a channel is in use, ask its [usage](channel_usage.md) and not its `use_count()`.

## Invalidation

`invalidate()` marks the SDR, all channels and the GPIO bank. Nothing is closed or deleted, as users may be in the middle of a call.
It can't be undone.

## End

The destructor turns pins that are still in use into inputs, and lets go of the GPIO driver. The device itself closes once the last
channel, stream and factory that refer to it are gone. The stream lock is a shared pointer because a lease may outlive the msdr.

## Threads

`is_valid` and `invalidate` are thread safe. Use the channels while holding the stream lock, or in a function that is called with
the lock of the device_manager.

## See also

[device_manager](device_manager.md) · [i_device_finder](i_device_finder.md#what-the-msdr-needs) ·
[channel_allocator](channel_allocator.md)
