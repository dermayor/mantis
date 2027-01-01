# Mantis architecture

The SVGs are rendered from the `.dot` files next to them (`dot -Tsvg x.dot -o x.svg`). The rest are mermaid, which
GitLab and GitHub render on their own.

Each class is described in detail in [docs/classes](../classes/README.md).

## Components

![components](components.svg)

## Channel class hierarchy

`i_channel<ChannelT>` inherits from its template argument, which is how tx/rx functionality is added to it.

![channel classes](channel_classes.svg)

A UHD channel streams using the stream it was given, and a virtual one on its own. Pipes always stream using an `i_tx_stream`
and an `i_rx_stream`, which the driver makes for all of their channels at once:

```mermaid
flowchart BT
    uf[uhd_stream_factory] --> f["«interface» i_stream_factory<br/>make_tx_stream / make_rx_stream"]
    vf[virtual_stream_factory] --> f
    us["uhd_tx_stream / uhd_rx_stream<br/>a single UHD streamer"] --> s["«interface» i_tx_stream / i_rx_stream"]
    vs["virtual_tx_stream / virtual_rx_stream<br/>reads / writes each channel"] --> s
```

## Initialization

`device_manager::init(num, params)`. Everything below happens while holding `device_manager::lock`.

```mermaid
flowchart TD
    start([init num, params]) --> neg{num < 0?}
    neg -- yes --> inv[INVALID_ARGUMENT]
    neg -- no --> dpdk{use_dpdk invalid?}
    dpdk -- yes --> inv
    dpdk -- no --> force{FORCE_VIRTUAL and<br/>ALLOW_VIRTUAL?}
    force -- "yes, num = 0" --> all
    force -- yes --> virt[virtual_device_finder::init]
    force -- no --> uhd{built with UHD?}
    uhd -- no --> rest
    uhd -- yes --> count[count unused matching USRPs]
    count -- "none, but asked for by<br/>address using DPDK" --> nodpdk[DPDK_UNAVAILABLE /<br/>NO_SDRS_FOUND]
    count --> enough{enough for num,<br/>or ALLOW_VIRTUAL?}
    enough -- no --> insuf[INSUFFICIENT_SDRS_FOUND]
    enough -- yes --> any{any found?}
    any -- no --> rest
    any -- yes --> uinit[uhd_device_finder::init<br/>validate + make per type]
    uinit -- failed --> err[INVALID_MCR / DPDK_UNAVAILABLE /<br/>SDR_INIT_FAILURE]
    uinit -- ok --> rest{SDRs still needed?}
    rest -- "num = 0" --> all{any SDR managed?}
    all -- yes --> ok[SUCCESS]
    all -- no --> none[NO_SDRS_FOUND]
    rest -- no --> ok
    rest -- "yes, ALLOW_VIRTUAL" --> virt
    rest -- "yes, not allowed" --> insuf
    virt -- "all created" --> ok
    virt -- "exception" --> fail[SDR_INIT_FAILURE]
```

## DPDK

Only UHD uses DPDK. Mantis decides whether to ask for it (`dpdk_utils.h`), using the `use_dpdk=1` argument. The argument must
be left out otherwise, as UHD only checks that it is there. Mantis itself only links `librte_eal`, for its version.

```mermaid
flowchart TD
    s([open an SDR]) --> r{use_dpdk of the params,<br/>or USE_DPDK if unset}
    r -- off --> n[normal networking / USB]
    r -- on --> a{supported by<br/>this type of device?}
    a -- no --> n
    a -- yes --> u{built with it, UHD supports it,<br/>hugepages reserved and free?}
    u -- no --> e[DPDK_UNAVAILABLE]
    u -- yes --> d[use_dpdk=1]
```

While searching, `use_dpdk` is only given along with an address. Starting DPDK takes a while, hides devices that Linux can
reach, and it can't discover any.

`mantis-tui` doesn't change the system itself, it runs `configure_dpdk.sh` in the terminal.

## Virtual channel mode selection

```mermaid
flowchart TD
    a([create virtual channel]) --> f{filename given?}
    f -- yes --> file[FILE]
    f -- no --> h{host or port given?}
    h -- yes --> sock[SOCKET]
    h -- no --> d{DEFAULT_VIRTUAL_TX/RX_MODE}
    d -- FILE --> file
    d -- SOCKET --> sock
    file --> fn["filename as is. With several channels in the same direction:<br/>name_tx_channel_N.ext. Default: BASE_FILENAME_tx_channel_N_init_M"]
    sock --> pn["port as is. With several channels in the same direction: port + N.<br/>Default: DEFAULT_VIRTUAL_PORT, then one more for each channel"]
```

