# i_tx_stream, i_rx_stream and i_stream_factory

`mantis::interfaces` · [i_stream.h](../../include/mantis/lib/driver_specific/interfaces/i_stream.h),
[i_stream_factory.h](../../include/mantis/lib/driver_specific/interfaces/i_stream_factory.h)

What really moves the samples. Users never see them, they use a [channel](i_channel.md) or a [pipe](mpipe.md). Every driver
implements all three:

| Interface          | Does                                                             | Virtual                                              | UHD                                       |
|--------------------|------------------------------------------------------------------|------------------------------------------------------|-------------------------------------------|
| `i_tx_stream`      | sends on one or more tx channels together                        | [`virtual_tx_stream`](virtual_streams.md)            | [`uhd_tx_stream`](uhd_streams.md)         |
| `i_rx_stream`      | receives from one or more rx channels together                   | [`virtual_rx_stream`](virtual_streams.md)            | [`uhd_rx_stream`](uhd_streams.md)         |
| `i_stream_factory` | makes them. One for each SDR, given to [`msdr`](msdr.md)         | [`virtual_stream_factory`](virtual_streams.md)       | [`uhd_stream_factory`](uhd_streams.md)    |

## Why they are separate from channels

A radio is opened with all of its channels, but which of them will be used together is only known once someone takes them. UHD
needs to know this when it creates a streamer. So the [channel_allocator](channel_allocator.md) asks the factory for a stream
whenever channels are taken, and destroys it when they are freed. This is also why taking channels never disturbs others: nothing
that exists is changed.

- Each direction gets a stream of its own. A pipe with tx and rx has two
- **A channel taken alone** gets its stream with `attach_stream`, and passes `send` and `receive` on to it
- **Channels of a pipe** don't, and the pipe has the stream. That is why only the pipe can stream

## Rules for an implementation

**The factory**

- `channels` are in the order of the user's buffers, which may be any order
- `dead` are channels that have to be on although nobody uses them, see [dead channels](mpipe.md#dead-channels). Turn them on, send
  zeros, drop what they receive, and never mention them to the user
- It may throw whatever the driver throws. The user gets `STREAM_FAILURE`, and the message is printed

**The streams**

- There is a buffer for each channel, without the dead ones. The pipe has already checked that
- Return the number of samples that moved **for all channels**. If some got further than others, sort it out inside. The user
  continues from the number you return
- Return in time, see [timeouts](../../README.md#timeouts). If the metadata has no timeout use the `DEFAULT_TIMEOUT` from when the
  stream was created, as the [config](config.md) isn't thread safe
- After `send`, clear `start_of_burst` and `has_time_spec` of the metadata, so that only the first block is scheduled
- `start` returns `ALREADY_STREAMING` if it was already called. `stop` without `start` does nothing, and has to be callable while
  another thread waits in `receive`
- The destructor stops the radio. It may already be unplugged by then, so it must not throw
- Don't allocate memory on every call. `tests/test_uhd_allocations.cpp` checks this for UHD

## Lifetime

The lease of the channels owns the stream, and both are gone together. A stream may keep the device open through a pointer of its
own, as the UHD ones do.

## See also

[channel_allocator](channel_allocator.md) · [i_channel](i_channel.md#for-drivers) ·
[adding a driver](../../README.md#steps-for-adding-support-for-another-driver) ·
[sequence of a call](../architecture/README.md#acquiring-and-using-a-channel)
