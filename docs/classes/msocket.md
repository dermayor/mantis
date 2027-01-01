# msocket

`mantis::net::msocket` · [msocket.h](../../include/mantis/detail/driver_impl/virtual/socket/net_utils/msocket.h) · internal

A TCP or UDP socket that behaves the way a channel needs it to: no call takes longer than its timeout, connections come back on their
own, and samples are never cut in half. Used by the [virtual channels](virtual_channels.md#sockets). What to connect to comes from
[msocket_params](msdr_params.md#msocket_params), in which host, port and type have to be set by now.

An object is either a **client** (`connect`, `send`) or a **server** (`bind`, `recv`), never both.

```cpp
#include <mantis/detail/driver_impl/virtual/socket/net_utils/msocket.h>
using ec = mantis::errors::error_code;

mantis::params::msocket_params params;
params.host = "127.0.0.1";
params.port = 7820;
params.type = SOCK_STREAM;

mantis::net::msocket server(params), client(params);
assert(server.bind() == ec::SUCCESS);

constexpr size_t SAMPLE = 8; // bytes, for complex floats
const std::vector<char> sent(10 * SAMPLE, 'x');
assert(client.send(sent.data(), sent.size(), SAMPLE, 1.0) == std::pair(ec::SUCCESS, sent.size())); // connects first

std::vector<char> received(20 * SAMPLE);
const auto [err, bytes] = server.recv(received.data(), received.size(), SAMPLE, 0.1); // accepts first
assert(err == ec::TIMEOUT && bytes == sent.size()); // less than asked for, but not nothing
```

## Results

`send` and `recv` return a code **and** the number of bytes, and both matter: `TIMEOUT` with some bytes is normal. Only a broken host,
port or type throws.

## Whole samples

TCP is a stream of bytes, so the time may be up in the middle of a sample. `granularity` is the size of one:

- **recv** returns whole samples only. The rest waits in `pending` for the next call
- **send** counts a cut sample as sent, and sends the rest of it before anything else the next time. Otherwise the other side would
  be off by a few bytes from then on
- If the connection is lost, the cut sample is dropped. The next client starts with a whole one

UDP packets are at most 64000 bytes (9216 on macOS), which is a multiple of every sample size. `recv` always has room for the largest
possible packet, since UDP throws away what doesn't fit.

## Connections

- The client connects by itself in `send`, and keeps trying every 20 ms until the time is up. If the server goes away, the next
  `send` connects again
- The server takes one client at a time. Once it's gone, `recv` waits for the next one
- UDP has no connections. "Connected" only means that there is an address to send to, and lost packets are never noticed

## Differences between systems

The code for macOS looks odd in places, but has reasons: there is no `MSG_NOSIGNAL`, so `SIGPIPE` is turned off for each socket, and a
full UDP buffer fails with `ENOBUFS` instead of blocking. What both share is in [fd_utils](utilities.md#fd_utils).

## Threads

Not thread safe. A channel has one of its own.

## See also

[virtual channels](virtual_channels.md#sockets) · [sequence of a connection](../architecture/README.md#virtual-sockets)
