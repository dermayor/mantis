# channel_allocator

`mantis::allocator`, with `channel_rules` and `channel_lease` ·
[channel_allocator.h](../../include/mantis/detail/device_manager/channel_allocator.h),
[channel_allocator.cpp](../../src/detail/device_manager/channel_allocator.cpp) · internal

Hands out the channels of an [msdr](msdr.md), alone or as a [pipe](mpipe.md), and takes them back. It decides whether the SDR can
do what was asked for, and creates the [streams](i_stream.md). There is no class called `channel_allocator`, just functions:
`take_tx_channel`, `take_rx_channel`, `open_pipe` and `get_rules`.

The order of its decisions is in [a flow chart](../architecture/README.md#taking-channels).

## Rules

What an SDR can't do is a `channel_rules`, which `get_rules(params)` chooses by `type`. By default there are none. For `b200`:

| Field               | Value     | Effect                                                                                                     |
|---------------------|-----------|------------------------------------------------------------------------------------------------------------|
| `shared_lo`         | `true`    | two channels of the same direction only in one pipe, otherwise `SHARED_LO_IN_USE`                          |
| `no_three_channels` | `true`    | if exactly 3 would be on, the 4th is turned on too, as a [dead channel](mpipe.md#dead-channels)            |
| `max_dual_mcr`      | `30.72e6` | highest `master_clock_rate` with two channels in a direction, otherwise `INVALID_MCR`                      |

They go by type and not by driver, so a **virtual SDR with `type=b200` behaves like a real one**. New restrictions belong here, and
not in a driver:

```cpp
#include <mantis/detail/device_manager/channel_allocator.h>
using ec = mantis::errors::error_code;
namespace allocator = mantis::allocator;

mantis::params::msdr_params params;
params.type = "b200";
params.filename = "demo.fc32";
mantis::go::msdr sdr(params, 2, 2);

auto [err, rx] = allocator::take_rx_channel(sdr, 0);
assert(err == ec::SUCCESS);
assert(allocator::take_rx_channel(sdr, 0).first == ec::CHANNEL_IN_USE);
assert(allocator::take_rx_channel(sdr, 1).first == ec::SHARED_LO_IN_USE);

// 2 tx would make it 3. The 4th can't join, as rx 0 already has a stream that must not be changed
assert(allocator::open_pipe(sdr, {.tx_chan_num = 2}).first == ec::UNSUPPORTED_CHANNEL_LAYOUT);

rx.reset(); // free again
auto [pipe_err, pipe] = allocator::open_pipe(sdr, {.tx_chan_num = 2, .rx_chan_num = 1});
assert(pipe_err == ec::SUCCESS);
assert(pipe->get_dead_rx_channels() == std::vector<size_t>{1});
```

## The lease

`channel_lease` is what ties channels, streams and GPIO together. It owns the streams and the
[msdr_control](msdr_control.md), and lists the channels that were taken at once, dead ones too.

Every pointer that a user gets refers to a channel, but **keeps the lease alive**: an aliasing `shared_ptr`. There is nothing to give
back by hand, and it doesn't matter in which order channels and pipes go. Once the last pointer is gone, the destructor of the lease

1. takes the streams away from the channels, and closes them
2. closes the control, which turns GPIO pins into inputs. After the streams, as a pin may switch something they need
3. marks the channels as `FREE`

This runs in whichever thread dropped the last pointer, while holding the stream lock. So letting go of a channel may take a moment,
as UHD has to stop first.

## Never disturb others

A stream is never changed once it exists. If a request could only work by changing one that is in use, it fails. That is the
reason for `UNSUPPORTED_CHANNEL_LAYOUT`, and a design decision: don't "fix" it by closing a stream and opening a bigger one.

Two things do reach beyond the new channels, and both only for the B200 series:

- **Rates of free channels** are set to 1 MHz if they are too fast for two channels, before a stream with two in a direction is made.
  UHD counts them when it chooses the master clock, and would fail otherwise. Channels in use are left alone
- **The master clock** may change when a stream is created, unless `master_clock_rate` is set. That is UHD's decision, and up to the
  [user](../../README.md#b200-series)

## Locks

`take` and the destructor of the lease hold the stream lock of the msdr. Users come through the [device_manager](device_manager.md),
whose lock is held too while taking, but not while freeing.

## Helpers

`request` is what is wanted in one direction: a number, or specific channels. `make_request` refuses duplicates, and a number that
contradicts the list. `pick` chooses the channels, and `pick_dead` one that is free to be the 4th.

## See also

[mpipe](mpipe.md#errors) for what the errors mean to users · [i_stream](i_stream.md) · [gpio_bank](gpio_bank.md) ·
[channel_usage](channel_usage.md)
