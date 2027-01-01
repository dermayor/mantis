# Virtual channels

`mantis::driver_impl::virtual_i` · [include/mantis/detail/driver_impl/virtual](../../include/mantis/detail/driver_impl/virtual) ·
internal, but this is also where to look if a virtual SDR does something you didn't expect

Channels without a radio. What you send goes to a file or a socket, and what you receive comes from one.

```text
i_channel<T>  ──  virtual_channel<T>      settings, time, health
                   ├─ virtual_rx_channel   scheduling, metadata      needs read()
                   │   ├─ virtual_rx_channel_file
                   │   └─ virtual_rx_channel_socket
                   └─ virtual_tx_channel   scheduling, messages      needs write()
                       ├─ virtual_tx_channel_file
                       └─ virtual_tx_channel_socket
```

Which one you get depends on the [params](msdr_params.md) and the config, see
[the flow chart](../architecture/README.md#virtual-channel-mode-selection). They are made by the
[virtual_utils](virtual_device_finder.md#virtual_utils).

## Settings

`virtual_channel` stores rate, frequency, gain, LO and power reference in a `virtual_transceiver_properties`, and returns them
when asked. They have no effect on the samples. There is always a power reference, `healthcheck` is always true, `sync` does nothing,
and the time is that of the system.

## Files

- **Tx** opens the file with the first `send`, and **overwrites it**. It stays open for as long as the SDR is managed, so if the
  channel is freed and taken again, the samples are appended. `release` and `init` start over
- **Rx** reads the file in a loop, and goes on where it was when the channel is taken again. If the file doesn't exist yet it is
  tried again with each `receive`
- A file whose size isn't a multiple of a sample ends before the cut one. An empty file is a timeout
- The timeout doesn't matter for tx. Rx waits for at most 0.1 seconds if there is nothing, so that a loop doesn't spin
- With one channel in each direction both use **the same file**, if you set `filename`. So you receive what you sent, over and over.
  With more of them each channel gets a file of its own, and that is no longer the case
- Nothing limits the speed or the size

```cpp
#include <complex>
#include <mantis/mantis.h>
#include <vector>
using samples = std::vector<std::complex<float>>;

mantis::params::msdr_params params;
mantis::params::msdr_params::from_str("name=demo;filename=demo.fc32", params);
mantis::init(1, params);

mantis::go::mtx_metadata tx_metadata;
for (const float value : {1.F, 2.F}) { // taken twice, but the second one appends
    auto [err, tx] = mantis::get_tx_channel(params, 0);
    tx->send(samples(100, {value, 0}).data(), 100, tx_metadata);
}

auto [err, rx] = mantis::get_rx_channel(params, 0);
samples received(250);
mantis::go::mrx_metadata rx_metadata;
assert(rx->receive(received.data(), received.size(), rx_metadata) == 250);
assert(received[0].real() == 1 && received[150].real() == 2);
assert(received[200].real() == 1); // started over
```

## Sockets

Tx is the client and rx the server, see [msocket](msocket.md).

- Rx binds its port when the SDR is opened, so a port that is taken makes `init` fail. It accepts a client once you receive
- Tx tries to connect for 0.1 seconds when the SDR is opened. If nobody is there you get a warning, and it tries again with every
  `send`. This is normal if the other side starts later
- With a `port` in the params, channel `n` of both directions uses `port + n`. So tx 0 is connected to rx 0 of the same SDR. Without
  one, every channel gets the next free number from `DEFAULT_VIRTUAL_PORT` on, and they are **not** connected
- TCP holds back the sender if nobody receives, so `send` times out with only some of the samples sent. UDP loses them instead

## Scheduling

Times are compared to the clock of the system. A late one prints `L`, like UHD does, and is sent or received anyway.

- `wait_for_time_spec` sleeps until the time of a single send or receive. Nothing can interrupt it
- `rx_schedule` is for `start` and `stop`. As a virtual channel never loses samples, continuous receive only means waiting for the
  start time once. This wait ends early if `stop` is called, which the `stop_count` tells it, even if `start` was called again right
  after
- They return a `wait_result`: `ON_TIME`, `LATE`, or `STOPPED`, in which case there is nothing to receive
- `deadline` is a timeout that several channels or steps share. Create it after waiting, and ask for the time that is `left()`

`finish_receive` fills in the [metadata](mrx_metadata.md) afterwards. If samples are both late and incomplete, the code is `TIMEOUT`.

```cpp
#include <mantis/detail/driver_impl/virtual/interface_impl/virtual_rx_channel.h>
using mantis::driver_impl::virtual_i::rx_schedule;
using mantis::driver_impl::virtual_i::wait_result;

rx_schedule schedule;
mantis::go::mrx_metadata metadata;
assert(mantis::errors::succeeded(schedule.start(mantis::time_tag{1}))); // in 1970
assert(schedule.start({}) == mantis::errors::error_code::ALREADY_STREAMING);
assert(schedule.wait(metadata) == wait_result::LATE);
assert(schedule.wait(metadata) == wait_result::ON_TIME); // it only waits once
schedule.stop();
```

## Messages

`async_message_queue` keeps what `recv_async_message` returns, see [async_mtx_metadata](async_mtx_metadata.md). It holds 128 messages
and then drops the oldest, as many programs never ask. A channel has one, and so does each [virtual_tx_stream](virtual_streams.md).
It is thread safe, so one thread can wait for messages while another one sends.

## Part of a pipe

`send`, `receive`, `start` and `stop` throw if the channel belongs to a [pipe](mpipe.md). The streams of the pipe call `read` and
`write` instead, which don't check. That is why those are public, but not for you.

`attach_stream` is ignored, apart from using the moment: the schedule and old messages are cleared, and the `DEFAULT_TIMEOUT` of the
config is copied.

## Writing another kind

Derive from `virtual_rx_channel` and `virtual_tx_channel`, and implement `read` and `write`. They return the number of whole samples,
and must not block for longer than the timeout. The rest is taken care of.

## See also

[i_channel](i_channel.md) · [virtual_streams](virtual_streams.md) · [msocket](msocket.md) ·
[virtual_device_finder](virtual_device_finder.md) · [README](../../README.md#virtual-functionality) ·
[sockets in pictures](../architecture/README.md#virtual-sockets)
