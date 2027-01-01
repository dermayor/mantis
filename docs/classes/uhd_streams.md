# UHD streams

`uhd_rx_stream`, `uhd_tx_stream`, `uhd_stream_factory` in `mantis::driver_impl::uhd_i` ·
[uhd_streams.h](../../include/mantis/detail/driver_impl/uhd/interface_impl/uhd_streams.h),
[uhd_streams.cpp](../../src/detail/driver_impl/uhd/interface_impl/uhd_streams.cpp) · internal, only built with UHD

The [streams](i_stream.md) of a USRP. Each has one UHD streamer with all of its channels, which is what keeps them aligned. Most of
what is in here exists because UHD has rules of its own.

## Both directions

- **The sample format is fixed** when the stream is created, from `CPU_SAMPLE_FORMAT` and `OTW_SDR_FORMAT`. UHD would read or write out
  of bounds if a user passed other samples, so `validate_sample_size` throws
- **Several channels are only aligned if they start at a set time.** If the user gave none, the stream picks one 50 ms ahead
- **[Dead channels](mpipe.md#dead-channels)** are at the end of the streamer. Their rate has to match, so it is copied from the first
  real channel before streaming starts
- Buffer lists are members, so that no memory is allocated per call

## Receiving

Without `start`, each `receive` sends a command for exactly that many samples. With it there was one command to stream until stopped.

The timeout of UHD counts from the call, but [that of Mantis](../../README.md#timeouts) from the start time. So for the first block:

1. `issue_start` sends the command, and tells when the samples will come (`first_sample`)
2. `wait_for` sleeps until just before that, as `recv` with a long timeout couldn't be interrupted. It checks for `stop` every 5 ms, and
   reads the clock of the radio about once per second, as it drifts away from that of the computer
3. `recv` gets the time that is left, plus the timeout

`stop` works while another thread receives:

- `stopping` makes `receive` step aside. Without it a thread that receives in a loop might never let go of the lock
- After the stop command, samples that were on their way are received and dropped, for up to a second. Otherwise they would show up in
  the next `receive`

Samples of dead channels go into `trash`.

The destructor stops the radio if it is still streaming. If that fails it only warns, as the radio is probably gone.

## Sending

- `in_burst` is true between the first samples and `end_of_burst`. Only a send that starts a burst gets a start time of its own
- Metadata is only cleared if something was sent, so a send that timed out can be repeated as it is
- Dead channels get zeros, and the lowest gain for as long as the stream exists. Their old gain is restored afterwards
- Messages of dead channels are skipped. UHD numbers channels by their place in the streamer, which is translated back

Sending has no lock, as only one thread may do it. `recv_async_message` may be called from another one.

## The factory

Turns channels into their numbers, and creates a stream. What UHD throws meanwhile is caught by the
[channel_allocator](channel_allocator.md), and becomes `STREAM_FAILURE`.

## When you change this

- Run `test_uhd.cpp` and `test_uhd_allocations.cpp`, which needs UHD. `docker build .` has it
- They use a fake radio. Say so, and check with `multi_channel_check` from the examples once there is a real one

## See also

[i_stream](i_stream.md#rules-for-an-implementation) · [uhd_channels](uhd_channels.md) · [virtual_streams](virtual_streams.md) ·
[mrx_metadata](mrx_metadata.md#timeout)