Channels from `VIRTUAL_MSDRS` use their own `MODE` instead, falling back to the default mode.

## Acquiring and using a channel

```mermaid
sequenceDiagram
    participant U as User
    participant DM as device_manager
    participant A as channel_allocator
    participant S as msdr
    participant C as channel
    U->>DM: init(1, params)
    DM->>S: create (through a device finder)
    S->>C: create
    U->>DM: get_tx_channel(params, 0)
    DM->>S: compare(params), is_valid()
    DM->>A: take_tx_channel(msdr, 0)
    alt someone else holds the channel
        A-->>U: CHANNEL_IN_USE
    else
        A->>S: make_tx_stream({channel 0})
        A-->>U: SUCCESS, shared_ptr
    end
    loop until done
        U->>C: is_valid()
        U->>C: send(data, n, metadata)
        C-->>U: samples sent (may be less than n)
    end
    U->>C: send(data, 0, end_of_burst)
    U->>C: recv_async_message()
    C-->>U: BURST_ACK
    Note over U,C: dropping the shared_ptr closes the stream, and makes the channel available again
```

## Taking channels

A device is opened once, with all of its channels but without any streams. A stream is only created when its channels are
taken, as that is when we know which ones have to be streamed together. `channel_allocator` does this while holding the
msdr's stream lock:

```mermaid
flowchart TD
    req([single channel, or pipe]) --> pick{enough free channels?}
    pick -- no --> used[CHANNEL_IN_USE /<br/>INSUFFICIENT_*]
    pick -- yes --> lo{"shares an LO with a<br/>channel in use? (b200)"}
    lo -- yes --> shared[SHARED_LO_IN_USE]
    lo -- no --> three{"3 channels in total? (b200)"}
    three -- no --> mcr
    three -- yes --> partner{can the 4th join<br/>our stream?}
    partner -- no --> layout[UNSUPPORTED_CHANNEL_LAYOUT]
    partner -- yes --> dead[use it as a DEAD channel] --> mcr{"2 channels in a direction, with a<br/>master clock over 30.72 MHz? (b200)"}
    mcr -- yes --> badmcr[INVALID_MCR]
    mcr -- no --> make[create one stream per direction]
    make -- "driver exception" --> fail[STREAM_FAILURE]
    make --> lease[["channel_lease<br/>owns streams and msdr_control,<br/>marks channels SINGLE / PIPE / DEAD"]]
    lease -- "last channel or pipe dropped" --> free[streams closed, channels FREE]
```

A channel taken on its own is given its stream. Channels of a pipe aren't, which is why only the pipe can stream them.

## GPIO

Pins belong to an SDR and not to its channels, so there is a single `gpio_bank` per `msdr`. It knows who has which pin. Each
time channels are taken they get a new `msdr_control`, whose session ends when they are closed.

```mermaid
flowchart LR
    ch["channel, or pipe"] --> ctl[msdr_control] --> ses[gpio_session]
    ctl -. "get_gpio / get_gpio_group" .-> pin["gpio_pin / gpio_group"] --> claim[gpio_claim] --> ses
    ses --> bank[("gpio_bank<br/>one per SDR: lock, pins in use")]
    msdr[msdr] --> bank --> drv["i_gpio<br/>uhd_gpio / virtual_gpio"]
```

What happens to a pin, which always is an input while no one has it:

```mermaid
stateDiagram-v2
    [*] --> Free
    Free --> Input: get_gpio
    Input --> Output: set_output
    Output --> Input: set_input
    Input --> Free: pointer dropped, or channel closed
    Output --> Free: same, turned into an input first
```

The bank's lock is held during all calls to the driver: UHD reads the pins, changes some, and writes all of them back, so two
threads would undo each other's changes even on different pins. When a channel is closed it is taken while holding the
stream lock, never the other way around. An SDR that is released lets go of the driver, so a pin that someone forgot about
doesn't keep the device open.

## Threads and locks

```mermaid
flowchart LR
    subgraph user [User threads]
        api[init / find / get_* / open_pipe]
        io[send / receive]
    end
    subgraph mon [Monitoring thread]
        tick[every MONITOR_THREAD_SLEEP_TIME] --> snap[copy connected_sdrs] --> hc[health_check] -- failed --> invd[invalidate]
    end
    api -- "lock" --> sdrs[(connected_sdrs,<br/>uhd initialized_devices)]
    snap -- "lock, released before health_check" --> sdrs
    invd -- atomic --> valid[(channel valid flag)]
    io -. "is_valid(), atomic" .-> valid
```

