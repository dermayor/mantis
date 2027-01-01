# mtx_channel

`mantis::go::mtx_channel` · [mtx_channel.h](../../include/mantis/lib/classes/mchannel/mtx_channel.h),
[i_tx_channel.h](../../include/mantis/lib/driver_specific/interfaces/i_tx_channel.h) · in Python `mantis.mtx_channel`

One tx channel of an SDR, which you took with [`get_tx_channel`](entry_points.md). It sends samples, and tells you afterwards
what became of them. Rate, frequency, gain, time and ownership work the same for both directions, and are described in
[i_channel](i_channel.md). To send on several channels at once use a [pipe](mpipe.md).

## Sending

```cpp
#include <complex>
#include <mantis/mantis.h>
#include <vector>

mantis::params::msdr_params params;
mantis::params::msdr_params::from_str("name=demo;filename=demo.fc32", params);
mantis::init(1, params);
auto [err, channel] = mantis::get_tx_channel(params, 0);
assert(mantis::errors::succeeded(err));
channel->set_rate(1e6);
channel->set_freq(100e6, std::nullopt);
channel->set_gain(0);

const std::vector<std::complex<float>> samples(10'000, {0.5, 0});
mantis::go::mtx_metadata metadata{.start_of_burst = true, .end_of_burst = true};

size_t total = 0;
while (total < samples.size() && channel->is_valid()) {
    // may send less than you asked for, so continue from there
    total += channel->send(samples.data() + total, samples.size() - total, metadata);
}
assert(total == samples.size());
```

```python
import mantis
import numpy as np

err, params = mantis.msdr_params.from_str("name=demo;filename=demo.fc32")
mantis.init(1, params)
err, channel = mantis.get_tx_channel(params, 0)
assert err == mantis.errors.error_code.SUCCESS
channel.set_rate(1e6)
channel.set_freq(100e6)
channel.set_gain(0)

samples = np.full(10_000, 0.5, dtype=np.complex64)  # complex64 is fc32
metadata = mantis.mtx_metadata()
metadata.start_of_burst = True
metadata.end_of_burst = True

total = 0
while total < len(samples) and channel.is_valid():
    # may send less than you asked for, so continue from there
    total += channel.send(samples[total:], metadata)
assert total == len(samples)
```

`send` returns the number of **samples** that were accepted. Fewer means that the time was up, see
[the timeout](mtx_metadata.md#timeout). That isn't an error by itself. 0 over and over usually means that nobody listens to the
socket of a virtual SDR, or that the radio is gone. So decide when to give up, which the loop above doesn't.

`std::complex<float>` / `complex64` has to match `CPU_SAMPLE_FORMAT` of the [config](config.md). On a USRP a sample of the
wrong size throws. **A virtual channel doesn't check**, and writes whatever bytes it is given.

## Bursts

A radio has to send without gaps from `start_of_burst` to `end_of_burst`. If the next samples are late it runs dry, which is an
underflow. So:

- Set `start_of_burst` for the first `send`. Mantis clears it for you afterwards
- Set `end_of_burst` for the last one. If you only know afterwards that it was the last, send 0 samples with it
- Prepare the samples before you start, or make them in another thread

[mtx_metadata](mtx_metadata.md) has the details, and how to start at a set time.

## What became of them

`send` returns once the samples are in a buffer, long before they are in the air. What happens there is reported by
`recv_async_message`, as an [async_mtx_metadata](async_mtx_metadata.md):

```cpp
using tx_code = mantis::metadata_errors::async_mtx_metadata_error_codes;
mantis::go::async_mtx_metadata message;
assert(mantis::errors::succeeded(channel->recv_async_message(message, 1.0))); // waits for up to a second
assert(message.code == tx_code::BURST_ACK);                                   // everything was sent
```

```python
tx_code = mantis.metadata_errors.async_mtx_metadata_error_codes
message = mantis.async_mtx_metadata()
assert channel.recv_async_message(message, 1.0) == mantis.errors.error_code.SUCCESS
assert message.code == tx_code.BURST_ACK  # everything was sent
```

**Wait for `BURST_ACK` before you let go of the channel.** Closing it drops whatever the radio hasn't sent yet.

## Ownership and threads

See [i_channel](i_channel.md#ownership). One thread sends. Another one may call `recv_async_message` meanwhile.

## Virtual channels

What you send ends up in a file or a socket, see [virtual channels](virtual_channels.md). What differs from a radio:

- It is as fast as your disk. An endless loop fills it within minutes, so limit it
- There are no underflows. The only messages are `BURST_ACK` and `LATE`

## Common mistakes

- **Sending with a channel of a pipe.** It throws a [`runtime_error`](errors.md#runtime_error), only the pipe can send
- **Ignoring the result of `send`**, which silently drops samples
- **Forgetting `end_of_burst`**, which ends in an underflow and never gives you a `BURST_ACK`
- **Starting `send` from the beginning of the buffer** after only some of it was sent

## See also

[mtx_metadata](mtx_metadata.md) · [async_mtx_metadata](async_mtx_metadata.md) · [i_channel](i_channel.md) · [mpipe](mpipe.md) ·
[what a call looks like inside](../architecture/README.md#acquiring-and-using-a-channel)
