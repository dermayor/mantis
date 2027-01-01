# Overnight changelog

Copy of `../mantis` (branch `no_user_device_manager`, including your uncommitted changes) on a local branch
`overnight-review`. Committed locally since then, nothing was pushed. To see only my changes, without your WIP mixed in:

```bash
git diff --no-index ../mantis/src src        # same for include, python, examples, ...
```

Later work, each in a section of its own further down. All of it is local:

| Section | Commits | To see it |
|---|---|---|
| overnight work, `mantis-tui`, macOS, multi channel | 804b602 | `git show 804b602` |
| macOS: build fix and renamed error codes | 146caf9 | `git show 146caf9` |
| DPDK, Docker and TUI | 67cabda | `git show 67cabda` |
| Speed, Build time | branch `performance` | `git diff dpdk-support performance` |
| GPIO | branch `gpio` | `git diff performance gpio` |
| Desktop app | branch `app` | `git diff gpio app` |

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
- Not done: reconnecting SDRs (removed the undefined `reconnect_msdr`).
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
  to be updated. The values and the python names are the same. Files: `mrx_metadata_errors.*`,
  `async_mtx_metadata_errors.*`, `metadata_errors.hpp` of the python bindings, and the CLI.
- How the macOS port works: calls that only Linux has are replaced in `detail/utilities/fd_utils.*`, SIGPIPE is prevented by a
  socket option, UDP datagrams are at most 9216 bytes, installed binaries know where the library is (there is no
  `ldconfig`), and scripts work with bash 3.2.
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

What to know when going over it:

- The decisions are in `driver_impl/uhd/utilities/dpdk_utils.*`, and used by `uhd_device_finder.cpp` and `uhd_utils.cpp`. The
  rest shows or sets it: `lib/classes/msdr/dpdk_status.h`, `src/mantis.cpp`, `tui/dpdk.*`, python bindings and stubs.
- The radio has to be given by its address, as DPDK can't search for it. The TUI has a field for it, and doesn't list a radio
  twice if a normal search finds it as well.
- `addr` that isn't found using DPDK is an error, and never replaced by a virtual SDR.
- Not only for DPDK: `mgmt_addr` is now also used when searching, and settings of the params replace those that UHD already
  gave in the address, instead of being there twice.
- Tests: `test_dpdk.cpp`, `test_configure_dpdk.py` (fake `/sys`), `test_cmake_dpdk.sh`, `test_tui.cpp`. CI builds it too.
- Left as is: X410/X440 are opened as an unknown device with 1 tx + 1 rx channel, see `HANDOFF.md`.

Problems with UHD that were found on the way, and worked around:

- `use_dpdk=0` turns DPDK on. It is left out when off.
- UHD 4.6 fails if the computer doesn't tell the NUMA node of the card, like most desktops ("vector::_M_range_check").
  `configure_dpdk.sh` sets it. Fixed in newer versions of UHD.
- If other programs use all hugepages, searching never returns. Mantis checks before starting DPDK. [T] [VM]

## Docker and TUI

- `scripts/build_docker.sh`: builds an image with or without the TUI and UHD, and checks that it has what was asked for. The
  Dockerfile now includes the TUI by default. CI uses the script instead of its own check. Files: `Dockerfile` (arguments
  `TUI` and `UHD`, both ON by default), `scripts/build_docker.sh`, `ci.yml`. [run locally, not on GitHub]
- CMake refuses `-DMANTIS_DPDK=ON` on macOS before anything else, instead of after looking for UHD. The hints of mantis and
  the TUI no longer suggest that build option there. [T, by pretending to be macOS. Not on a Mac]
- `mantis-tui`: the version is shown in bold white.

## Speed

On branch `performance`. Measured on an i5-12600K, before and after. The API, the supported drivers, SDRs, sample types and
build options are the same.

**USRPs were already fast enough**: mantis added about 65 ns to a receive and 35 ns to a send, while 1000 samples at
61.44 MS/s last 16000 ns. This is without UHD's own work, which was replaced by functions that do nothing. No radio was used.

### Virtual TCP: small blocks aren't held back