- A single channel isn't thread safe by itself: one thread per channel at a time. `recv_async_message` is the exception,
  and may be called while another thread is sending.
- Taking and releasing channels holds the msdr's stream lock. Releasing doesn't need `device_manager::lock`.
- GPIO pins, groups and controls are thread safe, and don't wait for streaming.
- An invalidated SDR stays invalid. Reconnecting isn't implemented (`RECONNECTION_THREAD_SLEEP_TIME` is unused).
- The python bindings release the GIL in all blocking calls.

## Virtual sockets

Nothing blocks for longer than the metadata's `timeout` (`DEFAULT_TIMEOUT` of the config if it has none), which counts from
the start time if there is one.

```mermaid
stateDiagram-v2
    state "tx (client)" as tx {
        [*] --> Disconnected
        Disconnected --> Connected: constructor (tries for 0.1 s), or send()
        Connected --> Disconnected: send failed
    }
    state "rx (server)" as rx {
        [*] --> Listening: constructor binds
        Listening --> Serving: receive() accepts a client (tcp)
        Serving --> Listening: client is gone, its partial sample is dropped
    }
```

## Terminal UI

`mantis-tui` uses `engine/` (streaming, also used by the desktop app), the public API, and a few internal utilities such as
`config_io.h` and `prints.h`. The UI thread never waits for a device.

```mermaid
flowchart LR
    subgraph ui [UI thread, main.cpp]
        app[app]
    end
    subgraph background [background threads]
        scan["scan()"]
        check["check_dpdk(), dpdk.cpp"]
        stream["stream::run()"]
        stderr[stderr_capture]
    end
    app -- "start_scan / finish_scan" --> scan
    app -- "start / request_stop / get_stats" --> stream
    app -- "DPDK page" --> check
    check --> script[configure_dpdk.sh --list]
    app --> settings[settings.cpp] --> json[("config file")]
    settings -- apply_config --> config["config:: variables"]
    scan -- config_lock --> config
    stream -- "config_lock, while opening and closing" --> config
    scan --> api[mantis API]
    stream --> api
    stream <--> file[("user file")]
    drivers[driver output] --> stderr --> log[message_log] --> app
    api -- set_print_handler --> log
```

States of an `engine::stream`. A failure at any point leads to `IDLE`, with the reason in `stream_stats::error`.

```mermaid
stateDiagram-v2
    [*] --> IDLE
    IDLE --> STARTING: start()
    STARTING --> RUNNING: device opened and configured
    RUNNING --> IDLE: all directions done (end of file, size limit)
    STARTING --> STOPPING: request_stop()
    RUNNING --> STOPPING: request_stop()
    STOPPING --> IDLE: device closed
```

## Desktop app

A mission is a saved `stream_options`: an SDR, and what to receive and/or transmit as a single pipe. `engine/missions.*` has no
Qt in it. `mantis-app` only draws what the `mission_manager` tells it.

```mermaid
flowchart LR
    subgraph qt [UI thread, app/]
        window[main_window] --> dialogs[mission_dialog<br/>sdr_dialog]
        timer["timer, every 100 ms"] --> window
    end
    subgraph engine [engine/, without Qt]
        manager[mission_manager] --> s1[stream] & s2[stream]
        s1 & s2 --> sdr["open_sdr<br/>counts its users"]
    end
    dialogs -- "set_mission / set_sdr" --> manager
    window -- "start / stop / get_stats" --> manager
    manager --> json[("missions.json")]
    sdr -- "first user: init<br/>last user: release" --> api[mantis API]
    s1 & s2 -- "a pipe each" --> api
```

What happens when a mission is started:

```mermaid
flowchart TD
    go([start]) --> own{uses a channel or file<br/>of a running mission?}
    own -- yes --> refuse[not started, says which one]
    own -- no --> thread[thread of the stream]
    thread --> open{SDR already open?}
    open -- no --> init["mantis::init"] --> pipe
    open -- yes --> pipe["open_pipe<br/>channel_allocator has the final say, i.e. shared LO"]
    pipe -- error --> failed[failed, others keep running]
    pipe --> both["rx on this thread, tx on another"]
    both -- "both done, stopped, or either failed" --> close["close the pipe, then the SDR if no one else uses it"]
```

All missions are in one process, which is enough for virtual SDRs. With real ones a crash of a driver would end all of them, so
a process per SDR was suggested for then. The interface of `mission_manager` doesn't have to change for it.
