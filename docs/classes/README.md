# Classes

A page for every class of Mantis: what it is for, how it fits in with the others, who owns it, which threads may use it, what goes wrong, and
how to use it. The comments in the headers say what each function takes and returns, so that isn't repeated here.

- **Using Mantis?** Start with the [entry points](entry_points.md), and then read [mtx_channel](mtx_channel.md),
  [mrx_channel](mrx_channel.md) or [mpipe](mpipe.md)
- **Working on Mantis?** Read the [architecture](../architecture/README.md) first, which shows how everything works together
- **Installing it, options, limits of each radio:** [README](../../README.md)

The code in these pages is run by the tests, on virtual SDRs. Blocks of the same page belong together, so a later one may use what an earlier one
declared. In C++ it is the inside of a function, and `assert` needs `<cassert>`.

## For users

| Page                                                | Classes                                                                            | In a sentence                                             |
|-----------------------------------------------------|------------------------------------------------------------------------------------|-----------------------------------------------------------|
| [Entry points](entry_points.md)                     | functions of `mantis::`                                                            | find and open SDRs, and take their channels               |
| [msdr_params](msdr_params.md)                       | `msdr_params`, `virtual_msdr_params`, `msocket_params`                             | which SDR, and how to set it up                           |
| [i_channel](i_channel.md)                           | `i_channel`, `mchannel_params`                                                     | what tx and rx have in common: rate, gain, time, ownership |
| [mtx_channel](mtx_channel.md)                       | `mtx_channel`, `i_tx_channel`                                                      | send                                                      |
| [mrx_channel](mrx_channel.md)                       | `mrx_channel`, `i_rx_channel`                                                      | receive                                                   |
| [mpipe](mpipe.md)                                   | `mpipe`, `pipe_init_params`                                                        | several channels of an SDR at once                        |
| [mtx_metadata](mtx_metadata.md)                     | `mtx_metadata`                                                                     | bursts, start times and timeouts for sending              |
| [mrx_metadata](mrx_metadata.md)                     | `mrx_metadata`                                                                     | start times and timeouts for receiving, and what went wrong |
| [async_mtx_metadata](async_mtx_metadata.md)         | `async_mtx_metadata`                                                               | what became of the samples you sent                       |
| [time_tag](time_tag.md)                             | `time_tag`                                                                         | a precise point in time                                   |
| [errors](errors.md)                                 | `errors`, `error_code`, `mrx_metadata_error_codes`, `async_mtx_metadata_error_codes`, `runtime_error` | how failures are reported              |
| [channel_usage](channel_usage.md)                   | `channel_usage`, `sdr_usage`                                                       | who uses which channel                                    |
| [msdr_control](msdr_control.md)                     | `msdr_control`                                                                     | where GPIO pins are taken from                            |
| [gpio_pin and gpio_group](gpio.md)                  | `gpio_pin`, `gpio_group`                                                           | switch and read pins                                      |
| [config](config.md)                                 | variables of `mantis::config`, config_io                                           | settings for the whole process                            |
| [dpdk_status](dpdk_status.md)                       | `dpdk_status`                                                                      | whether DPDK works on this computer                       |

## For drivers

