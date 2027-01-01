# Virtual streams

`virtual_rx_stream`, `virtual_tx_stream`, `virtual_stream_factory` in `mantis::driver_impl::virtual_i` ·
[virtual_streams.h](../../include/mantis/detail/driver_impl/virtual/interface_impl/virtual_streams.h) · internal

The [streams](i_stream.md) of virtual SDRs, which make a [pipe](mpipe.md) out of several [virtual channels](virtual_channels.md). A
channel that is taken alone gets one as well, but doesn't use it.

A radio receives on all channels at the same moment. Files and sockets don't, and each of them may have a different amount of data.
The streams go through them one after the other, and hide the differences.

## Receiving

Each channel is read until the buffer is full or the time is up. The result is what **all** of them have. If one got further, its
extra samples are kept in `pending` and come first the next time. So buffers always match: sample `n` of one belongs to sample `n`
of the others.

- The timeout is shared. A slow first channel leaves less time for the next ones
- What is pending is lost when the pipe is closed
- "Aligned" only means that no channel gets ahead. There is no common clock, so if two senders didn't start together you don't see
  that here

## Sending

If one channel sent less than the others, the number returned is that of the slowest. The user continues from there and passes some
samples again. Those who already sent them remember that in `ahead`, and skip them.

This relies on the user **continuing from the returned number with the same samples**, as the docs of
[`send`](mtx_channel.md#sending) say. Different ones would be skipped as well.

Every channel sends a `LATE` or `BURST_ACK` of its own. They go into the queue of the stream, and not into those of the channels.

## Dead channels

The factory ignores them, as there is nothing to turn on. They are only marked, so that a virtual B210 shows the same as a real one.

It throws if it is given a channel of another driver.

## See also

[i_stream](i_stream.md) · [virtual_channels](virtual_channels.md) · [uhd_streams](uhd_streams.md), which do the same for radios