- **Why**: the system waits for the other side to confirm a small block before it sends the next one (Nagle's algorithm).
- **What**: sockets set `TCP_NODELAY`. In `msocket.cpp`, `open_socket`.
- **Effect**: with a simulated network delay of 1 ms and 16 samples every 50 us, blocks arrived after 1.0 ms instead of 9.3
  (median), and 3.9 instead of 44 at worst. Without a network delay there is little difference.
- **Catch**: more small packets, if you send small blocks.
- **Tested**: a new test checks the option on the socket. It fails without the change. The delay itself has no test.

### Virtual UDP: tried, and reversed

- **What was tried**: 791ba33 kept the last datagram in a buffer of its own, along with how far it was read, instead of
  moving the rest of it to the front on every read.
- **Effect**: small reads got faster (100 samples at a time from datagrams of 8000: 780 MS/s instead of 240), but reads of
  8000 samples and more measured 2 to 5% slower.
- **Why it was reversed**: large buffers are what is used most. UDP works exactly as it did on `dpdk-support` again.
- **What is left of it**: the two tests that it added to `test_msocket.cpp`, for the order of samples when reads split
  datagrams and samples. They also pass with the code from before.
- **If you read small blocks using UDP**: ask for larger ones, or use TCP.

### USRP: nothing is allocated while streaming

- **Why**: every send and receive allocated memory, which is quick most of the time but may take long at the worst moment.
- **What**: lists of buffers are reused, and the sample size is looked up once per stream. In `uhd_streams.*`,
  `uhd_rx_channel.cpp`, `uhd_tx_channel.cpp`, `uhd_utils.*`. The templates in `mpipe.h` allocate once instead of growing.
- **Effect**: from 2 allocations to 0 for channels, and from 3 to 1 for a pipe with 2 channels, or 0 when giving it `char*`.
  About 25 ns less per call.
- **Catch**: an open stream keeps the sample format it was opened with. Before, changing `CPU_SAMPLE_FORMAT` meanwhile made
  the check of the sample size accept the wrong size. The text of that error changed.
- **Still allocates**: dead channels of a b210, when a call has more samples than any before it. A receive that isn't
  continuous looks up rates on them each time, so use `start()`.
- **Tested**: `test_uhd_allocations.cpp` counts the allocations, on the fake USRP. It fails without the change.

## Build time

On branch `performance`. For a build with UHD, python, tests, examples and the TUI, on 16 threads:

| | Before | After |
|---|---|---|
| Everything | 39 s | 25 s |
| After changing `uhd_streams.cpp` | 7.2 s | 1.2 s |
| After changing `time_tag.h`, which almost everything uses | 31 s | 16 s |
| Everything again after deleting the build folder, with ccache | - | 7 s (gcc), 3 s (clang) |

None of it changes the finished library, or how fast it runs.

### Programs aren't linked again when only the library changed

- **Why**: linking the python module takes 4.6 s, as it is optimized at that point. This happened after every change.
- **What**: `CMAKE_LINK_DEPENDS_NO_SHARED` in `CMakeLists.txt`. Programs load the new library when they start anyway.
- **Catch**: none known. Changing a header still builds whatever uses it.

### The library is compiled once

- **Why**: the tests compiled all of the library, and parts of the TUI, a second time.
- **What**: `mantis_objects` and `mantis_tui_core` in `CMakeLists.txt` are used by both. Also `tests/` and `tui/CMakeLists.txt`.
- **Catch**: none known. pip builds are as before.

### Big headers are precompiled

- **Why**: UHD, json and the standard library were read again for each file.
- **What**: `MANTIS_PRECOMPILED_HEADERS` in `CMakeLists.txt`, for the library, the TUI's core and the tests. Not for the
  examples, the CLI and the python bindings. They are stored in the build folder.
- **Catch**: a missing `#include` isn't noticed. `-DCMAKE_DISABLE_PRECOMPILE_HEADERS=ON` turns it off, and the CI job "uhd with
  dpdk" does so to find those.

### ccache is used if it's installed

- **What**: `CMakeLists.txt` looks for it. Nothing installs it. `-DCMAKE_CXX_COMPILER_LAUNCHER=` turns it off.
- **Why the extra flags**: ccache can't store files that use precompiled headers without them.
- **Catch**: the first build is a bit slower, and the cache takes up to 5 GB, outside of the project (see `ccache -s`).

### What was tested

All tests pass on Linux: 82 without UHD, 108 with UHD 4.6, 110 with DPDK as well. Also with clang, without precompiled
headers, and with ASan/UBSan and TSan. It compiles with libc++. A pip-like build, installing, and using the installed library
from another project work. **Not tried**: a Mac, a radio, CI on GitHub, and `pip install` itself.

With the sanitizers the python tests need the sanitizer's library preloaded, and `detect_leaks=0`, because of what python
modules allocate when they are loaded. GCC 13 also needs `-DMANTIS_WERROR=OFF` with ASan, for a false warning in
`async_mtx_metadata_errors.cpp` that was there before.

Tried, but left out for now: caching inside of `docker build`, which needs BuildKit. It took 6 s instead of 26 after changing
one file.

## GPIO

On branch `gpio`, on top of `performance` (2026-12-31).

- **What**: GPIO pins, taken through `get_control()` of a channel or pipe. `get_gpio(num)` gives a `gpio_pin` and
  `get_gpio_group(nums)` a `gpio_group`. `has_gpio()` and `get_gpio_pins()` tell what there is. Same in python. See the README.
- **Ownership**: a pin has one owner, tracked like channels are. It goes back to being an input and is free again once its
  pointer is gone, or once its channel or pipe is closed. `get_channel_usage` has a new list `gpio`.
- **Why a control per channel**, and not one per SDR: pins have to stop along with the channel they were taken through. All of
  them share one `gpio_bank`, which has the lock and knows who has which pin.
- **New error codes**: `GPIO_UNAVAILABLE`, `INVALID_GPIO`, `GPIO_IN_USE`, `GPIO_NOT_OUTPUT`, `GPIO_FAILURE`, `CHANNEL_CLOSED`.
- **Pins of each SDR**: UHD is asked on the x300 series. On the b200 series it can't tell, so there is a table by product in
  `uhd_gpio.cpp`. The plain B200 only has 8 and 9.
- **Virtual**: `gpio_pin_num` in the params, args string or json (`GPIO_PIN_NUM`), and a new constructor of `msdr`.
- `is_gpio_capable` and `gpio_pin_num` of the params are now filled in when an SDR is opened. Nothing did so before.
- **Behavior change**: opening an X300 connects all pins of its front panel to radio A, in case something else had changed it.
- **Left out**: pins that follow tx/rx, changing them at a set time (UHD would also delay the tuning of other channels), and
  the X410/X440, which are still opened as an unknown device.
- **Tested**: `test_gpio.cpp` on virtual SDRs, `test_uhd.cpp` on the fake USRP, and python. All tests pass on Linux: 91 without
  UHD, 121 with UHD 4.6, and with DPDK, ASan/UBSan and TSan. The GPIO tests also pass with clang, and the new code compiles
  with libc++. Tests fail when removing the lock and the closing of pins. **Not tried**: real pins, and a Mac.

## Desktop app

On branch `app`, on top of `performance` (2026-12-31), in the worktree `.worktrees/app`. `gpio` is merged into it, but the app
doesn't use pins yet.

- **What**: `mantis-app` (`-DMANTIS_APP=ON`, Qt 6.4) saves missions in `missions.json` and runs several at once. Linux only, and
  virtual SDRs only until mantis was tested on radios. See the README.
- **`tui/stream.*` moved to `engine/`**, namespace `mantis::engine`, so that the app and the TUI use the same code. The TUI does
  the same as before. Its tests were only changed to the new names of the options.
- **Streams can do more**: rx and tx at once in a single pipe (a thread for each), a CW, and a size limit when receiving.
- **Streams of the same SDR share it**. Before, every stream opened and closed the whole SDR, so a second one failed. The first
  user opens it and the last one closes it (`open_sdr` in `engine/stream.cpp`).
- **Behavior change**, also in the TUI: a file to transmit which can't be opened is noticed before the SDR is opened, so a
  mission with a missing file doesn't overwrite the one it receives to.
- **Missions** (`engine/missions.*`) don't depend on Qt, so that the TUI could use them on a Mac.
- **Dark mode**: a button, remembered between starts. `app/theme.*` has all of the colors.
- **Colors of the state**: green runs, yellow is idle, red ended with an error or at its max size. A dot shows them, as the
  text of a selected row is white. Virtual is still magenta in the SDR column, and written in the state.
- **A button in each row** starts or stops the mission, and there are two for all missions on top. Starting one that already
  runs (F5, start all) only says so. The button does what it shows, so it can't restart a mission that ended just before the
  click.
- **CI** builds and tests the app on Linux, in the GitHub and GitLab files. The build jobs of both were run as written in
  clean Ubuntu 24.04 containers, not on a real CI. The GitLab one also no longer waits for a time zone when installing.
- **All missions are in one process**. A process per SDR would protect them from a crash of UHD, which virtual SDRs don't use.
- **Catch**: a virtual SDR with 1 channel in each direction uses one file for both, so tx overwrites what rx reads. The app
  asks before it overwrites any file.
- **Tested**, with `gpio` merged in: all tests pass on Linux, in Ubuntu 24.04 with Qt 6.4: 146 with UHD 4.6 (fake USRP) and
  python, 115 with ASan/UBSan and with TSan, and 111 with clang (without the CLI and TUI programs). `engine/` compiles with
  libc++. New ones are in `test_engine.cpp`, `test_missions.cpp` and `test_app.cpp`. The app was also clicked through on a
  virtual screen. **Not tried**: a radio (the app can't use one), a real desktop, a Mac, and CI on GitHub.

## Fixes after the first CI run on GitHub

- **macOS with UHD**: `mantis --drivers_list` printed the path of the UHD library instead of `uhd`. The names of the drivers are
  now in `MANTIS_ACTIVE_DRIVERS`, apart from the libraries to link. The CI job for macOS with UHD checks this.
- **Tests with UHD 4.11**, which is what Homebrew installs: two failed, as the gain range of the fake USRP was written in a way
  that newer versions of UHD understand differently. Only the fake was wrong, the driver is the same.
- **Wrong version after building an older one**: before 0.1.0, cmake wrote `version.h` and `build_info.h` into `include/mantis`.
  Git ignored them, so they stayed after switching branches, and were used instead of the new ones. Mantis then said that it is
  0.0.3, and listed the drivers of the old build. Those of the build folder now come first. Git ignores the old ones again.
- **Architecture docs** compared with the code, and corrected. The component diagram was from before the channel allocator,
  streams, GPIO, `engine`, the TUI and the app.

## Fixes from the review of the pull request

On branch `review-fixes`.

- **`init_all` succeeded without any SDR** when `FORCE_VIRTUAL` is on. It now returns `NO_SDRS_FOUND`, as it does for real ones,
  unless some are already connected. [T]
- **The timeout of a scheduled receive counts from its start time**, for channels and pipes, on virtual SDRs and USRPs. Before,
  a virtual SDR waited for its time even after `stop`, and a USRP timed out if the start was further away than the timeout.
  Same for the first receive after `start(time)`, and `stop` now ends that wait. [T] (USRP: only the fake one)
  - **Behavior change**: on a USRP, a receive scheduled for later than its timeout now blocks until it is time, instead of
    returning early with `TIMEOUT`.
  - Scheduled sends didn't change. Virtual SDRs already wait first, and a USRP accepts samples ahead of their time.
- **`DEFAULT_TIMEOUT`** in the config, 0.1 seconds unless changed. Used when the metadata has no timeout, and by
  `recv_async_message` in python. [T]
  - **API change**: `metadata.timeout` is now a `std::optional<double>` (`None` in python) which is empty until set. Setting it
    works as before, but code which reads it has to handle it being empty.
- **Examples for pipes**, `pipe_simple` and `pipe_scheduled`, in C++ and python. They run on a virtual SDR unless given the args of
  a real one. [T] (virtual SDRs only)
- **A page for every class** in `docs/classes`, linked with each other. Their C++ and python code is run by the tests, which also
  check all links, and that no class is missing. [T] (virtual SDRs only. The pages about USRPs were compared with the code)
- Wrong comments in headers corrected: `get_tx_channel` / `get_rx_channel` go on to the next matching SDR if the first one
  can't provide the channel, `mtx_metadata::set_time_spec` takes the time of the SDR, and what happens without a master clock
  rate on the X300.
