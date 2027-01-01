# config

`mantis::config` · [config.h](../../include/mantis/config.h),
[config_io.h](../../include/mantis/detail/utilities/config_io.h)

Settings for the whole process: plain global variables, filled from a JSON file. What each one does is in the
[README](../../README.md#config-file). This page is about how they behave.

## When they are read

The file is read once, by the first call of any [entry point](entry_points.md). Until then all variables have their defaults.
This has two consequences:

- Changing a variable **before** the first call is undone by it, if the file has that variable
- The file that was read stays in effect. Editing it does nothing until the program is started again

```cpp
#include <mantis/mantis.h>

(void)mantis::get_connected();         // reads the file
mantis::config::DEFAULT_TIMEOUT = 0.5; // for what is opened from now on
```

Python can't change them, apart from choosing the file with the `MANTIS_CONFIG_FILE` environment variable before the first call.

| Variables                                                            | Used when                                                        |
|----------------------------------------------------------------------|------------------------------------------------------------------|
| `MONITOR_THREAD_SLEEP_TIME`, `USE_CONFIG_MSDRS`                      | at the first call, never again                                   |
| `FORCE_VIRTUAL`, `DEFAULT_VIRTUAL_*`, `BASE_FILENAME`, `FILE_EXTENSION`, `SOCKET_TYPE`, `USE_DPDK` | an SDR is opened                   |
| `ALLOW_VIRTUAL`                                                      | an SDR is opened, and also when [params are compared](msdr_params.md#matching) |
| `CPU_SAMPLE_FORMAT`, `OTW_SDR_FORMAT`, `DEFAULT_TIMEOUT`             | a channel or pipe is opened                                      |
| `RECONNECTION_THREAD_SLEEP_TIME`                                     | never, it isn't used yet                                         |

## Threads

**They aren't thread safe.** Only change them while no other thread uses Mantis. Streaming is safe: whatever it needs was copied
when the channel was opened. Programs that change them at runtime need a lock of their own, as the [engine](engine_stream.md) has.

## Errors

A missing file is a warning, and the defaults are used. Unless it was named by `MANTIS_CONFIG_FILE`: then it is a
[`runtime_error`](errors.md#runtime_error), and so is a file with a mistake in it. Variables that don't exist are ignored
silently, so check your spelling.

## config_io

Internal, used by the [device_manager](device_manager.md) and the [TUI](tui.md):

| Function     | What it does                                                                                          |
|--------------|-------------------------------------------------------------------------------------------------------|
| `get_path()` | `MANTIS_CONFIG_FILE` if set, otherwise `~/.config/mantis/mantis-config.json`                          |
| `check(data)`| throws if anything is wrong. Changes nothing                                                          |
| `apply(data)`| checks, and then sets all variables that `data` has. All or nothing, the others stay as they are      |

```cpp
#include <mantis/detail/utilities/config_io.h>
#include <mantis/detail/utilities/exceptions.h>

mantis::config::apply({{"SOCKET_TYPE", 1}});
assert(mantis::config::SOCKET_TYPE == 1);
try {
    mantis::config::apply({{"SOCKET_TYPE", 2}, {"DEFAULT_TIMEOUT", -1}});
    assert(false);
} catch (const mantis::runtime_error& e) {
    std::cout << e.what() << "\n"; // says that DEFAULT_TIMEOUT must be positive
}
assert(mantis::config::SOCKET_TYPE == 1); // nothing changed
```

## Adding a variable

1. Add a line to `MANTIS_CONFIG_VARS` in `config.h`. Loading, saving and the F4 page of the TUI follow on their own
2. If it can be invalid, check it in `parse()` in `config_io.cpp`
3. Describe it in the README, and add it to the table above

Don't read a variable in the default value of a member or parameter, as that may happen before the file was read. Use an "unset"
value and resolve it later, as [msocket_params](msdr_params.md#msocket_params) does.

## See also

[README](../../README.md#config-file) · [device_manager](device_manager.md) ·
[TUI settings](tui.md#settings)
