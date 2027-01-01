# mrx_metadata

`mantis::go::mrx_metadata` · [mrx_metadata.h](../../include/mantis/lib/classes/metadata/mrx_metadata.h) · in Python
`mantis.mrx_metadata`

Goes both ways: you tell an [mrx_channel](mrx_channel.md) or a [pipe](mpipe.md) when to `receive` and how long to wait, and
afterwards it tells you when the samples arrived and what went wrong.

| Field                               | Before `receive`                                         | After                                             |
|-------------------------------------|----------------------------------------------------------|---------------------------------------------------|
| `code`                              | not used                                                 | what went wrong, see [below](#code)               |
| `time_spec`, `has_time_spec`        | when to start, set by `set_time_spec`                    | see [below](#time-spec)                           |
| `timeout`                           | seconds to wait, see [below](#timeout)                   | stays as it is                                    |
| `one_packet`                        | USRP: return after a single packet, not once it's full   | stays as it is                                    |
| `start_of_burst`, `end_of_burst`, `more_fragments`, `fragment_offset`, `out_of_sequence`, `eov_positions` | not used | USRP: what UHD says. Virtual: not set, except for `start_of_burst`, which is cleared |

## Code

Look at it after every `receive`, as it is the only way to tell why there are fewer samples than you asked for. It is one of
[`mrx_metadata_error_codes`](errors.md#metadata_errors):

| Code                                       | Meaning                                                | What to do                                              |
|--------------------------------------------|--------------------------------------------------------|---------------------------------------------------------|
| `NO_ERROR`                                 | all good                                               |                                                         |
| `TIMEOUT`                                  | the time was up. What did arrive is in the buffer      | go on, unless there should have been data               |
| `BUFFER_OVERFLOW` (`OVERFLOW` in Python)   | you were too slow, and samples are missing             | go on. Receive bigger blocks, or process them elsewhere |
| `LATE`                                     | the start time had already passed                      | `stop()` if you used `start`, and choose a later time   |
| `BROKEN_CHAIN`, `ALIGNMENT`, `BAD_PACKET`  | trouble inside UHD or with the connection              | `stop()` and `start()` again                            |

Virtual channels only ever give you `NO_ERROR`, `TIMEOUT` and `LATE`.

## Time spec

Without `start`, it sets when to receive a single block:

```cpp
#include <complex>
#include <mantis/mantis.h>
#include <vector>

mantis::params::msdr_params params;
mantis::params::msdr_params::from_str("name=demo;filename=demo.fc32", params);
mantis::init(1, params);
auto [err, channel] = mantis::get_rx_channel(params, 0);
assert(mantis::errors::succeeded(err));
```
<!-- test cpp
auto [tx_err, tx] = mantis::get_tx_channel(params, 0);
mantis::go::mtx_metadata tx_metadata;
tx->send(std::vector<std::complex<float>>(1000).data(), 1000, tx_metadata);
const auto before = channel->get_time_now();
-->
```cpp
std::vector<std::complex<float>> block(1000);
mantis::go::mrx_metadata metadata;
metadata.set_time_spec(channel->get_time_now() + std::chrono::milliseconds(50));
channel->receive(block.data(), block.size(), metadata);

metadata.has_time_spec = false; // otherwise the next block may be scheduled for the past
channel->receive(block.data(), block.size(), metadata);
```
<!-- test cpp
assert(metadata.code == mantis::metadata_errors::mrx_metadata_error_codes::NO_ERROR);
assert((channel->get_time_now() - before).get_real_secs() >= 0.05);
-->

```python
import mantis
import numpy as np

err, params = mantis.msdr_params.from_str("name=demo;filename=demo.fc32")
mantis.init(1, params)
err, channel = mantis.get_rx_channel(params, 0)

block = np.empty(1000, dtype=np.complex64)
metadata = mantis.mrx_metadata()
metadata.set_time_spec(channel.get_time_now() + mantis.time_tag(0, 0.05))
channel.receive(block, metadata)

metadata.has_time_spec = False  # otherwise the next block may be scheduled for the past
channel.receive(block, metadata)
```

Afterwards `time_spec` is the time of the **first sample** on a USRP, and `has_time_spec` is true, which is why it has to be
cleared. A virtual channel puts in the time at which `receive` returned and clears `has_time_spec`, so the mistake doesn't show
there.

After [`start`](mrx_channel.md#continuous-receive) the time spec is ignored, and nothing has to be cleared. On a USRP you still
get the time of every block, which tells you how many samples an overflow cost you.

## Timeout

In seconds. If you leave it empty (`None` in Python), `DEFAULT_TIMEOUT` of the [config](config.md) is used, as it was when the
channel or pipe was opened.

- If the receive has to wait for a start time, it counts **from that time** and not from the call. Both for a time spec and for
  the first receive after `start(time)`
- It has to cover the samples themselves too: a million samples at 1 MHz take a second, so the default of 0.1 isn't enough for
  that in one call
- A loop that should stop when you ask it to can only do so between two calls, so don't make it too long

## Notes

- It is a plain struct, without locks. Use one per thread
- In Python, the end-of-vector positions are `get_eov_positions()` and `set_eov_positions()`. Hardly any program needs them

## See also

[mrx_channel](mrx_channel.md) · [errors](errors.md) · [time_tag](time_tag.md) · [mtx_metadata](mtx_metadata.md) ·
[timeouts in the README](../../README.md#timeouts)
