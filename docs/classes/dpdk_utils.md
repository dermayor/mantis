# dpdk_utils

[dpdk_utils.h](../../include/mantis/detail/driver_impl/uhd/utilities/dpdk_utils.h) · internal, only built with UHD

Functions that decide whether an SDR uses [DPDK](../../README.md#dpdk). Everything about that is in here, so that the
[uhd_device_finder](uhd_device_finder.md) only has to ask. DPDK itself is only used by UHD, never by Mantis.

| Function                  | Question                                                                                                 |
|---------------------------|----------------------------------------------------------------------------------------------------------|
| `is_dpdk_requested`       | does the user want it? `use_dpdk` of the params, or `USE_DPDK` of the [config](config.md) if that is empty |
| `supports_dpdk`           | could this device? X3xx, X4xx, N3xx and the E320, but not over PCIe                                      |
| `is_dpdk_search`          | should we search with it? Only if the address is known                                                   |
| `get_dpdk_status`         | does it work on this computer? See [dpdk_status](dpdk_status.md)                                         |
| `set_dpdk_started`        | not a question: call it before UHD is told to use DPDK                                                   |

The result for an SDR is `uses_dpdk` in its [params](msdr_params.md). If it is wanted and supported but doesn't work, opening fails with
`DPDK_UNAVAILABLE`.

## Traps

- **Never pass `use_dpdk=0` to UHD.** It only looks whether the argument is there, and turns DPDK on. Leave it out instead. That is also why
  `use_dpdk` isn't part of `get_config_args`
- **Starting DPDK without free hugepages may never return.** So `get_dpdk_status` has to be asked first. It reports all
  hugepages being in use as a problem, unless this process started DPDK itself: then it's probably the one that uses them
- It can only be started once per process, and keeps its memory until the end
- `hugepages_dir` is a variable so that tests can use a folder of their own

## See also

[dpdk_status](dpdk_status.md) · [flow chart](../architecture/README.md#dpdk) · [DPDK page of the TUI](tui.md#dpdk)