What a [new driver](../../README.md#steps-for-adding-support-for-another-driver) implements. The channel interfaces are in the table above.

| Page                                    | Classes                                                | In a sentence                                     |
|-----------------------------------------|--------------------------------------------------------|---------------------------------------------------|
| [i_device_finder](i_device_finder.md)   | `i_device_finder`                                      | finds devices and opens them                      |
| [i_stream](i_stream.md)                 | `i_tx_stream`, `i_rx_stream`, `i_stream_factory`       | moves samples of channels that belong together    |
| [i_gpio](i_gpio.md)                     | `i_gpio`                                               | GPIO pins                                         |

## Inside of the library

| Page                                                | Classes                                                                            | In a sentence                                             |
|-----------------------------------------------------|------------------------------------------------------------------------------------|-----------------------------------------------------------|
| [device_manager](device_manager.md)                 | `device_manager`                                                                   | owns all SDRs, and watches them                           |
| [msdr](msdr.md)                                     | `msdr`                                                                             | one open SDR                                              |
| [channel_allocator](channel_allocator.md)           | `channel_rules`, `channel_lease`, `request`                                        | hands out channels, and knows what an SDR can't do        |
| [gpio_bank](gpio_bank.md)                           | `gpio_bank`, `gpio_session`, `gpio_claim`                                          | who has which pin                                         |
| [Utilities](utilities.md)                           | `print_level`, and functions                                                       | printing, sockets on macOS, the time                      |

### Virtual SDRs

| Page                                                | Classes                                                                            | In a sentence                                             |
|-----------------------------------------------------|------------------------------------------------------------------------------------|-----------------------------------------------------------|
| [Virtual channels](virtual_channels.md)             | `virtual_channel`, `virtual_rx_channel`, `virtual_tx_channel`, `virtual_rx_channel_file`, `virtual_tx_channel_file`, `virtual_rx_channel_socket`, `virtual_tx_channel_socket`, `virtual_transceiver_properties`, `rx_schedule`, `wait_result`, `deadline`, `async_message_queue` | channels made of files and sockets |
| [Virtual streams](virtual_streams.md)               | `virtual_rx_stream`, `virtual_tx_stream`, `virtual_stream_factory`                 | pipes made of those                                       |
| [msocket](msocket.md)                               | `msocket`                                                                          | a socket with timeouts that keeps samples whole           |
| [virtual_device_finder](virtual_device_finder.md)   | `virtual_device_finder`, `virtual_gpio`, and virtual_utils                         | creates them                                              |

### USRPs

Only built if UHD is found. Tested with a fake USRP, and not with a radio yet.

| Page                                                | Classes                                                                            | In a sentence                                             |
|-----------------------------------------------------|------------------------------------------------------------------------------------|-----------------------------------------------------------|
| [UHD channels](uhd_channels.md)                     | `uhd_channel`, `uhd_rx_channel`, `uhd_tx_channel`                                  | settings of a USRP's channels                             |
| [UHD streams](uhd_streams.md)                       | `uhd_rx_stream`, `uhd_tx_stream`, `uhd_stream_factory`                             | their samples                                             |
| [uhd_device_finder](uhd_device_finder.md)           | `uhd_device_finder`, `i_uhd_supported_device`, `b200`, `x300`, `x400`, `unknown`, and uhd_utils | finds and opens them                         |
| [uhd_gpio](uhd_gpio.md)                             | `uhd_gpio`                                                                         | their pins                                                |
| [dpdk_utils](dpdk_utils.md)                         | functions                                                                          | decides whether to use DPDK                               |

## Programs

These aren't installed with the library, apart from the programs themselves.

| Page                                                | Classes                                                                            | In a sentence                                             |
|-----------------------------------------------------|------------------------------------------------------------------------------------|-----------------------------------------------------------|
| [stream](engine_stream.md)                          | `stream`, `device`, `stream_options`, `rx_options`, `tx_options`, `stream_stats`, `part_stats`, `virtual_mode`, `open_sdr`, `virtual_override`, `pacer` | streams between files and an SDR in the background |
| [mission_manager](missions.md)                      | `mission_manager`, `mission`, `mission_data`, `virtual_sdr`, `reader`              | saves and runs missions                                   |
| [mantis-tui](tui.md)                                | `app`, `message_log`, `stderr_capture`, `setting`, `dpdk_info`, `network_card`     | the terminal UI                                           |
| [mantis-app](app.md)                                | `main_window`, `direction_view`, `mission_dialog`, `sdr_dialog`, `sdr_list_dialog`, `file_field`, `mission_light`, `base_colors` | the desktop app             |

The `mantis` command is a single file, [src/mantis.cpp](../../src/mantis.cpp), with one struct for its `options`.

## Changing these pages

- A new class needs a line in this index, and a page or a part of one. `test_docs.py` fails without it
- It also compiles and runs every code block, and checks all links. Mark a block that can't run with `norun` after the language:
  ` ```cpp norun `
- Say why something is the way it is, and what goes wrong otherwise. Leave lists of parameters to the headers
