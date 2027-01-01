# dpdk_status

`mantis::dpdk_status` · [dpdk_status.h](../../include/mantis/lib/classes/msdr/dpdk_status.h) · in Python `mantis.dpdk_status`

Whether [DPDK](../../README.md#dpdk) can be used on this computer, and what is missing if not. You get one from
`mantis::get_dpdk_status()`. `mantis --dpdk_status` and F6 in `mantis-tui` show the same.

```cpp
#include <mantis/mantis.h>

const auto status = mantis::get_dpdk_status();
if (!status.is_usable()) {
    std::cout << "No DPDK: " << status.problem << "\n";
}
```

```python
import mantis

status = mantis.get_dpdk_status()
if not status.is_usable():
    print("No DPDK:", status.problem)
```

| Field           | Meaning                                                                                        |
|-----------------|------------------------------------------------------------------------------------------------|
| `enabled`       | `USE_DPDK` of the [config](config.md). `use_dpdk` of a single SDR's params overrides it        |
| `built`         | Mantis was built with `-DMANTIS_DPDK=ON`                                                       |
| `uhd_supported` | the installed UHD was built with DPDK                                                          |
| `hugepages_mb`  | memory that is reserved for DPDK, in MiB                                                       |
| `version`       | of DPDK, empty if Mantis was built without                                                     |
| `problem`       | the first thing that is missing, empty if nothing is                                           |

## Good to know

- `is_usable()` and `enabled` have nothing to do with each other: DPDK can be usable but off, or on but not usable. The latter
  is a `DPDK_UNAVAILABLE` from `init`. Mantis never falls back to normal networking
- It only looks at what can be checked **without starting DPDK**, as that takes all hugepages until the program ends. The network
  card and `uhd.conf` are checked by UHD when the SDR is opened
- There is only one `problem` at a time. Fix it, and ask again. After fixing something, restart programs that tried to use DPDK
- It is a copy, made when you asked. It doesn't change later
- Without UHD in the build, `problem` says so, and everything about DPDK is off

## See also

[DPDK in the README](../../README.md#dpdk) · [dpdk_utils](dpdk_utils.md) for how it is decided ·
[flow chart](../architecture/README.md#dpdk)
