# mantis-tui

`mantis::tui` and [tui/main.cpp](../../tui/main.cpp) · the terminal UI. How to use it is in the [README](../../README.md#terminal-ui)

| Class            | File                                 | Does                                                                |
|------------------|--------------------------------------|---------------------------------------------------------------------|
| `app`            | main.cpp                             | everything on the screen, and its state                             |
| `message_log`    | main.cpp                             | the last messages, written by any thread                            |
| `stderr_capture` | main.cpp                             | moves what drivers print to the log                                 |
| `with_hotkeys`   | main.cpp, inside of `app`            | F keys, and Tab to move between fields                              |
| `setting`        | [settings.h](../../tui/settings.h)   | a variable of the config file                                       |
| `dpdk_info`      | [dpdk.h](../../tui/dpdk.h)           | what the DPDK page shows                                            |
| `network_card`   | dpdk.h                               | a line of `configure_dpdk.sh --list`                                |

The classes in `main.cpp` can't be used from elsewhere. Whatever can work without a screen is in the other files or in the
[engine](engine_stream.md), where it is tested.

## app

Everything runs on the thread that called `run()`, so it has no locks. **It must never wait for a device.** What takes long runs in the
background, and is looked at whenever the screen is drawn:

| Work                | Started by              | Result fetched by                         |
|---------------------|-------------------------|-------------------------------------------|
| looking for SDRs    | `start_scan`            | `finish_scan`                             |
| checking DPDK       | `check_dpdk`            | `finish_dpdk_check`                       |
| streaming           | `stream.start`          | `stream.get_stats()`, as a copy           |

It only redraws when something moves, so that it needs no CPU while idle. It streams one direction at a time, although the engine can do
both.

Anything virtual is magenta and says so. `--no-virtual` is stronger than the config.

## The log

The main function sets a [print handler](utilities.md#prints) that writes to `message_log`, which keeps the latest lines. UHD prints to
stderr by itself, which would ruin the screen. `stderr_capture` replaces stderr with a pipe and has a thread that reads it. Its destructor
puts stderr back, and waits for the rest. The log has to outlive both.

## settings

`load_settings` turns the config file into a list of `setting`, each with a name, a `kind` (`BOOL`, `INT`, `DOUBLE` or `STRING`) and a value as
text that can be edited. `save_settings` checks all of them, writes the file and applies it. If one is invalid it throws, and the file
stays as it was.

- The list comes from `MANTIS_CONFIG_VARS`, so a new [config variable](config.md#adding-a-variable) shows up on its own
- Fields that Mantis doesn't know, and `VIRTUAL_MSDRS`, are kept
- `settings` is a `deque`, as the UI has pointers to the values. Those of a `vector` would move

## DPDK

`check_dpdk` asks the [dpdk_status](dpdk_status.md), and runs `configure_dpdk.sh --list` to find network cards. **The TUI never changes the
computer itself**: the script does, in the terminal, where it explains everything and asks for a `yes`. `make_command` builds that command
and quotes all arguments.

## Testing

`test_tui.cpp` covers the files without a UI, and `test_tui_smoke.py` runs the real program in a pseudo terminal.

## See also

[stream](engine_stream.md) · [config](config.md) · [diagram](../architecture/README.md#terminal-ui)
