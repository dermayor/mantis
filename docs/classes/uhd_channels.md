# UHD channels

`uhd_channel`, `uhd_rx_channel`, `uhd_tx_channel` in `mantis::driver_impl::uhd_i` ·
[uhd_channel.h](../../include/mantis/detail/driver_impl/uhd/interface_impl/uhd_channel.h),
[uhd_rx_channel.h](../../include/mantis/detail/driver_impl/uhd/interface_impl/uhd_rx_channel.h),
[uhd_tx_channel.h](../../include/mantis/detail/driver_impl/uhd/interface_impl/uhd_tx_channel.h) · internal, only built with UHD

The [channels](i_channel.md) of a USRP. They are thin: nearly every function calls the one of UHD's `multi_usrp` with the channel
number, and returns what the radio reports afterwards. The samples go through a [stream](uhd_streams.md).

`uhd_channel<T>` has what both directions share (time, clock, health), and the other two add their direction.

## How functions map to UHD

| Mantis                       | UHD                                                                                                        |
|------------------------------|------------------------------------------------------------------------------------------------------------|
| `set_freq(freq, lo)`         | a `tune_request_t`. With an `lo` its offset is `lo - freq`, as UHD wants an offset and Mantis the real frequency |
| `set_gain`, `set_rate`       | the overall gain, and the rate of this channel. Returns what UHD reports, which is what the radio does     |
| `get_valid_sample_rates`     | `get_rx_rates` / `get_tx_rates`, as single rates and both ends of each range                               |
| `set_power_ref`              | `set_*_power_reference`, if `has_*_power_reference` says that there is calibration data                    |
| `healthcheck`                | reads the time. An exception means that the radio is gone                                                  |
| `sync`                       | `set_time_now` if the time source is `internal`. Otherwise `set_time_next_pps`, followed by a wait of a second |

UHD's exceptions aren't caught here, so they reach the user. See [errors](errors.md#runtime_error).

## One device, many owners

All channels of a radio, its streams and its GPIO have a pointer to the same `multi_usrp`. The device closes when the last one is
gone. So a forgotten channel keeps the radio open, and that is why `release` refuses while one is in use.

`multi_usrp` is used by several threads at once: those of the user, and the monitoring thread which reads the time. Settings of
different channels may depend on each other, such as the [shared LO and master clock](../../README.md#b200-series) of a B210.

## Streaming alone

`attach_stream` gives the channel a stream while it is taken alone. Without one, `send` and `receive` throw and say that the channel
is part of a pipe. The vector of buffers that the stream expects is `thread_local` and is reused, as allocating memory may take long at
the worst moment.

## Testing

Tests use a fake `multi_usrp`, see `tests/fake_uhd`. It only has the restrictions that we know of. **Nothing here is proven to work
until it ran on a radio.**

## See also

[i_channel](i_channel.md) · [uhd_streams](uhd_streams.md) · [uhd_device_finder](uhd_device_finder.md), which creates them ·
[class diagram](../architecture/README.md#channel-class-hierarchy)
