# Overnight changelog

Copy of `../mantis` (branch `no_user_device_manager`, including your uncommitted changes) on a local branch
`overnight-review`. Nothing was committed or pushed. To see only my changes, without your WIP mixed in:

```bash
git diff --no-index ../mantis/src src        # same for include, python, examples, ...
```

## Read this first

- **Your starting point didn't compile**: the `void` -> `size_t` send/receive refactor was half done.
- **No UHD hardware was used.** UHD code was compiled and linked against real libuhd 4.6, but nothing that talks to a device
  was exercised. UHD items are marked *(hw)*.
- The bugs below were found by reading the code. The fixes marked **[T]** are covered by a test; I did not run the tests
  against the old code (it didn't build).

## Behavior changes that may affect your code

1. **Virtual sockets never block past `metadata.timeout`** (0.1s by default). Init used to block until the peer showed up;
   now tx connects on send and rx accepts on receive. **Check the returned sample count** or data may be dropped. [T]
2. **`init` now gives virtual SDRs 1 tx + 1 rx channel** (it used to make SDRs with none, so they were unusable). [T]
3. **UHD failure is returned even if ALLOW_VIRTUAL is set**, instead of returning SUCCESS with no SDR. *(hw)*
4. **UHD send clears `start_of_burst` and `has_time_spec`** after sending, like the virtual channels did. *(hw)*
5. **UHD send/receive throws if sample size doesn't match CPU_SAMPLE_FORMAT** - it used to go out of bounds. *(hw)*
6. `socket_params.port`/`type` default to 0 ("use config") instead of copying config values that may not be loaded yet. [T]
7. A missing config file at the default path is now a warning. Invalid config values are now errors. [T]
8. `lib/bindings.h` no longer pulls in `device_manager.h`; include what you use.
9. The python SIGINT handler is gone (`std::exit` inside a signal handler). Blocking calls release the GIL instead, so
   Ctrl-C raises KeyboardInterrupt once the call returns. [T]
10. CLI without a mode prints help and fails, instead of initializing an SDR and exiting.

## Bugs fixed

### Memory / crashes
- msocket: `accept` zeroed 16 bytes over a 4 byte int, and wrote the address past its field.
- msocket: partial TCP send used the full size again, reading past the end of the buffer. [T]
- msocket: `bind` leaked the first fd; client fds leaked; copying would close an fd twice.
- msocket: a disconnected peer killed the process with SIGPIPE. [T]
- Uninitialized `time_tag`, `mrx_metadata.code`, `async_mtx_metadata`. [T]
- `mantis_errno` threw on unknown or masked codes. [T]
- Python: `eov_positions` storage was one static vector shared by all objects (dangling pointers). [T]
- Python: read-only and non-contiguous buffers were accepted. [T]
- C++ examples continued with a null channel after a failed acquisition.

### Hangs
- rx from an empty file looped forever. [T]
- UHD finder looped forever if a device failed validation (e.g. bad MCR). *(hw)*
- An exception during init left the spin lock locked forever. [T] Now a std::mutex; `spin_lock.h` was removed.
- tx_from_file -R on an empty file spun forever. [T]

### Wrong results
- tx file channels truncated their file on construction, even if never used. Now on first send. [T]
- rx file treated every unscheduled receive as late. [T]
- Virtual `get_time_now` was off by orders of magnitude. [T]
- Your TODO: DEFAULT_VIRTUAL_PORT was compared after being incremented. [T]
- rx_to_file example wrote 1/8 (or 1/16) of the data; tx_from_file sent stale data in its last buffer. [T for the CLI]
- `master_clock_rate = <double>` in the examples assigned a single char; the CLI ignored --mcr.
- fc64 samples were split between UDP datagrams; UDP datagrams larger than the read were truncated. [T]
- msocket total/partial recv errors were swapped, and its UDP check compared the wrong field (worked by luck).
- `recv_async_message` on virtual channels returned SUCCESS without a message. [T]
- time_tag with negative durations. [T]
- `from_str`: multi char and empty delimiters, empty tokens. [T]
- `operator<<` printed its header to stdout. [T]
- Default CPU_SAMPLE_FORMAT "32fc" was never valid. [T]
- Virtual set_freq dropped lo; numeric json fields and channels without MODE threw; json channels lost msdr params. [T]
- get_valid_sample_rates started with N zeros; single rx channel always numbered 0; garbage MCR threw. *(hw)*
- `find` returned devices already managed by mantis, contrary to its doc. *(hw)*
- `init(0)`, `init_all` (no lock, wrong code tolerated), negative num. [T]

### Races
- get_*_channel/find/get_connected/init_all weren't locked; valid flags weren't atomic. [T, TSan]
- The health check held the lock while talking to devices, and an exception in it would terminate the process.

## Added

- `go::mpipe` / `open_pipe` (was declared, with an empty .cpp). **My interpretation**: N free tx + M free rx channels of one
  SDR, treating `tx_chan_num` as a count. Please check this is what you meant. [T]
- Virtual async messages (BURST_ACK, LATE), end of burst at the end of CLI/example tx. [T]
- Virtual params in args strings, `--num_samples/-N`, clean Ctrl-C in CLI and examples. [T]
- Error codes `SDR_INIT_FAILURE`, `INSUFFICIENT_FREE_CHANNELS`; time_tag comparisons and `get_real_secs`.
- Python: send/receive return counts, recv_async_message returns its code, mpipe, virtual params, regenerated stubs.
- Tests: C++ (Catch2), CLI, python. Diagrams: [docs/architecture](docs/architecture/README.md).

## Build / CI / scripts

- `.forgejo` workflow was GitLab syntax; rewritten as Actions. Its steps were run in a local container; the runner itself
  wasn't, and it assumes a runner labeled `docker`.
- Added GitHub Actions (`.github/workflows/ci.yml`). Its steps were run in local containers, not on GitHub.
- GitLab CI now builds everything and runs tests. **Not run** (yaml syntax checked only).
- Options MANTIS_TESTS, MANTIS_WERROR, MANTIS_NATIVE (-march=native is off for pip); SOVERSION; C++20 exported.
- Install doesn't overwrite your config. install.sh builds in a temp dir and not as root. **Not run** (`bash -n` only).
- Dockerfile pinned to 24.04, `.dockerignore`. Files I touched were clang-formatted (v23), which adds noise to the diff.
- The copy's `out/`, `.cache/` and `compile_commands.json` (which pointed at the original) were dropped.

## For you to decide / do

- `compare` treats non-empty defaults (clock_source "internal", buffer sizes) as constraints, so `get_tx_channel({})`
  won't find an SDR with an external clock. Left as is.
- UHD rx: a time spec further away than `timeout` times out with the stream command still pending, and `one_packet` leaves
  samples behind. Needs hardware to fix safely.
- Virtual channels aren't paced by sample rate: CW to a file writes GB/s.
- Not done: msdr_control/GPIO (your design TODO is open), reconnecting SDRs (removed the undefined `reconnect_msdr`).
- `SOCKET_CONECTION_FAILURE` typo is public API, so left alone.

# After the overnight work (2026-12-24)

- **`mantis-tui`**: a terminal UI, see README. Not used with a real device yet.
- `mantis::release(params)` (C++ and python): closes matching SDRs so that they can be found again. [T] UHD part *(hw)*
- `msdr_params.is_virtual`: set on virtual SDRs and their channels. [T]
- `utils::set_print_handler`: redirects mantis' prints.
- `config::check/apply/get_path` in `config_io.h`, used by the device manager and the TUI. An invalid config is now applied
  not at all, instead of partially. [T]
- `MONITOR_THREAD_SLEEP_TIME` is read once at startup.
- CLAUDE.md and GitHub Actions.
- **macOS on Apple Silicon** support: sockets, UDP size limit, library paths, UHD from Homebrew, scripts, and a CI job.
  Builds on an M1 Mac (macOS 27.2) without UHD. **Not built with UHD on a Mac yet.**
- **Renamed for macOS**, where math.h defines the old names as macros: `mrx_metadata_error_codes::OVERFLOW` is now
  `BUFFER_OVERFLOW`, and `async_mtx_metadata_error_codes::UNDERFLOW` is now `BUFFER_UNDERFLOW`. C++ code using them has
  to be updated. The values and the python names are the same.
- The test "client survives server restart" waits until the client notices that the server is gone, instead of assuming that
  5 sends are enough. On macOS they often weren't.
- `scripts/install_local.sh`: installs from the local source, optionally after running the tests. [macOS part only simulated]

## Multi channel

UHD parts were checked against real libuhd 4.6 using a fake USRP with the b210's restrictions. **Not on hardware yet**: run
`multi_channel_check` (built with the examples).

- **Pipes stream**: `mpipe::send/receive/start/stop` use all channels at once and keep them aligned. [T]
- **Continuous receive**: `start()`/`stop()` for channels and pipes, so that nothing is lost between calls to `receive`. The
  CLI, TUI and rx_to_file examples use it. A plain `receive` works as before. [T]
- **Streams are created when channels are taken**, not when the SDR is initialized. Taking or releasing channels never affects
  those in use. [T]
- **B210: all 4 channels are available**, instead of 1 tx + 1 rx. Two of the same direction only in a pipe. [T]
- **Dead channels**: UHD can't run a b210 with 3 channels, so the 4th is turned on and marked dead.
  `mpipe::get_dead_*_channels`, `get_channel_usage`. The TUI shows the state of all ports. [T]
- `pipe_init_params.tx_channels/rx_channels`: choose specific channels. [T]
- A virtual SDR with `type=b200` has the restrictions of a real one. [T]

Changes that may affect your code:

1. Channels taken from a pipe can't send or receive on their own any more, use the pipe. They throw.
2. `async_mtx_metadata.channel` is now the actual channel number on UHD, it was always 0. [T]
3. New error codes: `SHARED_LO_IN_USE`, `UNSUPPORTED_CHANNEL_LAYOUT`, `STREAM_FAILURE`, `ALREADY_STREAMING`.
4. Drivers have to implement `i_stream_factory`. `msdr::get_tx_channel/get_rx_channel` were replaced by `channel_allocator`.

Found in a second review, and fixed:

- A b210 pipe couldn't be opened after a channel had been used with a rate above 30.72e6, even if it was released. [T]
- `stop()` could take seconds if another thread was receiving in a loop. [T]
- A tx channel that was dead kept its minimum gain afterwards. [T]
- Python: taking channels and opening pipes held the GIL.
- TUI: tx on several channels only waited for one of them to finish. *(hw)*
- TUI: could crash when quitting, as another thread was asking for redraws while the screen closed. [T, TSan]

Removed `python/stubs/mantis/utils.pyi`, which was replaced by `detail/utils.pyi`.

Added: a fake USRP (`tests/fake_uhd`), which CI runs the UHD driver, CLI and `multi_channel_check` on. Above, [T] on UHD code
means that it was tested on this fake, and not on a radio.

## DPDK

On branch `dpdk-support`. [T] is on the fake USRP, [VM] on Ubuntu 24.04 in a virtual machine with an emulated Intel card,
using Ubuntu's UHD 4.6 with DPDK 23.11. **Never used with a radio**, so receiving and sending samples over DPDK is untested.

- `USE_DPDK` in the config (off by default), `use_dpdk` / `mgmt_addr` / `second_addr` for a single SDR. [T] [VM]
- `-DMANTIS_DPDK=ON`. Such a build works as usual while DPDK is off, also with a UHD that doesn't support it. [T] [VM]
- `uses_dpdk` in the params of SDRs, `get_dpdk_status()` and `mantis --dpdk_status`. [T] [VM]
- `DPDK_UNAVAILABLE` if it was requested but can't be used, instead of silently using something else. [T]
- `scripts/install_dpdk.sh`: swaps UHD, and back. [VM, container]
- `scripts/configure_dpdk.sh`: sets up memory, network card and uhd.conf, and undoes it. [T, on a fake /sys] [VM]
- `install_local.sh dpdk`. Also works while UHD is swapped, when `libuhd-dev` can't be installed. [container]
- `mantis-tui`: DPDK page (F6). [T] [VM]

Problems with UHD that were found on the way, and worked around:

- `use_dpdk=0` turns DPDK on. It is left out when off.
- UHD 4.6 fails if the computer doesn't tell the NUMA node of the card, like most desktops ("vector::_M_range_check").
  `configure_dpdk.sh` sets it. Fixed in newer versions of UHD.
- If other programs use all hugepages, searching never returns. Mantis checks before starting DPDK. [T] [VM]

## Docker and TUI

- `scripts/build_docker.sh`: builds an image with or without the TUI and UHD, and checks that it has what was asked for. The
  Dockerfile now includes the TUI by default. CI uses the script instead of its own check.
- CMake refuses `-DMANTIS_DPDK=ON` on macOS before anything else, instead of after looking for UHD. The hints of mantis and
  the TUI no longer suggest that build option there. [T, by pretending to be macOS. Not on a Mac]
- `mantis-tui`: the version is shown in bold white.
