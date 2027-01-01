# device_manager

`mantis::device_manager` · [device_manager.h](../../include/mantis/detail/device_manager/device_manager.h) · internal

Owns every SDR of the process. The [entry points](entry_points.md) do nothing but call the function of the same name here, so what
each one returns is described there. This page is about what happens inside.

## Life

`get_instance()` creates it on first use, and it exists until the program ends. Its constructor

1. reads the [config](config.md), which may throw. The next call tries again in that case
2. creates the SDRs of `VIRTUAL_MSDRS`, if `USE_CONFIG_MSDRS` is on
3. starts the monitoring thread

The destructor stops that thread. Channels that someone still holds by then keep working, as they don't refer to the manager.

Being a singleton, it is shared by everything in the process. That is why every test case runs in a process of its own.

## Opening SDRs

`init_internal` decides which driver gets to open something. UHD goes first, and what is missing is made up for by virtual SDRs if
they are allowed. [The flow chart](../architecture/README.md#initialization) has every case. What matters when you change it:

- Either all requested SDRs are opened or none, except for `init_all`
- **A radio that is there but fails is an error.** Falling back to a virtual one would hide the problem
- A radio that was asked for by its address over DPDK is never replaced either
- New SDRs go to the end of `connected_sdrs`, and that is the order in which they are searched

## Finding the right one

`with_sdr(params, func)` is behind everything that takes an SDR by its params. It calls `func` for each valid SDR that
[matches](msdr_params.md#matching), until one succeeds, and returns the last error if none does. So with several matches a
channel may come from the second one, because the first has it in use.

## Monitoring

Every `MONITOR_THREAD_SLEEP_TIME` milliseconds the thread asks each [msdr](msdr.md) whether it is healthy, which means reading the
time of a radio. One that fails or throws is invalidated, along with its channels and pins. **It stays in the list, and stays
invalid**: nobody reconnects it. `release` and `init` do.

## Releasing

`release` only removes SDRs without channels in use. It then waits until nobody refers to them any more: the monitoring thread may
be in the middle of a check, and someone may be just about to finish letting go of a channel. That way the device really is closed
when it returns, and can be opened again right away.

## Locks

| Lock              | Protects                                                                                       |
|-------------------|------------------------------------------------------------------------------------------------|
| `lock`            | `connected_sdrs`, and the static variables of the [device finders](i_device_finder.md)         |
| `monitoring_lock` | `running`, which tells the thread to end                                                       |

- Health checks are done **without** `lock`, on a copy of the list. They may take long, and would block everyone else
- Opening a radio does hold it, for seconds
- `lock` is taken before the stream lock of an msdr, never after. Freeing a channel only takes the latter

See [threads and locks](../architecture/README.md#threads-and-locks) for the picture.

## See also

[entry points](entry_points.md) · [msdr](msdr.md) · [channel_allocator](channel_allocator.md) ·
[uhd_device_finder](uhd_device_finder.md) · [virtual_device_finder](virtual_device_finder.md)
