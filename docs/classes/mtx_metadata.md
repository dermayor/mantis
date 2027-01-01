# mtx_metadata

`mantis::go::mtx_metadata` · [mtx_metadata.h](../../include/mantis/lib/classes/metadata/mtx_metadata.h) · in Python
`mantis.mtx_metadata`

What you tell an [mtx_channel](mtx_channel.md) or a [pipe](mpipe.md) about the samples you `send`: whether a burst starts or
ends, when to send it, and how long to wait.

| Field            | Meaning                                                | After `send`                                    |
|------------------|--------------------------------------------------------|-------------------------------------------------|
| `start_of_burst` | these are the first samples of a burst                 | cleared                                         |
| `end_of_burst`   | these are the last ones                                | stays as it is                                  |
| `time_spec`      | when to send the first sample. Use `set_time_spec`     | stays, but isn't used any more                  |
| `has_time_spec`  | whether `time_spec` counts. Set by `set_time_spec`     | cleared                                         |
| `timeout`        | seconds to wait, see below                             | stays as it is                                  |
| `eov_positions`, `eov_positions_size` | end-of-vector positions, passed on to UHD | stay as they are                        |

`send` clears `start_of_burst` and `has_time_spec`, so the same object can be used for a whole burst. Only its beginning is
scheduled, the rest follows it:

```cpp
#include <complex>
#include <mantis/mantis.h>
#include <vector>

mantis::params::msdr_params params;
mantis::params::msdr_params::from_str("name=demo;filename=demo.fc32", params);
mantis::init(1, params);
auto [err, channel] = mantis::get_tx_channel(params, 0);
assert(mantis::errors::succeeded(err));

const std::vector<std::complex<float>> block(1000);
mantis::go::mtx_metadata metadata{.start_of_burst = true};
metadata.set_time_spec(channel->get_time_now() + std::chrono::milliseconds(50));
metadata.timeout = 0.5;

channel->send(block.data(), block.size(), metadata); // at the set time
assert(!metadata.has_time_spec && !metadata.start_of_burst);
channel->send(block.data(), block.size(), metadata); // right after the first block
metadata.end_of_burst = true;
channel->send(block.data(), block.size(), metadata); // the last one
```

```python
import mantis
import numpy as np

err, params = mantis.msdr_params.from_str("name=demo;filename=demo.fc32")
mantis.init(1, params)
err, channel = mantis.get_tx_channel(params, 0)

block = np.zeros(1000, dtype=np.complex64)
metadata = mantis.mtx_metadata()
metadata.start_of_burst = True
metadata.set_time_spec(channel.get_time_now() + mantis.time_tag(0, 0.05))
metadata.timeout = 0.5

channel.send(block, metadata)  # at the set time
assert not metadata.has_time_spec and not metadata.start_of_burst
channel.send(block, metadata)  # right after the first block
metadata.end_of_burst = True
channel.send(block, metadata)  # the last one
```

On a USRP both are only cleared if something was sent. So if `send` returned 0 because its time was up, the next one still is
the scheduled start.

## Timeout

In seconds. If you leave it empty (`None` in Python), `DEFAULT_TIMEOUT` of the [config](config.md) is used, as it was when the
channel or pipe was opened. What it counts differs:

- **Virtual SDR**: `send` waits for the time spec first, however long that takes, and only then starts to count
- **USRP**: it accepts samples ahead of their time. The timeout is how long to wait for space in its buffer. If you schedule
  something far ahead and send more than fits, `send` returns early with what did fit

Either way fewer samples may be sent than you asked for, see [sending](mtx_channel.md#sending).

## Too late

If the time has already passed, `send` doesn't tell you. You find out with
[`recv_async_message`](async_mtx_metadata.md), whose code is `LATE`. A radio drops the samples, a virtual SDR prints `L` and
sends them anyway. Leave enough time between now and the start, tens of milliseconds at least.

## Notes

- Always take times from `get_time_now()` of the channel. See [time_tag](time_tag.md)
- A few samples without `start_of_burst` and `end_of_burst` are sent too, but leave the burst open
- `eov_positions` is a pointer to an array of yours, which has to exist until `send` returns. In Python it is a list, and
  kept alive for you. Hardly any program needs it
- It is a plain struct, without locks. Use one per thread

## See also

[mtx_channel](mtx_channel.md) · [async_mtx_metadata](async_mtx_metadata.md) · [mrx_metadata](mrx_metadata.md) ·
[timeouts in the README](../../README.md#timeouts)
