# Utilities

[include/mantis/detail/utilities](../../include/mantis/detail/utilities) · internal. Mostly functions, for everything that didn't deserve
a page of its own.

## prints

[prints.h](../../include/mantis/detail/utilities/prints.h): `pinfo`, `pwarn` and `perror`. Use these instead of `std::cout`, as a UI can
redirect them with `set_print_handler`. Otherwise they print in color, `pinfo` to stdout and the others to stderr.

```cpp
#include <mantis/detail/utilities/prints.h>
namespace utils = mantis::utils;

std::vector<std::string> log;
utils::set_print_handler([&log](utils::print_level level, const std::string& text) {
    log.push_back((level == utils::print_level::ERROR ? "error: " : "") + text);
});
utils::perror("the radio is on fire");
utils::set_print_handler(nullptr); // print normally again. Before log is gone

assert(log == std::vector<std::string>{"error: the radio is on fire"});
```

- The handler is called by any thread, one at a time. It must not print with these functions itself, as it would wait for itself forever
- There is one for the whole process
- UHD prints on its own, and so do the `L`s of virtual channels. See [stderr_capture](tui.md#the-log) for those

Python has `mantis.detail.utils.pinfo` and so on, but no handler.

## general

[general.h](../../include/mantis/detail/utilities/general.h): `get_sample_size()`, in bytes, according to `CPU_SAMPLE_FORMAT`. 8 for
`fc32`, 16 for `fc64`.

## fd_utils

[fd_utils.h](../../include/mantis/detail/utilities/fd_utils.h): macOS has no `SOCK_CLOEXEC`, `accept4`, `pipe2` and the like, so these do the
same in a way that works everywhere. `configure_socket` also makes a socket non-blocking, and prevents `SIGPIPE` where the socket
can. On Linux pass `MSG_NOSIGNAL` to `send` for that. Used by [msocket](msocket.md).

## time_utils

[time_utils.h](../../include/mantis/detail/utilities/time_utils.h): macros such as `UNIX_TIME_NOW` and `UNIX_TIME_NOW_MS`, as `std::chrono`
durations since 1970. They convert to a [time_tag](time_tag.md). The time of the system, so **not** that of a radio.

## config_io and exceptions

See [config](config.md#config_io) and [errors](errors.md#runtime_error).
