# errors

`mantis::errors`, `mantis::metadata_errors`, `mantis::runtime_error` ·
[error_codes.h](../../include/mantis/lib/errors/error_codes.h),
[mrx_metadata_errors.h](../../include/mantis/lib/errors/mrx_metadata_errors.h),
[async_mtx_metadata_errors.h](../../include/mantis/lib/errors/async_mtx_metadata_errors.h),
[exceptions.h](../../include/mantis/detail/utilities/exceptions.h) · in Python `mantis.errors`, `mantis.metadata_errors`

Mantis has three ways to say that something went wrong, depending on what it was:

| What                                                         | How                                                          |
|--------------------------------------------------------------|--------------------------------------------------------------|
| Anything you should expect: no radio, channel in use, timeout | an `errors::error_code` is returned                          |
| Something about the samples: overflow, late, underflow       | a code in the [metadata](mrx_metadata.md#code)               |
| A mistake in the program, or a broken config                 | a [`runtime_error`](#runtime_error) is thrown                |

## errors

A class with only static members. `error_code` is the enum, and everything else helps to work with it:

```cpp
#include <mantis/mantis.h>
using mantis::errors;
using ec = errors::error_code;

const auto err = mantis::get_tx_channel({}, 0).first; // nothing was opened yet
assert(err == ec::NO_SDRS_CONNECTED);
assert(!errors::succeeded(err));
std::cout << errors::mantis_errno(err) << "\n"; // No SDRS connected

// SUCCESS, or one of these. For failures that you can live with
assert((errors::succeeded<ec::NO_SDRS_CONNECTED, ec::TIMEOUT>(err)));
// anything but these
assert(errors::succeeded_as_long_as_not<ec::INVALID_ARGUMENT>(err));
```

```python
import mantis
from mantis import errors as me

err, channel = mantis.get_tx_channel(mantis.msdr_params(), 0)  # nothing was opened yet
assert err == me.error_code.NO_SDRS_CONNECTED
assert channel is None
print(me.mantis_errno(err))  # No SDRS connected
```
<!-- test python
assert bool(me.error_code.SUCCESS)
-->

- Always compare to `SUCCESS`. In Python **`if err:` is true even for `SUCCESS`**. C++ doesn't compile `if (err)`
- The numbers behind the codes may change between versions, so don't save them
- What a code means depends on who returned it. The pages of the functions have tables: [entry points](entry_points.md#errors),
  [mpipe](mpipe.md#errors), [GPIO](msdr_control.md#errors)

### Adding a code

It needs a line in three places: the enum, its message in `error_codes.cpp`, and the Python enum in
`python/pybind/errors/error_codes.hpp`.

## metadata_errors

A namespace with two enums. Their numbers are those of UHD, and that is why converting between them is just a cast.

| Enum                             | Where                                                      | Several at once |
|----------------------------------|------------------------------------------------------------|-----------------|
| `mrx_metadata_error_codes`       | `code` of [mrx_metadata](mrx_metadata.md#code)             | no              |
| `async_mtx_metadata_error_codes` | `code` of [async_mtx_metadata](async_mtx_metadata.md)      | yes, flags      |

`metadata_errors::mantis_errno` has a version for each of them. In Python two names are shorter than in C++:
`OVERFLOW` instead of `BUFFER_OVERFLOW`, and `UNDERFLOW` instead of `BUFFER_UNDERFLOW`. macOS has macros with the short names, so C++ can't use them.

```python
import mantis

rx_code = mantis.metadata_errors.mrx_metadata_error_codes  # "from mantis.metadata_errors import" doesn't work
assert mantis.metadata_errors.mantis_errno(rx_code.TIMEOUT) == "No data received by timeout"
```

## runtime_error

`mantis::runtime_error` derives from `std::runtime_error`, and is a `RuntimeError` in Python. It means that the program has to
be fixed, so there is no need to put a `try` around every call. It is thrown for

- an invalid config file, by the first call of anything ([config](config.md))
- streaming with a channel of a [pipe](mpipe.md), or the wrong number of buffers
- samples whose size doesn't match `CPU_SAMPLE_FORMAT` (USRPs only)

UHD has exceptions of its own. Mantis catches them where SDRs and streams are opened and for GPIO, and turns them into codes such
as `SDR_INIT_FAILURE`, `STREAM_FAILURE` and `GPIO_FAILURE`. **Settings and streaming let them through**, so a program that must
survive a pulled cable should catch `std::exception` around its streaming loop.

## The log

Whenever a code can't say enough, the reason is printed as well: a driver's message, or which port was taken. Programs with a UI
can [redirect it](utilities.md#prints).

## See also

[entry points](entry_points.md) · [mrx_metadata](mrx_metadata.md) · [async_mtx_metadata](async_mtx_metadata.md)
