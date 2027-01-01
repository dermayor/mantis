# mission_manager

`mantis::engine::mission_manager` · [missions.h](../../engine/missions.h) · part of `engine`, not installed

The missions of [mantis-app](app.md): loads and saves them, and runs them. It has no Qt in it, so that others can use the same missions.
What users see is described in the [README](../../README.md#desktop-app), including the format of the file.

| Type              | Is                                                                                                           |
|-------------------|--------------------------------------------------------------------------------------------------------------|
| `virtual_sdr`     | an SDR that missions refer to by name. Real ones aren't supported yet                                        |
| `mission`         | a name, an SDR, and what to receive and/or transmit, as [rx_options and tx_options](engine_stream.md)        |
| `mission_data`    | everything in the file: all SDRs and missions                                                                |
| `mission_manager` | all of it, along with a [stream](engine_stream.md) for each mission that ever ran                            |

```cpp
#include "engine/missions.h"
namespace engine = mantis::engine;

engine::mission_manager manager("missions.json"); // doesn't have to exist
manager.set_sdr("", {.name = "loop", .filename = "loop.fc32"});
manager.set_mission("", {.name = "Send", .sdr = "loop", .rx = {}, .tx = engine::tx_options{.cw = true}});

manager.start("Send");
assert(manager.is_active("Send"));
manager.stop("Send"); // doesn't wait
```
<!-- test cpp
while (manager.is_active("Send")) {
    std::this_thread::sleep_for(std::chrono::milliseconds(10));
}
assert(engine::mission_manager("missions.json").get_missions().size() == 1);
bool refused = false;
try {
    manager.remove_sdr("loop");
} catch (const std::exception&) {
    refused = true;
}
assert(refused);
-->

## Changing things

- An empty `old_name` adds something, and any other changes the one with that name. Missions follow when their SDR is renamed
- **Every change is saved at once.** It is checked and written first, and only then used. So if `set_mission` throws, nothing has changed,
  neither in the file nor in memory
- What is running can't be changed or removed, and neither can an SDR that a running mission uses. An SDR that any mission uses can't be
  removed
- Changing a mission forgets how its last run ended

## Running

`start` refuses what can't work next to the missions that run: a channel that is in use, or a file that is already written to. That
check is for a good message. Whether the SDR can really do it is up to the [channel_allocator](channel_allocator.md), and ends up in
`get_stats`. Running missions are never affected.

`get_overwritten_files` lists files that exist and would be lost. `start` doesn't ask, so ask the user before you call it.

Each mission opens its SDR under the same name, and [open_sdr](engine_stream.md#who-owns-the-sdr) lets them share it.

## The file

`parse_missions` and `dump_missions` convert between text and `mission_data`. They are strict: an unknown field is an error, as it would be
lost when the file is saved the next time. The small `reader` class in the .cpp keeps track of which fields were read.

The constructor throws if the file has a mistake, and leaves it alone. Only one program may have it open, since the last one to save wins.
`mantis-app` uses a lock file for that, **the manager itself doesn't check**.

## Errors and threads

All failures are a [`runtime_error`](errors.md#runtime_error), with a text that can be shown to the user. Not thread safe: use it from the
thread of the UI. Nothing waits for an SDR except for the destructor, which stops all missions.

## See also

[stream](engine_stream.md) · [app](app.md) · [what happens on start](../architecture/README.md#desktop-app)
