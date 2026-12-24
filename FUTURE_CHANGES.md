# Future changes

Things we decided to do later, and what is known about them so far.

## Pipes that span several SDRs

A pipe takes all of its channels from a single SDR. It should be able to take them from several, i.e. 4 aligned rx channels
from two B210s.

- The SDRs must share a clock and a PPS (`clock_source` / `time_source`), otherwise their samples drift apart. Opening such
  a pipe should fail if they don't.
- Their times have to be set on the same PPS edge, and streaming has to start at a time in the future.
- UHD can treat several devices of the same kind as one (`addr0=...,addr1=...`), but not all of them support it. The
  alternative is a streamer per SDR, aligned by mantis using timestamps.
- `pipe_init_params` has a single `source_params`, so the API has to change.

Until then several SDRs can be used at the same time, each using its own channels or pipe, but they aren't aligned.

## Mantis socket: one mantis per computer

A single mantis instance per computer, which other programs connect to through a local socket. It would tell:

- which SDRs are connected,
- which process uses which of their channels,
- whatever else those processes choose to share, i.e. their frequency, rate and gain, or a status of their own.

What is known so far:

- Today every process has its own `device_manager`, which only knows about the SDRs and channels of that process. `find`
  doesn't list an SDR that is used by someone else, and nothing says who has it.
- `get_channel_usage` and `channel_usage` already describe the state of the ports. What's missing is who uses them (process
  id and name), and sharing it between processes.
- The channels of a process that crashed must become free. A closed connection is enough to notice that.
- A unix domain socket works on Linux and macOS, and its file permissions decide who may connect.
- The TUI could show the SDRs of all processes, instead of only its own.

To decide:

- **Information only, or also samples?** If processes only report what they use, each still opens its own SDRs, and little has
  to change. If the instance owns the SDRs, several processes could share one (i.e. one receives and another transmits on
  the same B210), but all samples have to pass through it. Starting with information only doesn't rule out the other.
- Who runs it: a service that is always there, or the first process that uses mantis. In the latter case another one has to
  take over when it exits.
- What happens without it. Mantis should probably keep working as it does now.
- What processes may share: fixed fields, or anything (i.e. json).
