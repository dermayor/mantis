# Mantis

SDR Driver Abstraction Library

Architecture diagrams are found in [docs/architecture](docs/architecture/README.md), and a page for every class in
[docs/classes](docs/classes/README.md): what it is for, how to use it, and what to watch out for

## Building

```bash
cmake -S . -B build -DPYTHON=ON -DCOMPILE_EXAMPLES=ON -DMANTIS_TESTS=ON
cmake --build build -j
ctest --test-dir build --output-on-failure
```

| Option           | Default | Description                                             |
|------------------|---------|---------------------------------------------------------|
| PYTHON           | OFF     | build the python bindings (requires pybind11)           |
| COMPILE_EXAMPLES | OFF     | build the C++ examples                                  |
| MANTIS_TESTS     | OFF     | build the tests (requires Catch2 3)                     |
| MANTIS_TUI       | OFF     | build mantis-tui. Downloads FTXUI if it isn't installed |
| MANTIS_APP       | OFF     | build mantis-app (requires Qt 6.4). Linux only          |
| MANTIS_DPDK      | OFF     | support DPDK, see [DPDK](#dpdk). Linux only             |
| MANTIS_WERROR    | ON      | treat warnings as errors                                |
| MANTIS_NATIVE    | ON      | optimize for the building machine. OFF when using pip   |

UHD support is enabled if UHD is found.

[ccache](https://ccache.dev) is used if it's installed, which makes building the same code again much faster. It isn't
installed by any of the scripts. Turn it off using `-DCMAKE_CXX_COMPILER_LAUNCHER=`.

Supported on Linux and on Apple Silicon Macs. Intel Macs may work, but aren't tested.

On macOS, see [the install guide](#macos-apple-silicon) for the dependencies.

## Library Install Instructions

### Ubuntu

C++ install

```bash

curl -fsSL https://raw.githubusercontent.com/dermayor/mantis/refs/heads/main/scripts/install.sh | bash

```

Full install (C++ and Python) run the terminal command

```bash

curl -fsSL https://raw.githubusercontent.com/dermayor/mantis/refs/heads/main/scripts/install.sh | bash -s -- python

```

### macOS (Apple Silicon)

1. Install the Xcode command line tools, and [Homebrew](https://brew.sh):

   ```bash
   xcode-select --install
   ```

2. From the directory of the project, build it (including mantis-tui and the python bindings) and run
   the tests. This installs the missing dependencies, but not mantis
   itself:

   ```bash
   bash scripts/install_local.sh python test build-only
   ```

3. Install to `/usr/local`, which asks for your password. `python` is for the python bindings, and `uhd` for USRP support.
   Leave out what you don't need. mantis-tui is always included:

   ```bash
   bash scripts/install_local.sh python uhd
   ```

4. Check that it works:

   ```bash
   mantis --find
   ```

   ```bash
   mantis-tui
   ```

   ```bash
   "$(brew --prefix)/bin/python3" -c "import mantis; print(mantis.__version__)"
   ```

To use the bindings in a virtual environment instead, run `pip install .` inside of it (requires python 3.12 or newer).

The script prints the packages it installed, and the command which removes them. To install the dependencies on your own:

```bash
brew install cmake nlohmann-json boost
brew install uhd              # optional, for USRPs
brew install python pybind11  # for -DPYTHON=ON
brew install catch2           # for -DMANTIS_TESTS=ON
```

### From local source

`scripts/install_local.sh` installs the source it is a part of instead of downloading it, on both Ubuntu and macOS. See
`--help` for its options.

### Docker

`scripts/build_docker.sh [tui] [uhd] [--name IMAGE]` builds an image with mantis installed, and with only the parts that you
ask for. Its containers start in bash:

```bash
scripts/build_docker.sh tui uhd --name mantest
docker run --rm -it mantest
```

Without `--name` it is called `mantis:base`, `mantis:tui`, `mantis:uhd` or `mantis:uhd-tui`. `docker build .` includes both.

## Steps for adding support for another driver

1. Add support in the project's cmake
    - Find the relevant driver package
    - If the package is found:
        - add a compile flag indicating so (example M_UHD)
        - append the driver library to the variable MANTIS_DRIVER_LIBS var, and its name to MANTIS_ACTIVE_DRIVERS
        - append the src/detail/driver_impl/<new_driver>/*.cpp files to the SOURCE_FILES var
        - add an install() function in the cmake that installs the include/mantis/detail/driver_impl/<new_driver> directory to
          include/mantis/detail/driver_impl/

2. Create 2 new directories:
    - include/mantis/detail/driver_impl/<new_driver>/ and src/detail/driver_impl/<new_driver> where you will store your .h and .cpp files
      respectively

3. Implement the interfaces found in include/mantis/lib/driver_specific/interfaces (including i_stream_factory, which
   creates streams once channels are taken) and metadata conversion functions for your
   new driver. This can be done however you like, but it is recommended you use the uhd implementation as a reference

   For GPIO implement i_gpio and give it to the msdr using set_gpio. Without it the SDR simply has none

4. Add your <new_driver>_device_finder to the device_managers init_internal and find functions. Use the uhd version as
   an example.

5. Your new driver should be ready to go!

## Channels and pipes

All channels of an SDR are available once it is initialized. They can be used in two ways, and at the same time:

- **On their own**, using `get_tx_channel` / `get_rx_channel`. Each one is independent.
- **Together, in a pipe**, using `open_pipe`. The pipe sends or receives on all of its channels at once, and keeps them
  aligned. Its channels can be configured one by one, but only the pipe can stream.

A channel is free again once no one holds it, or the pipe it belongs to. Taking channels never affects those in use.

```cpp
mantis::params::pipe_init_params pipe_params;
pipe_params.source_params = params;
pipe_params.tx_chan_num = 1;
pipe_params.rx_chan_num = 2; // or rx_channels = {0, 1} for specific ones
auto [err, pipe] = mantis::open_pipe(pipe_params);

pipe->set_rx_rate(1e6);
pipe->start(); // receive continuously
size_t received = pipe->receive<std::complex<float>>({buff_0, buff_1}, num_samples, metadata);
pipe->stop();
```

In python `pipe.receive(buffer, metadata)` and `pipe.send(buffer, metadata)` take an array of shape (channels, samples).

### GPIO

Every channel and pipe has a control, for what belongs to the whole SDR and not to a channel. Pins are taken from it:

```cpp
auto [err, channel] = mantis::get_tx_channel(params, 0);
if (!mantis::errors::succeeded(err)) {
    return err;
}
auto [pin_err, pin] = channel->get_control()->get_gpio(8);
if (!mantis::errors::succeeded(pin_err)) { // GPIO_UNAVAILABLE, INVALID_GPIO, GPIO_IN_USE...
    return pin_err;
}
pin->set_output(false); // an output, starting low
pin->write(true);       // from now on, only change the level
```

- `has_gpio()` of a channel, pipe or control tells whether the SDR has any, and `get_gpio_pins()` of the control their numbers
- **A pin has one owner**, whichever channel it was taken through. Others get `GPIO_IN_USE` until it's gone.
  `get_channel_usage(params)` tells which pins are in use
- **It stops once its channel or pipe is closed, or once no one holds it**: it goes back to being an input, and is free
  again. Using it after its channel was closed returns `CHANNEL_CLOSED`. So keep both for as long as the pin is needed. If it
  switches something while transmitting, wait for the end of the burst (`recv_async_message`) before closing
- An input isn't the same as low. Some of the pins have a pull-up, i.e. all those of the B200mini, so what is connected may
  see it as high
- Pins never follow the radio on their own, only what is written to them. A program that is killed leaves them as they are,
  until the SDR is opened again

`get_gpio_group({0, 1, 2})` takes several pins, or none of them if one is in use. `set_output_all`, `write_all` and
`write_levels` change all of them at once, and `write(1, true)` a single one:

```cpp
auto [err, group] = channel->get_control()->get_gpio_group({0, 1, 2});
group->set_output_all(false);
group->write_levels({true, false, true}); // in the order of get_pins()
```

| SDR                | Pins    | Connector                       |
|--------------------|---------|---------------------------------|
| B210               | 0 to 7  | J504, 3.3 V                     |
| B200, B210         | 8 and 9 | J400, **1.8 V**                 |
| B200mini, B205mini | 0 to 7  | J6, 3.3 V                       |
| X300, X310         | 0 to 11 | front panel, up to 5 mA per pin |
| Virtual            | from 0  | `gpio_pin_num` in the params    |

These are GPIO numbers, not positions on the connector. For those see the UHD manual of the device. B200 and B210 boards
before revision 6 don't have the connectors, but mantis can't tell. Other SDRs (i.e. X410) have no GPIO support yet.

> Not tested with an actual radio yet, only on a fake one.

### Continuous receive

Without `start()` every `receive` asks the SDR for a separate block, and whatever arrives between two calls is lost. After
`start()` consecutive calls return consecutive samples. If they aren't received fast enough the metadata's code is
`BUFFER_OVERFLOW` (`OVERFLOW` in python). Both channels and pipes have `start` and `stop`.

### B200 series

- Both rx channels of a b210 share an LO, and so do both tx channels. Two channels of the same direction can therefore only
  be used **in a pipe**, otherwise `SHARED_LO_IN_USE` is returned. 1 tx and 1 rx channel can be used on their own.
- Tuning one channel of a pipe also tunes the one it shares an LO with. This is up to the user, mantis doesn't check it.
- **All channels share the master clock**, and it is up to the user not to change it while something is streaming. Unless
  `master_clock_rate` is given UHD chooses it automatically, so it may change whenever a rate is set *or a channel is
  taken*. It also has to fit the rates of all channels at once, including ones that were used earlier, so a rate may not be
  reachable: check what `set_rate` returns. Set `master_clock_rate` to prevent all of this. 2 channels in the same direction allow up to 30.72e6.
- UHD can't run exactly 3 channels. For 1 tx + 2 rx or 2 tx + 1 rx mantis also turns on the 4th one, which is then
  **dead**: no one can use or control it. A dead tx channel transmits zeros with minimum gain, so some LO leakage is
  possible. If the 4th channel can't be added, since its partner is already streaming on its own, the result is
  `UNSUPPORTED_CHANNEL_LAYOUT`.

`pipe->get_dead_tx_channels()` / `get_dead_rx_channels()` tell which channels are dead, and `get_channel_usage(params)` what
every channel of an SDR is used for: `FREE`, `SINGLE`, `PIPE` or `DEAD`. It also has the GPIO pins that are in use.

A virtual SDR with `type=b200` has the same rules, which is useful for testing without one.

To check all of this on a real SDR, build the examples and run `multi_channel_check`. It looks for lost samples, and only
receives unless `--tx` is passed.

## Virtual Functionality

- Mantis includes support for virtual sdrs. This can be enabled/disabled/forced at run time using the ALLOW_VIRTUAL and
  FORCE_VIRTUAL flags in the mantis-config.json file
- Virtual sdrs operate in 2 modes: file and socket. It is important to note that file always overrides, so if you input
  both a file path and a network host the channel will default to file mode
- Virtual sdrs have 1 tx and 1 rx channel, unless tx_channel_count/rx_channel_count are set in the params
- They have no GPIO pins, unless gpio_pin_num (up to 32) is set in the params. Pins are kept in memory: outputs read back
  what was written, and inputs are always low
- Socket/file can be chosen per sdr using the params filename, host, port and socket_type, which can also be given in an
  args string, i.e. "filename=/tmp/a.32fc" or "host=127.0.0.1;port=1234"
- File Behavior:
  - Tx: will open params.filename (or
    BASE_FILENAME_tx_channel_<channel_num>_init_<curr_sdr_init>.FILE_EXTENSION) on the first send, overwriting it
  - Rx: will open params.filename (or
    BASE_FILENAME_rx_channel_<channel_num>_init_<curr_sdr_init>.FILE_EXTENSION), and loop over it. If it doesn't exist
    yet, opening it is attempted again on every receive
  - If there is more than one channel in the same direction, _<tx/rx>_channel_<channel_num> is added to params.filename
- Socket Behavior:
  - Tx/Rx: will open a socket of type SOCKET_TYPE and attempt to bind/connect _AT CHANNEL CONSTRUCTION TIME_ on
    DEFAULT_VIRTUAL_HOST at port DEFAULT_VIRTUAL_PORT++, these can be overridden with the params.socket_params fields
    before channel creation
  - If Tx couldn't connect, it will try again on every send. Rx accepts clients on receive. Neither blocks for longer than
    the timeout in the metadata, so users must check how many samples were actually sent/received
  - UDP datagrams are up to 64000 bytes, or 9216 on macOS (its default limit)
  - If there is more than one channel in the same direction, channel_num is added to params.socket_params.port
- Time is the system (unix) time. Scheduled sends/receives which are late print "L" but still go through. Both
  wait for their time first, and the timeout counts from there

## DPDK

DPDK lets UHD use a network card directly instead of through Linux, for rates that are too much for normal networking. It
works with networked USRPs (X3xx, X4xx, N3xx and E320), on Linux only: CMake refuses `-DMANTIS_DPDK=ON`
on macOS. USB devices ignore it. It is always off by default, even if mantis was built with it.

> Not tested with an actual radio yet. Up to there it was: UHD starts DPDK, takes over an (emulated) network card, and sends
> through it.

### Setup

Only for Ubuntu and Debian. Elsewhere UHD has to be built from source, with DPDK installed.

1. `scripts/install_local.sh dpdk` installs mantis with DPDK support (`-DMANTIS_DPDK=ON`).
2. `scripts/install_dpdk.sh` replaces UHD by the version that supports DPDK, as Ubuntu's normal one doesn't. **Programs which
   insist on the normal UHD get removed**, i.e. GNU Radio. It lists them first and only continues if you type `yes`.
   `--undo` brings them back.
3. `scripts/configure_dpdk.sh`, or F6 in mantis-tui, sets up a network card. See `--list` for the available ones:

   ```bash
   sudo scripts/configure_dpdk.sh --card enp1s0f0 --ip 192.168.40.1/24
   ```

   It shows what it will change and asks for a `yes`: memory which is reserved for DPDK (hugepages), the driver of the card,
   and `uhd.conf`. **Linux can't use the card while it belongs to DPDK**, so cards that carry your internet or have
   connections are refused. It has to be run again after a reboot. `--undo` undoes all of it.
4. Set `USE_DPDK` to true in the [config](#config-file), or `use_dpdk=1` in the args of a single SDR.

`mantis --dpdk_status` shows what is missing. Installed scripts are in `/usr/local/share/mantis`.

### Using it

```bash
sudo MANTIS_CONFIG_FILE="$HOME/.config/mantis/mantis-config.json" mantis -r -a "addr=192.168.40.2;use_dpdk=1" -F samples
```

- DPDK usually has to run as root. Root has its own config files for both mantis and UHD
- **Give the address of the radio** (`addr`), as UHD can't search for radios using DPDK. `second_addr` is for its second
  port, and N3xx/X4xx/E320 also need `mgmt_addr`, the address of their normal network port
- Without `addr`, networked radios are only found if Linux can still reach them
- If DPDK is requested but can't be used the result is `DPDK_UNAVAILABLE`. Mantis never falls back to normal networking, or
  to a virtual SDR
- If no radio answers, UHD takes about half a minute to give up
- Only one program can use DPDK at a time, and it can only be started once by each. After fixing its setup, restart the
  program
- `uses_dpdk` in `msdr_params` tells whether an SDR uses DPDK, and `get_dpdk_status()` whether it can be used. UHD doesn't
  tell if a device really is using it, so `uses_dpdk` means that UHD was told to and accepted
- Settings of DPDK itself (cores, MTU, buffers) belong in `uhd.conf`, see the
  [UHD manual](https://files.ettus.com/manual/page_dpdk.html)

## Installed Binaries

A full library install will install the "mantis" binary for your convenience.

Functionality includes finding devices, tx/rx from/to a file, and transmitting a cw.
Run ```mantis --help``` for more details.

## Terminal UI

`mantis-tui` (built with `-DMANTIS_TUI=ON`) finds devices, streams from/to a file, and edits the config file.

- F2 scan, F3 switch between hardware only / hardware + virtual / virtual only, F4 config, F5 start/stop, F6 DPDK,
  q quit
- Macs may need fn to be held for the F keys
- Tab or up/down move between fields. Enter on a file field opens a file browser
- Numbers may have a k/M/G suffix, i.e. 2.4G
- Anything virtual is magenta and says VIRTUAL. A real device which can't be opened is an error, it never falls back to a
  virtual one
- Several channels can be streamed together, i.e. `0,1`. When receiving each one gets a file of its own (`data_ch0.fc32`), and
  when transmitting they all send the same file. While streaming, all ports of the device are shown along with their state
- `mantis-tui --no-virtual` never uses virtual SDRs, whatever the config says
- "Virtual file" is what the virtual SDR itself reads from (rx) or writes to (tx). Leave it empty to use the config
- Virtual SDRs are slowed down to the sample rate
- F6 shows what [DPDK](#dpdk) still needs, sets up a network card for it, and turns it on or off. Enter the address of the
  radio there, otherwise it can't be found. Devices which use DPDK are marked

## Desktop app

`mantis-app` saves **missions** and runs several of them at once. A mission is a named setup: an SDR, what to receive to a
file, and/or what to transmit (a file, or a CW). Linux only, and **only virtual SDRs for now**: it never opens a radio.

```bash
sudo apt install qt6-base-dev
cmake -S . -B build -DMANTIS_APP=ON
cmake --build build -j
./build/mantis-app
```

- Add an SDR first (SDRs...). It is a file or a socket, see [Virtual Functionality](#virtual-functionality). One that behaves
  like a B200 series has the [same rules](#b200-series)
- RX and TX of a mission, and several channels (`0,1`), are streamed together as a single pipe
- **Missions can share an SDR** if they use different channels. One that needs a channel of a running mission, or writes to
  the same file, doesn't start and says why. It never affects those that are running
- Missions that are started together aren't aligned with each other. Channels that have to be belong in the same mission
- The **state** is green while a mission runs, yellow while it's idle (never started, stopped by you, or done sending), and
  red if it ended with an error or reached its max size
- **Max size** stops receiving once all files of the mission have that size together. It starts at 10 GB, untick it for no
  limit. Whatever a virtual SDR writes while transmitting has no limit
- A mission ends by itself once both of its directions are done. If one of them fails, both end
- Starting asks before it overwrites any file, also one that the mission wrote itself. If you say no, nothing starts
- Quitting stops all missions. They are saved, and all idle when the app is opened again. Nothing starts by itself
- Dark mode follows the desktop until you press its button. The choice is kept in `~/.config/mantis/mantis-app.conf`
- The button in each row starts the mission (triangle), or stops it while it runs (square). There is no pause.
  **Start all** and **Stop all** are on top. Starting a mission that already runs only says so, it's never restarted
- F5 starts and F6 stops the selected missions, a double click edits

### Missions file

`~/.local/share/mantis/missions.json` (or in `$XDG_DATA_HOME`). `MANTIS_MISSIONS_FILE` sets a different path. It is separate
from the [config](#config-file), which still decides the sample format. Close the app before editing it by hand. A file with a
mistake in it is reported, and never overwritten.

```json
{
  "version": 1,
  "sdrs": [
    {"name": "loop", "virtual": true, "type": "b200", "tx_channels": 2, "rx_channels": 2, "filename": "/tmp/loop.fc32"},
    {"name": "net", "virtual": true, "host": "127.0.0.1", "port": 7777, "udp": false}
  ],
  "missions": [
    {
      "name": "Record both",
      "sdr": "loop",
      "rx": {"channels": [0, 1], "freq": 100e6, "rate": 2e6, "gain": 30, "file": "/tmp/fm.fc32", "max_size": 10e9},
      "tx": {"channels": [0], "freq": 100e6, "rate": 1e6, "gain": 0, "source": "cw"}
    }
  ]
}
```

- `virtual` has to be there and true, as real SDRs aren't supported yet
- `type` is `virtual` (default) or `b200`. There is 1 channel in each direction unless `tx_channels` / `rx_channels` are set
- `max_size` is in bytes, null for no limit
- `source` is `cw`, or `file` along with `file` and optionally `repeat`

## Examples

Examples in both c++ and python can be found in the examples dir. The python ones need numpy.

For [pipes](#channels-and-pipes) there are two in each language. Without arguments they use a virtual SDR that receives what it
sends, so they work without a radio, but need `ALLOW_VIRTUAL` in the [config](#config-file). Pass the args of a real SDR to
use that instead, and note that they transmit. The warnings about not being able to connect are harmless: the sockets of the
virtual SDR only find each other once it receives.

- `pipe_simple`: open a pipe with 2 tx and 2 rx channels, send a block, and receive one
- `pipe_scheduled`: send and receive at the same time, starting at a set time, with a different tone on each channel

## Timeouts

`metadata.timeout` is how long a single send or receive may take, in seconds. If it isn't set, `DEFAULT_TIMEOUT` of the
[config](#config-file) is used, as it was when the channel or pipe was opened. Once the time is up, the number of samples
moved so far is returned.

- **Scheduled receives**: the timeout counts from the start time, and not from the call. A receive that is scheduled for 5
  seconds from now with a timeout of 1 gives up after 6 seconds. Same for the first receive after `start(time)`, where
  `stop()` ends the wait early.
- **Scheduled sends**: virtual SDRs do the same. A USRP accepts samples ahead of their time, so the timeout is only how long
  to wait for space in its buffer.
- The TUI, the app and the CLI use the default as well. They only notice that they should stop once a send or receive
  returns, so a long default also makes stopping slow if there is no data.

## Config File

Mantis has a JSON config file, mantis-config.json which installs to ~/.config/mantis/
Users may define a different config file path with the MANTIS_CONFIG_FILE env var. If it isn't set and there is no config
file in the default path, default values are used.
Installing does not overwrite an existing config file

### Options

- ALLOW_VIRTUAL (bool): allow use of virtual msdrs
- FORCE_VIRTUAL (bool): force the use of virtual msdrs even when physical sdrs are attached. Requires ALLOW_VIRTUAL
- USE_CONFIG_MSDRS (bool): allow the use of the msdrs defined in the VIRTUAL_MSDRS section of the json (detailed below)
- DEFAULT_VIRTUAL_TX_MODE (str, "SOCKET" or "FILE"): defines default virtual tx channel mode
- DEFAULT_VIRTUAL_RX_MODE (str, "SOCKET" or "FILE"): defines default virtual rx channel mode
- DEFAULT_VIRTUAL_HOST (str, ip -- i.e. "0.0.0.0"): defines default host for virtual rx/tx socket channels
- BASE_FILENAME (str): the base filename for all default virtual rx/tx channels. If filename is not provided in the
  params themselves, file format is BASE_FILENAME_<rx/tx>\_channel_\<channe_num>\_init_\<sdr_init>\.FILE_EXTENSION
- DEFAULT_VIRTUAL_PORT (int): default port for rx/tx socket channels, will increment by 1 after use. i.e. channel 1
  DEFAULT_VIRTUAL_PORT, channel 2 DEFAULT_VIRTUAL_PORT + 1, etc...
- FILE_EXTENSION (str): file extension, i.e. ".32fc", ".bin"
- MONITOR_THREAD_SLEEP_TIME (int): defines sleep time for sdr healthcheck thread in milliseconds
- RECONNECTION_THREAD_SLEEP_TIME (int): defines sleep time for sdr reconnection thread in milliseconds (unused as of the
  time of writing)
- CPU_SAMPLE_FORMAT (str, "fc32" or "fc64"): defines working sample format fc32 for complex float, fc64 for complex
  double
- OTW_SDR_FORMAT (str): defines the over the wire data format, i.e. "sc16"
- SOCKET_TYPE (int, 1 or 2): defines the socket type. 1 for TCP, 2 for UDP
- USE_DPDK (bool, false by default): use [DPDK](#dpdk) for USRPs that support it. `use_dpdk` in the params of an SDR takes
  precedence
- DEFAULT_TIMEOUT (float, 0.1 by default, must be positive): how long sending and receiving may take, in seconds. Used if
  the metadata has no `timeout`, and by `recv_async_message` in python if it isn't given one. See [timeouts](#timeouts)
- VIRTUAL_MSDRS (list of jsons): declare custom virtual sdrs. These will be created at device_manager startup. more
  details below

#### VIRTUAL_MSDRS

List of jsons defining custom virtual sdrs
each sdr json may contain:

- NAME
- TYPE
- SERIAL
- PRODUCT
- ADDR
- MASTER_CLOCK_RATE
- SEND_BUFF_SIZE
- RECV_BUFF_SIZE
- CLOCK_SOURCE
- TIME_SOURCE
- FPGA
- MGMT_ADDR
- SECOND_ADDR
- GPIO_PIN_NUM (int): number of GPIO pins, 0 by default

- 2 arrays of channels
  - TX_CHANNELS
  - RX_CHANNELS

Each channel may contain:

- MODE (str, "FILE" or "SOCKET"): channel type
- FILENAME (str): full filename to use
- HOST (str, ip -- i.e. "0.0.0.0"): channel host (if in socket mode)
- PORT (int): channel port (if in socket mode)
