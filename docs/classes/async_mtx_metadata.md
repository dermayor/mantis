# async_mtx_metadata

`mantis::go::async_mtx_metadata` · [async_mtx_metadata.h](../../include/mantis/lib/classes/metadata/async_mtx_metadata.h) · in
Python `mantis.async_mtx_metadata`

A message from the radio about samples that you sent a while ago. "Async" because it comes on its own, and not as the result of
the `send` it is about. You get them from `recv_async_message` of an [mtx_channel](mtx_channel.md) or a [pipe](mpipe.md).

| Field                        | Meaning                                                                                            |
|------------------------------|----------------------------------------------------------------------------------------------------|
| `code`                       | what happened, one of [`async_mtx_metadata_error_codes`](errors.md#metadata_errors)                |
| `channel`                    | number of the channel it is about, which matters for a pipe                                        |
| `has_time_spec`, `time_spec` | when it happened, in the time of the SDR                                                           |

| Code                                                    | Meaning                                                                           |
|---------------------------------------------------------|-----------------------------------------------------------------------------------|
| `BURST_ACK`                                             | good news: everything up to `end_of_burst` was sent                               |
| `BUFFER_UNDERFLOW` (`UNDERFLOW` in Python)              | the radio ran out of samples in the middle of a burst                             |
| `LATE`                                                  | the samples came after their time                                                 |
| `SEQ_ERROR`, `SEQ_ERROR_IN_BURST`, `UNDERFLOW_IN_PACKET` | samples were lost on their way to the radio                                       |
| `USER_PAYLOAD`                                          | something of your own, from a custom FPGA image. Mantis doesn't pass on the payload |

## Waiting for the end of a burst

```cpp
#include <complex>
#include <mantis/mantis.h>
#include <vector>
using tx_code = mantis::metadata_errors::async_mtx_metadata_error_codes;

mantis::params::msdr_params params;
mantis::params::msdr_params::from_str("name=demo;filename=demo.fc32", params);
mantis::init(1, params);
auto [err, channel] = mantis::get_tx_channel(params, 0);
assert(mantis::errors::succeeded(err));

const std::vector<std::complex<float>> samples(1000);
mantis::go::mtx_metadata metadata{.start_of_burst = true, .end_of_burst = true};
channel->send(samples.data(), samples.size(), metadata);

bool done = false;
mantis::go::async_mtx_metadata message;
while (!done && mantis::errors::succeeded(channel->recv_async_message(message, 1.0))) {
    done = message.code == tx_code::BURST_ACK;
    if (!done) {
        std::cerr << mantis::metadata_errors::mantis_errno(message.code) << "\n";
    }
}
assert(done);
```

```python
import mantis
import numpy as np

tx_code = mantis.metadata_errors.async_mtx_metadata_error_codes
err, params = mantis.msdr_params.from_str("name=demo;filename=demo.fc32")
mantis.init(1, params)
err, channel = mantis.get_tx_channel(params, 0)

metadata = mantis.mtx_metadata()
metadata.start_of_burst = True
metadata.end_of_burst = True
channel.send(np.zeros(1000, dtype=np.complex64), metadata)

done = False
message = mantis.async_mtx_metadata()
while not done and channel.recv_async_message(message, 1.0) == mantis.errors.error_code.SUCCESS:
    done = message.code == tx_code.BURST_ACK
    if not done:
        print(mantis.metadata_errors.mantis_errno(message.code))
assert done
```

- `recv_async_message` returns `TIMEOUT` if there was nothing in time. The message is left as it was, so don't look at it then
- The timeout has to be longer than the burst still takes, including the wait for a scheduled start
- A pipe sends one message **per channel**, so wait for a `BURST_ACK` from each one. Messages about
  [dead channels](mpipe.md#dead-channels) are left out

## While sending

It is fine to call it from another thread while one sends, or after every `send` with a timeout of 0, which only looks. A virtual
channel keeps the last 128 messages and drops older ones. Whoever takes the channel next starts without any.

## Notes

- The codes are flags, so several of them can be in one message. `mantis_errno` then lists all of them
- C++ always needs a timeout. In Python it is optional, and `DEFAULT_TIMEOUT` of the [config](config.md) otherwise
- A virtual channel only sends `BURST_ACK` and `LATE`

## See also

[mtx_channel](mtx_channel.md) · [mtx_metadata](mtx_metadata.md) · [errors](errors.md)
