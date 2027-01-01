# mrx_channel

`mantis::go::mrx_channel` · [mrx_channel.h](../../include/mantis/lib/classes/mchannel/mrx_channel.h),
[i_rx_channel.h](../../include/mantis/lib/driver_specific/interfaces/i_rx_channel.h) · in Python `mantis.mrx_channel`

One rx channel of an SDR, which you took with [`get_rx_channel`](entry_points.md). Rate, frequency, gain, time and ownership
work the same for both directions, and are described in [i_channel](i_channel.md). To receive from several channels at once use
a [pipe](mpipe.md).

## Two ways to receive

|                         | One block                                         | Continuously                                          |
|-------------------------|---------------------------------------------------|-------------------------------------------------------|
| How                     | `receive`                                         | `start`, `receive` in a loop, `stop`                  |
| Between two calls       | samples are lost                                  | nothing is lost, as long as you keep up               |
| Starting at a set time  | [`set_time_spec`](mrx_metadata.md) before each    | `start(time)`                                         |
| Good for                | a look at the spectrum, measuring power           | recording, demodulating                               |

```cpp
#include <complex>
#include <mantis/mantis.h>
#include <vector>

mantis::params::msdr_params params;
mantis::params::msdr_params::from_str("name=demo;filename=demo.fc32", params);
mantis::init(1, params);
auto [err, channel] = mantis::get_rx_channel(params, 0);
assert(mantis::errors::succeeded(err));
channel->set_rate(1e6);
channel->set_freq(100e6, std::nullopt);
channel->set_gain(20);
```
<!-- test cpp
auto [tx_err, tx] = mantis::get_tx_channel(params, 0);
mantis::go::mtx_metadata tx_metadata;
tx->send(std::vector<std::complex<float>>(1000, {1, 0}).data(), 1000, tx_metadata); // something to receive
-->
```cpp
using rx_code = mantis::metadata_errors::mrx_metadata_error_codes;
std::vector<std::complex<float>> samples(10'000);
mantis::go::mrx_metadata metadata;

channel->start();
size_t total = 0;
while (total < samples.size() && channel->is_valid()) {
    total += channel->receive(samples.data() + total, samples.size() - total, metadata);
    if (metadata.code == rx_code::BUFFER_OVERFLOW) {
        std::cerr << "Too slow, some samples were lost\n";
    } else if (metadata.code != rx_code::NO_ERROR) {
        std::cerr << mantis::metadata_errors::mantis_errno(metadata.code) << "\n";
        break;
    }
}
channel->stop();
assert(total == samples.size());
```

```python
import mantis
import numpy as np

err, params = mantis.msdr_params.from_str("name=demo;filename=demo.fc32")
mantis.init(1, params)
err, channel = mantis.get_rx_channel(params, 0)
assert err == mantis.errors.error_code.SUCCESS
channel.set_rate(1e6)
channel.set_freq(100e6)
channel.set_gain(20)
```
<!-- test python
mantis.get_tx_channel(params, 0)[1].send(np.ones(1000, dtype=np.complex64), mantis.mtx_metadata())
-->
```python
rx_code = mantis.metadata_errors.mrx_metadata_error_codes
samples = np.empty(10_000, dtype=np.complex64)  # receive fills an array, it doesn't make one
metadata = mantis.mrx_metadata()

channel.start()
total = 0
while total < len(samples) and channel.is_valid():
    total += channel.receive(samples[total:], metadata)
    if metadata.code == rx_code.OVERFLOW:  # BUFFER_OVERFLOW in C++
        print("Too slow, some samples were lost")
    elif metadata.code != rx_code.NO_ERROR:
        print(mantis.metadata_errors.mantis_errno(metadata.code))
        break
channel.stop()
assert total == len(samples)
```

`receive` returns the number of **samples**, which may be less than you asked for. Why is in
[`metadata.code`](mrx_metadata.md#code). Only the first ones of the buffer are valid then, the rest is whatever was there
before.

## Continuous receive

- `start` returns `ALREADY_STREAMING` if it is running. Nothing changes in that case
- After `start(time)` the first `receive` waits for that time. Its [timeout](mrx_metadata.md#timeout) only counts from there
- If that time had already passed when it was needed, a radio never starts: `receive` fails with `LATE`. Call `stop()` before
  you try again. A virtual SDR also says `LATE`, but delivers the samples anyway
- `stop` may be called from another thread, and ends the wait for a start time early. It drops what arrived but wasn't received
- Calling `stop` without `start` does nothing
- An overflow doesn't end it, there is a gap and it goes on

## Ownership and threads

See [i_channel](i_channel.md#ownership). One thread receives. Freeing the channel stops it.

## Virtual channels

They read a file or a socket, see [virtual channels](virtual_channels.md). What differs from a radio:

- Nothing is ever lost between two calls, so forgetting `start` only shows on a radio
- A file starts over when it ends, and is read as fast as possible. Use your own timer if the speed matters

## Common mistakes

- **Receiving in a loop without `start`**. It works, but has gaps
- **Using the same metadata for the next single block.** See [the time spec](mrx_metadata.md#time-spec)
- **Receiving with a channel of a pipe.** It throws a [`runtime_error`](errors.md#runtime_error), only the pipe can receive
- **Processing in the loop that receives** at high rates. Do it in another thread, otherwise you get overflows

## See also

[mrx_metadata](mrx_metadata.md) · [i_channel](i_channel.md) · [mpipe](mpipe.md) ·
[timeouts in the README](../../README.md#timeouts)
