# stream

`mantis::engine::stream` · [stream.h](../../engine/stream.h), [stream.cpp](../../engine/stream.cpp) · part of `engine`, not installed

Streams between files and an SDR in the background. The [TUI](tui.md) has one, and the [mission_manager](missions.md) one for each mission.
It has no UI, prints through the [log](utilities.md#prints), and knows nothing about who uses it.

```cpp
#include "engine/stream.h"
#include <filesystem>
#include <fstream>
#include <thread>
namespace engine = mantis::engine;
```
<!-- test cpp
{
    std::ofstream input("radio.fc32", std::ios::binary);
    input << std::string(80'000, '\0');
}
-->
```cpp
engine::device device{.params = {}, .is_virtual = true};
device.params.name = "demo";
device.params.filename = "radio.fc32"; // what the virtual SDR receives

engine::stream stream;
stream.start({.device = device,
              .rx = engine::rx_options{.rate = 1e6, .filename = "recorded.fc32", .max_bytes = 80'000},
              .tx = std::nullopt});

while (stream.get_stats().current != engine::stream_stats::state::IDLE) {
    std::this_thread::sleep_for(std::chrono::milliseconds(10));
}
const auto stats = stream.get_stats();
assert(stats.error.empty());
assert(stats.rx->samples == 10'000 && stats.rx->finished);
assert(std::filesystem::file_size("recorded.fc32") == 80'000);
```

`start` returns right away. **Whether it worked is up to `get_stats()`**: back to `IDLE` with an `error` means that it didn't. Ask again
and again, as there are no callbacks.

## The structs

| Struct           | Is                                                                                                             |
|------------------|----------------------------------------------------------------------------------------------------------------|
| `device`         | what to stream with, as returned by `scan`. `managed` ones are from the config, and aren't opened or closed    |
| `stream_options` | a device, and what to do with `rx` and/or `tx`                                                                 |
| `rx_options`     | channels, rate, frequency, gain, file, and a limit for the size of all files together                          |
| `tx_options`     | same, with a file or a CW (`cw`), which may `repeat`                                                           |
| `stream_stats`   | a copy of the state, the error, and what each port of the device is used for                                   |
| `part_stats`     | progress of one direction: samples, level, problems, and whether it reached its end by itself                  |
| `virtual_mode`   | an enum, which kinds of SDRs `scan` may return                                                                 |

Both directions and all channels are a single [pipe](mpipe.md). If one direction fails, the other one ends too.

## Who owns the SDR

The stream opens the SDR, and closes it afterwards. Several streams may use the same one with different channels. This is done by
`open_sdr`, an object that counts its users: the first opens the SDR, and the last one releases it. Devices are the same if everything
that tells one from another is equal, including the number of virtual channels. So give `tx_channel_count` or `rx_channel_count` if you
want to share a virtual SDR. Without them it only gets the channels of the first stream.

`virtual_override` makes sure that a radio is **never silently replaced by a virtual SDR**, nor the other way around. It sets
`ALLOW_VIRTUAL` and `FORCE_VIRTUAL` while a device is opened or released, and puts them back afterwards. `run` checks the result once
more.

## Threads

- `start` makes a thread that opens the SDR, sets it up and receives. Transmitting gets one of its own
- `start`, `request_stop` and `get_stats` are for the thread of the UI. `get_stats` never waits for the SDR
- `request_stop` only asks. The destructor asks too, and waits
- `config_lock` protects the [config](config.md) variables, which aren't thread safe, and the users of `open_sdr`. It is held while an SDR is
  opened or closed, and during a `scan`. **Anything in here that touches the config needs it**, and that is why there are
  `get_dpdk_status_safely` and `apply_config`

## Streaming

- Receiving is continuous, so files have no gaps unless there is an overflow. Those are counted in `problems`
- A file is only opened, and so overwritten, once the SDR is ready
- `pacer` slows virtual SDRs down to the sample rate. They would fill the disk otherwise
- After the last sample it waits for the radio to finish, up to 2 seconds
- Files that would be read and written at once are refused

## Helpers

`scan` finds devices. `parse_number` and `format_number` handle `2.4G`, `parse_channels` handles `0,1`, and `get_rx_files` names the
files of several channels. `write_file_safely` in [files.h](../../engine/files.h) replaces a file in one step, so that it is never left half
written.

## See also

[missions](missions.md) · [mpipe](mpipe.md) · [states of a stream](../architecture/README.md#terminal-ui)
