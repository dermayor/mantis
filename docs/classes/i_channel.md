# i_channel

`mantis::interfaces::i_channel<T>` · [i_channel.h](../../include/mantis/lib/driver_specific/interfaces/i_channel.h) · a part of
`mantis.mtx_channel` and `mantis.mrx_channel` in Python

Everything that tx and rx channels have in common: rate, frequency, gain, time, clock, and whether the channel still works.
You never name this class in your own code. It is a template, and its two versions have names of their own:

| Name                                 | Is                          | Adds                                                        |
|--------------------------------------|-----------------------------|-------------------------------------------------------------|
| [`go::mtx_channel`](mtx_channel.md)  | `i_channel<i_tx_channel>`   | `i_tx_channel`: `send`, `recv_async_message`                |
| [`go::mrx_channel`](mrx_channel.md)  | `i_channel<i_rx_channel>`   | `i_rx_channel`: `receive`, `start`, `stop`                  |

Drivers derive from it: [virtual channels](virtual_channels.md) and [UHD channels](uhd_channels.md). If you write one, see
[below](#for-drivers).

## Settings

```cpp
#include <mantis/mantis.h>

mantis::params::msdr_params params;
mantis::params::msdr_params::from_str("name=demo;filename=demo.fc32", params);
mantis::init(1, params);
auto [err, channel] = mantis::get_rx_channel(params, 0);
assert(mantis::errors::succeeded(err));

const double rate = channel->set_rate(1e6); // what the radio really does, always use this one
channel->set_freq(100e6, std::nullopt);     // nullopt: let the radio choose the LO
channel->set_gain(20);                      // dB
assert(rate == channel->get_rate());
```

```python
import mantis

err, params = mantis.msdr_params.from_str("name=demo;filename=demo.fc32")
mantis.init(1, params)
err, channel = mantis.get_rx_channel(params, 0)
assert err == mantis.errors.error_code.SUCCESS

rate = channel.set_rate(1e6)  # what the radio really does, always use this one
channel.set_freq(100e6)  # lo is optional here
channel.set_gain(20)  # dB
assert rate == channel.get_rate()
```

- All setters return **what the radio actually set**, which may differ from what you asked for. They don't return an error, but
  the driver may throw (a `std::exception`) if the radio is gone
- Set the rate first. On a radio it may change the master clock, and on [B200 series](../../README.md#b200-series) radios that
  affects all channels
- `lo` is the frequency of the LO itself, not an offset. 100.5 MHz with an `lo` of 100 MHz keeps the LO leakage 500 kHz away
  from your signal
- `get_valid_sample_rates` of a USRP returns single rates, and both ends of every range. A virtual channel returns `{-1}`, as it
  accepts anything
- **Settings stay** when a channel is freed. Whoever takes it next starts with them, so set everything you depend on
- A virtual channel remembers settings but does nothing with them: the samples are never resampled, shifted or amplified. Its
  rate is 0 until you set one
- `set_clock_source` and `set_time_source` affect the whole SDR, and so every other channel of it

### Power reference

`set_power_ref` asks for an absolute power in dBm instead of a gain. Only some USRPs can do this, and only with calibration
data, so ask `can_set_power_ref()` first. Otherwise the result is `{0, POWER_REF_UNAVAILABLE}`.

## Time

`get_time_now()` is the clock of the SDR, as a [time_tag](time_tag.md). Schedule relative to it, never relative to the clock of
the computer, as they usually differ:

```cpp
const auto start = channel->get_time_now() + std::chrono::milliseconds(200);
assert(start > channel->get_time_now());
```

`sync(time)` sets that clock. It belongs to the whole SDR, so don't do it while something is scheduled.

| `time_source` of the params | What `sync` does on a USRP                                                                    |
|-----------------------------|-----------------------------------------------------------------------------------------------|
| `internal` (default)        | sets the time immediately                                                                     |
| anything else               | sets it at the next pulse (PPS) of that source, and blocks for a second. `INVALID_TIME_SOURCE` if the radio currently uses a different source |

Virtual channels always use the time of the system, and ignore `sync`.

## Validity

A thread of the [device_manager](device_manager.md) checks every SDR a few times per second (`MONITOR_THREAD_SLEEP_TIME`). If
one doesn't answer, all of its channels are invalidated for good. They don't throw or stop because of it. **It is up to you to
ask** `is_valid()`, usually as the condition of the loop that streams. To carry on once the radio is back, let go of its
channels, `release` it and `init` it again.

`invalidate()` marks a single channel the same way. It doesn't stop anything either.

## Ownership

You get a shared pointer. All copies are the same channel, and it is freed once the last one is gone. There is no `close`:

```cpp
auto copy = channel;
channel.reset();
auto [in_use, nothing] = mantis::get_rx_channel(params, 0);
assert(in_use == mantis::errors::error_code::CHANNEL_IN_USE); // because of copy

copy.reset();
auto [free, again] = mantis::get_rx_channel(params, 0);
assert(mantis::errors::succeeded(free));
assert(again->get_rate() == 1e6);                             // settings stay
```

In Python the result of `get_params()` keeps its channel alive, as it refers to it instead of being a copy:

```python
found = channel.get_params()
del channel
err, nothing = mantis.get_rx_channel(params, 0)
assert err == mantis.errors.error_code.CHANNEL_IN_USE  # because of found

del found
err, channel = mantis.get_rx_channel(params, 0)
assert err == mantis.errors.error_code.SUCCESS
```

Channels of a [pipe](mpipe.md#ownership) keep the whole pipe in use. See
[channel_allocator](channel_allocator.md) for how this works.

## Threads

Use a channel from one thread at a time. `is_valid`, `get_usage` and `recv_async_message` may be called while another thread
streams. Different channels may be used from different threads.

## Other functions

- `get_channel_num()`: its number on the SDR, from 0. Kept in `mchannel_params`, along with whether the channel starts as valid
- `get_usage()`: `SINGLE` if you took it alone, `PIPE` if it is part of a pipe. See [channel_usage](channel_usage.md)
- `get_control()`, `has_gpio()`: for what belongs to the whole SDR, see [msdr_control](msdr_control.md)
- `get_params()`: params of the SDR as they were when it was opened, including `is_virtual`. In C++ this is a reference into the
  channel. Changing it does nothing to the radio, so copy it if you want to edit it
- `healthcheck()`: asks the radio whether it is there. Mantis does so on its own

## For drivers

`i_channel<T>` **derives from** `T`, so a driver implements the functions of both in one class. Most drivers have a template
for what tx and rx share, such as `uhd_channel<T>`, and two small classes on top.

- `attach_stream` is called with a [stream](i_stream.md) when someone takes the channel alone, and with a `nullptr` when it is
  freed. A channel of a pipe isn't given one, and has to throw if someone tries to stream with it
- `set_usage`, `set_control` and `attach_stream` are only for the [channel_allocator](channel_allocator.md)
- `valid` and `usage` are atomic, since the monitoring thread writes the first one while users read it

## See also

[mtx_channel](mtx_channel.md) · [mrx_channel](mrx_channel.md) · [time_tag](time_tag.md) ·
[class diagram](../architecture/README.md#channel-class-hierarchy)
