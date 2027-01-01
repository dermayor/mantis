# time_tag

`mantis::time_tag` · [time_tag.h](../../include/mantis/lib/classes/time_tag.h) · in Python `mantis.time_tag`

A point in time, or the time between two of them. Used for the clock of an SDR, for
[scheduled sends](mtx_metadata.md) and [receives](mrx_metadata.md#time-spec), and for when something happened.

It has whole seconds (an `int64_t`) and a fraction (a `double`, always from 0 up to but not including 1). A single `double`
would be too coarse: for today's unix time its steps are about 0.2 microseconds, which is several samples at high rates.

```cpp
#include <chrono>
#include <mantis/mantis.h>
using namespace std::chrono_literals;

const mantis::time_tag start(10, 0.25);
const auto later = start + 1500ms;              // any std::chrono duration
assert(later == mantis::time_tag(11, 0.75));
assert((later - start).get_real_secs() == 1.5); // as a double. Good for differences

const mantis::time_tag before = start - 10500ms;
assert(before.get_full_secs() == -1);           // -0.25 is -1 + 0.75
assert(before.get_frac_secs() == 0.75);
```

```python
import mantis

start = mantis.time_tag(10, 0.25)
later = start + mantis.time_tag(0, 1.5)  # the fraction may be more than 1, and is carried over
assert later == mantis.time_tag(11, 0.75)
assert later.full_secs == 11 and later.frac_secs == 0.75
assert (later - start).get_real_secs() == 1.5
```

- C++ has `+`, `-`, `+=` and `-=` with another `time_tag` or any `std::chrono` duration. Python only with another `time_tag`, so
  write `mantis.time_tag(0, 0.05)` for 50 ms. `start + 0.05` is a `TypeError`
- A whole number of seconds converts on its own in C++: `channel->start(5)` is at 5 seconds of the SDR's clock, and **not 5
  seconds from now**
- It can be compared and sorted. As with every `double`, don't count on two calculated times being exactly equal

## Which clock

A `time_tag` doesn't know which clock it is from. On a USRP `get_time_now()` starts anywhere, unless you `sync` it. For a virtual
SDR it is the time of the system. Mixing them is the usual reason for everything being `LATE`, or never starting. So always start
from [`get_time_now()`](i_channel.md#time) of the channel you schedule for:

```cpp
mantis::params::msdr_params params;
mantis::params::msdr_params::from_str("name=demo;filename=demo.fc32", params);
mantis::init(1, params);
auto [err, channel] = mantis::get_rx_channel(params, 0);
channel->start(channel->get_time_now() + 50ms);
```

## Notes

- `get_real_secs()` of a unix time loses precision, as said above. Subtract first
- It is a small value without pointers or locks. Copy it freely

## See also

[mtx_metadata](mtx_metadata.md) · [mrx_metadata](mrx_metadata.md) · [i_channel](i_channel.md#time)
