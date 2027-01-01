# mpipe

`mantis::go::mpipe` · [mpipe.h](../../include/mantis/lib/classes/mpipe/mpipe.h) · in Python `mantis.mpipe`

Several channels of **one** SDR that are streamed together: one call sends or receives on all of them, and they stay aligned.
Sample `n` of every rx buffer was received at the same time. Any mix of tx and rx channels is fine, and so is a single one.

Use a pipe for

- two rx (or two tx) channels of a B210, which can't be used any other way
- anything that compares channels: direction finding, MIMO, a reference next to a signal

If the channels have nothing to do with each other, take them one by one with [`get_tx_channel`](entry_points.md). Channels of
different SDRs can't be in the same pipe.

## Opening one

`pipe_init_params` ([mpipe_init_params.h](../../include/mantis/lib/classes/mpipe/mpipe_init_params.h)) says what you want:

| Field                        | Meaning                                                                                     |
|------------------------------|---------------------------------------------------------------------------------------------|
| `source_params`              | which SDR, see [msdr_params](msdr_params.md#matching)                                       |
| `tx_chan_num`, `rx_chan_num` | how many. The first free ones are used                                                      |
| `tx_channels`, `rx_channels` | exactly these, in this order. Instead of a number (if you give both they have to agree)     |

```cpp
#include <complex>
#include <mantis/mantis.h>
#include <vector>

mantis::params::msdr_params params;
mantis::params::msdr_params::from_str("name=demo;tx_channel_count=2;rx_channel_count=2;"
                                      "host=127.0.0.1;port=7800;socket_type=1", params);
mantis::init(1, params);

mantis::params::pipe_init_params pipe_params;
pipe_params.source_params = params;
pipe_params.tx_chan_num = 2;
pipe_params.rx_channels = {1, 0}; // the first buffer is channel 1
auto [err, pipe] = mantis::open_pipe(pipe_params);
assert(mantis::errors::succeeded(err));

pipe->set_tx_rate(1e6); // all tx channels at once. They need the same rate
pipe->set_rx_rate(1e6);
pipe->get_rx_channels()[0]->set_gain(30); // or one of them, here channel 1
```

```python
import mantis
import numpy as np

err, params = mantis.msdr_params.from_str(
    "name=demo;tx_channel_count=2;rx_channel_count=2;host=127.0.0.1;port=7810;socket_type=1"
)
mantis.init(1, params)

pipe_params = mantis.pipe_init_params()
pipe_params.source_params = params
pipe_params.tx_chan_num = 2
pipe_params.rx_channels = [1, 0]  # the first row is channel 1. Assign a list, append has no effect
err, pipe = mantis.open_pipe(pipe_params)
assert err == mantis.errors.error_code.SUCCESS

pipe.set_tx_rate(1e6)  # all tx channels at once. They need the same rate
pipe.set_rx_rate(1e6)
pipe.get_rx_channels()[0].set_gain(30)  # or one of them, here channel 1
```

## Streaming

In C++ give a pointer for every channel, in the order of `get_tx_channels()` / `get_rx_channels()`. In Python use an array with a
row for every channel.

```cpp
using sample = std::complex<float>;
const std::vector<sample> ones(1000, {1, 0}), twos(1000, {2, 0});
mantis::go::mtx_metadata tx_metadata{.start_of_burst = true, .end_of_burst = true};
assert(pipe->send<sample>({ones.data(), twos.data()}, 1000, tx_metadata) == 1000);

std::vector<sample> first(1000), second(1000);
mantis::go::mrx_metadata rx_metadata;
pipe->start();
const size_t received = pipe->receive<sample>({first.data(), second.data()}, 1000, rx_metadata);
pipe->stop();
assert(received == 1000);
assert(first[0] == sample(2, 0) && second[0] == sample(1, 0)); // in the order of rx_channels
```

```python
tx_data = np.empty((2, 1000), dtype=np.complex64)
tx_data[0] = 1
tx_data[1] = 2
tx_metadata = mantis.mtx_metadata()
tx_metadata.start_of_burst = True
tx_metadata.end_of_burst = True
assert pipe.send(tx_data, tx_metadata) == 1000

rx_data = np.empty((2, 1000), dtype=np.complex64)
pipe.start()
received = pipe.receive(rx_data, mantis.mrx_metadata())
pipe.stop()
assert received == 1000
assert rx_data[0, 0] == 2 and rx_data[1, 0] == 1  # in the order of rx_channels
```
<!-- test python
try:
    pipe.send(tx_data[:, 10:], tx_metadata)
    raise SystemExit("should have failed")
except ValueError:
    pass
assert pipe.send(np.ascontiguousarray(tx_data[:, 10:]), tx_metadata) == 990
-->

- The result is the number of samples of **each** channel, and the same for all of them. Continue from there in every buffer.
  In Python, `tx_data[:, sent:]` doesn't work, as it isn't contiguous. Wrap it in `np.ascontiguousarray`
- [Metadata](mtx_metadata.md) and its timeout count for the whole call, not for each channel
- `start`, `stop` and the two ways to receive are the same as for an [mrx_channel](mrx_channel.md#two-ways-to-receive)
- Messages from `recv_async_message` are about a single channel, see `message.channel`. Every channel sends a `BURST_ACK` of
  its own, so wait for as many as there are tx channels
- Tx and rx aren't aligned with each other unless you schedule both, see
  [pipe_scheduled](../../examples/cpp/pipe_scheduled.cpp)
- On a USRP several channels can only be aligned if they start at a set time. If you don't give one, Mantis picks one 50 ms from
  now. So a single `receive` takes at least that long, and a loop should use `start`

## Dead channels

UHD can't run exactly 3 channels of a B210. For 1 tx + 2 rx, or 2 tx + 1 rx, Mantis turns on the 4th as well. It is
**dead**: you didn't ask for it, can't use it, and nobody else can take it while the pipe is open. `get_dead_tx_channels()` and
`get_dead_rx_channels()` have their numbers. A dead tx channel sends zeros with minimum gain, so some LO leakage is possible.

## Ownership

Like a [channel](i_channel.md#ownership), a pipe is a shared pointer and ends with its last copy. **A channel that you got from
`get_rx_channels()` keeps all channels of the pipe in use**, even when the pipe itself is gone:

```cpp
auto kept = pipe->get_rx_channels().front();
pipe.reset();
auto usage = mantis::get_channel_usage(params).second;
assert(usage.tx[0] == mantis::channel_usage::PIPE); // because of kept

kept.reset();
usage = mantis::get_channel_usage(params).second;
assert(usage.tx[0] == mantis::channel_usage::FREE);
```

Opening and closing a pipe never affects channels that someone else uses.

## Threads

One thread may send while another one receives. Two threads must not do the same thing at once. `stop` may be called while
another thread is receiving.

## What Mantis doesn't check

Both rx channels of a B210 share an LO, and so do both tx channels: tuning one also tunes the other. All channels share the
master clock, which may change when you set a rate. That is up to you, see the [README](../../README.md#b200-series).

## Errors

`open_pipe` returns an [error_code](errors.md):

| Error                                                  | Reason                                                                           |
|--------------------------------------------------------|----------------------------------------------------------------------------------|
| `INVALID_ARGUMENT`                                     | no channels, the same one twice, or the number contradicts the list              |
| `INSUFFICIENT_TX_CHANNELS`, `INSUFFICIENT_RX_CHANNELS` | the SDR doesn't have that many                                                   |
| `INSUFFICIENT_FREE_CHANNELS`                           | it does, but too many are in use                                                 |
| `CHANNEL_IN_USE`                                       | you asked for a specific one that is in use                                      |
| `SHARED_LO_IN_USE`                                     | B200 series: another channel of this direction is in use                         |
| `UNSUPPORTED_CHANNEL_LAYOUT`                           | B200 series: there would be 3 channels, and the 4th can't be added               |
| `INVALID_MCR`                                          | B200 series: `master_clock_rate` over 30.72e6 with two channels in a direction   |
| `STREAM_FAILURE`                                       | the driver refused, the log says why                                             |

`send` and `receive` throw a [`runtime_error`](errors.md#runtime_error) if the number of buffers is wrong, or if the pipe has no
channels in that direction. Python raises a `ValueError` for an array of the wrong shape.

## See also

[channel_allocator](channel_allocator.md) for how channels are picked · [i_stream](i_stream.md) for what moves the samples ·
[examples](../../README.md#examples) · [the flow chart](../architecture/README.md#taking-channels)
