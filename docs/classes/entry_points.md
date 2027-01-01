# Entry points

`mantis::init`, `mantis::find`, `mantis::get_tx_channel`... ·
[bindings.h](../../include/mantis/lib/bindings.h) · in Python `mantis.init`, `mantis.find`...

The functions every program starts with. They find and open SDRs, and hand out their channels. There is no object to create
or to pass around: all of them talk to the one [device_manager](device_manager.md) of the process, which is created by the
first call.

## The usual order

1. Describe the SDR with [msdr_params](msdr_params.md)
2. `init` opens it. From then on Mantis manages it, and nobody else on the computer can use it
3. Take an [mtx_channel](mtx_channel.md), an [mrx_channel](mrx_channel.md), or a whole [pipe](mpipe.md)
4. Stream. Let go of the channel once done, which frees it
5. `release` closes the SDR. This is optional, ending the program does it as well

```cpp
#include <mantis/mantis.h>
using mantis::errors;

mantis::params::msdr_params params;
mantis::params::msdr_params::from_str("name=demo;filename=demo.fc32", params);

if (const auto err = mantis::init(1, params); !errors::succeeded(err)) {
    std::cerr << "Could not open the SDR: " << errors::mantis_errno(err) << "\n";
    return;
}
auto [err, channel] = mantis::get_tx_channel(params, 0);
assert(errors::succeeded(err)); // and only then use channel, as it is a nullptr otherwise

channel.reset();                // free again
assert(errors::succeeded(mantis::release(params)));
assert(mantis::get_connected().empty());
```

```python
import mantis
from mantis import errors as me

err, params = mantis.msdr_params.from_str("name=demo;filename=demo.fc32")
err = mantis.init(1, params)
if err != me.error_code.SUCCESS:
    raise SystemExit("Could not open the SDR: " + me.mantis_errno(err))

err, channel = mantis.get_tx_channel(params, 0)
assert err == me.error_code.SUCCESS  # and only then use channel, as it is None otherwise

del channel  # free again
assert mantis.release(params) == me.error_code.SUCCESS
assert mantis.get_connected() == []
```

Python returns the same pairs as C++, as a tuple.

## What each one does

| Function                                       | Result                                                                            |
|------------------------------------------------|-----------------------------------------------------------------------------------|
| `find(params)`                                 | radios that are attached but not managed by this process. Opens nothing            |
| `init(num, params)`                            | opens `num` SDRs which match. All of them or none, except for `init(0, ...)`       |
| `init_all(params)`                             | same as `init(0, params)`: every radio that matches and can be opened              |
| `get_connected()`                              | params of all managed SDRs, also of those that failed since                        |
| `get_tx_channel` / `get_rx_channel(params, n)` | channel `n`, which now belongs to you                                              |
| `open_pipe(pipe_params)`                       | several channels of one SDR, see [mpipe](mpipe.md)                                 |
| `get_channel_usage(params)`                    | who uses what, see [channel_usage](channel_usage.md)                               |
| `release(params)`                              | closes **all** matching SDRs, or none if a channel of one of them is in use        |
| `get_dpdk_status()`                            | whether DPDK can be used, see [dpdk_status](dpdk_status.md)                         |

## Which SDR you get

Every function takes the SDR by its params, and [`msdr_params::compare`](msdr_params.md#matching) decides what matches. A
field that you leave empty matches anything, so empty params match every SDR with default settings.

- `init` opens the first ones it finds. `get_tx_channel`, `get_rx_channel` and `open_pipe` go through the matching SDRs in
  the order they were opened, and use **the first one that can give you what you asked for**. With two radios and vague
  params, asking for channel 0 twice gives you channel 0 of both
- If none can, you get the error of the last one that was tried
- So be specific (`serial`, `addr` or `name`) as soon as there is more than one SDR

## When you get a virtual SDR

- With `ALLOW_VIRTUAL` in the [config](config.md), `init` makes up for missing radios with virtual SDRs. If a radio was
  unplugged you may therefore get a virtual one **without an error**. Check `is_virtual` of the params of your channel if it
  matters, or leave `ALLOW_VIRTUAL` off
- With `FORCE_VIRTUAL` too, `init` never opens a radio. `find` still shows them
- A radio which was found but couldn't be opened is an error. It is never replaced
- `init(0, ...)` and `init_all` never create virtual SDRs, and `find` never returns any, as they only exist once `init` makes
  them

## Threads

All of them may be called from any thread. Opening a radio takes seconds, and the other functions wait for it meanwhile.
Streaming doesn't: [the locks](../architecture/README.md#threads-and-locks) aren't involved in `send` and `receive`. Python
releases the GIL during all of them.

## Errors

They return an [error_code](errors.md). A bad config file is the exception: the first call reads it, and throws a
[`runtime_error`](errors.md#runtime_error) if it is invalid, or if `MANTIS_CONFIG_FILE` names one that doesn't exist.

| Error                                                           | From                | Usual reason                                           |
|-----------------------------------------------------------------|---------------------|--------------------------------------------------------|
| `NO_SDRS_FOUND`                                                 | `init_all`          | nothing attached that matches                          |
| `INSUFFICIENT_SDRS_FOUND`                                       | `init`              | fewer than `num` radios (or none) that match, and virtual ones aren't allowed |
| `INVALID_MCR`                                                   | `init`              | the radio can't do this `master_clock_rate`            |
| `SDR_INIT_FAILURE`                                              | `init`              | driver error, or the port of a virtual SDR is taken    |
| `NO_SDRS_CONNECTED`                                             | everything else     | `init` wasn't called, or failed                        |
| `NO_MATCHING_SDR`                                               | everything else     | see [the traps of matching](msdr_params.md#matching)   |
| `INVALID_SDR`                                                   | taking channels     | the radio was disconnected. `release` it, then `init`  |
| `CHANNEL_IN_USE`                                                | taking, `release`   | someone still holds it, see below                      |
| `SHARED_LO_IN_USE`, `UNSUPPORTED_CHANNEL_LAYOUT`                | taking channels     | [rules of the B200 series](channel_allocator.md#rules) |

## Common mistakes

- **Not checking the error before using the channel.** It is a `nullptr` / `None` on failure
- **Calling `init` twice for the same radio.** It is managed already, so it isn't found again. With `ALLOW_VIRTUAL` the second
  call gives you a virtual SDR
- **`CHANNEL_IN_USE` from `release`.** A copy of the channel is still around: in another thread, in a list, or in Python also
  in an object that came from it, such as the result of `get_params()`

## See also

[msdr_params](msdr_params.md) · [mpipe](mpipe.md) · [errors](errors.md) · [device_manager](device_manager.md) ·
[how initialization works](../architecture/README.md#initialization)
