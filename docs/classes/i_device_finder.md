# i_device_finder

`mantis::interfaces::i_device_finder<T>` ·
[i_device_finder.h](../../include/mantis/lib/driver_specific/interfaces/i_device_finder.h)

Where a driver starts: it finds devices and turns them into an [msdr](msdr.md). There are two, the
[uhd_device_finder](uhd_device_finder.md) and the [virtual_device_finder](virtual_device_finder.md).

| Function                                    | What it has to do                                                                       |
|---------------------------------------------|-----------------------------------------------------------------------------------------|
| `init(num, o_sdrs, params)`                 | open `num` devices and add them to `o_sdrs`, **all or none**. 0 means all there are, and then a few failures are fine |
| `find_unused(params)`                       | params of devices that aren't managed yet. Opens nothing                                |
| `get_num_connected_unused(params)`          | how many those are                                                                      |

## Good to know

- All functions are static and there is no object, as there is only one of each driver. It is a template instead of a class with
  virtual functions: `class my_finder : public i_device_finder<my_finder>`
- **Nothing registers itself.** The [device_manager](device_manager.md) calls each finder by name, in `init_internal` and `find`
- Only the device manager calls them, always with its lock held. So static variables of a finder need no lock of their own
- Don't throw. Catch what the driver throws, print it, and return `SDR_INIT_FAILURE` or something better
- A device that is open must not be found again, and has to be found again once its `msdr` is gone.
  `uhd_device_finder` keeps a `weak_ptr` to each one for this

## What the msdr needs

1. params that say what was really opened, so that [matching](msdr_params.md#matching) works
2. a [stream factory](i_stream.md), with `set_stream_factory`
3. its GPIO pins, with `set_gpio`, if it has any. See [i_gpio](i_gpio.md)
4. [channels](i_channel.md#for-drivers) in both vectors, numbered from 0, followed by `update_channel_counts()`

If the new kind of SDR can't do everything, say so in [`get_rules`](channel_allocator.md#rules).

## See also

[all steps for a new driver](../../README.md#steps-for-adding-support-for-another-driver) ·
[initialization](../architecture/README.md#initialization)
