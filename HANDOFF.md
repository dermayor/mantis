# Handoff

Where the work stands as of 2027-01-01, for whoever continues it. Temporary: delete it once this is merged. The rules for
working on the code are in `CLAUDE.md`, all changes in `OVERNIGHT_CHANGELOG.md`, and postponed ideas in `FUTURE_CHANGES.md`.

## State

- Everything is in [PR 40](https://github.com/dermayor/mantis/pull/40), from `overnight-work` into `v0.1.0`. All checks pass,
  and merging it is up to the owner.
- Work continues in `/home/mayord/projects/mantis`, a clone of the GitHub repository, on the branch `overnight-work`.
- `/home/mayord/projects/mantis-overnight` is where it was done before, and is only kept as a backup. The local branches and
  worktrees below are in there. `overnight-work` has all of them.
- Done: bug fixes, docs and diagrams, CI, `mantis-tui`, macOS (Apple Silicon) port, `scripts/install_local.sh`, multi channel
  pipes, and a fake USRP for tests.
- DPDK support is on the local branch `dpdk-support`, on top of `overnight-review`. See the end of
  `OVERNIGHT_CHANGELOG.md`.
- Speed and build time fixes are on the local branch `performance`, on top of `dpdk-support`. Same place in the changelog.
- GPIO is on the local branch `gpio`, on top of `performance`, in the worktree `.worktrees/gpio`. Same place in the changelog.
  Its first try on a radio: open a channel, take a pin, and measure it. Check that it's an input again after closing.
- `mantis-app` is on the local branch `app`, on top of `performance`, in the worktree `.worktrees/app`. The branch `gpio` is
  merged into it, so it has everything.

## What was and wasn't tested

- Passing on Linux: 82 tests without UHD, 108 with UHD 4.6, 110 with DPDK as well. Also clang, ASan/UBSan and TSan. ASan needs
  `ASAN_OPTIONS=verify_asan_link_order=0` for `uhd_binaries`, as the test preloads the fake USRP.
- The branch `app`, with `gpio` merged in: 116 without UHD, 146 with UHD 4.6. Also clang, ASan/UBSan and TSan.
- DPDK was run in a virtual machine up to where a radio would have to answer.
- Passing on an M1 Mac (macOS 27.2) without UHD: all 76 tests of `overnight-review`. UHD and
  `scripts/install_local.sh` weren't tried on it.
- Passing in the CI on GitHub: Linux without UHD, with UHD, and with DPDK, and macOS without UHD and with UHD 4.11 (136 tests).
- **Never run**: a real radio, and `mantis-app` on a real desktop, unless the owner did.
- The fake USRP only has the restrictions we found in the source of UHD. Passing on it doesn't prove that a radio works.
- Without a test: releasing the GIL when taking channels in python, and the TUI waiting for all channels to finish sending.

## Decisions by the owner

- B200 series: more than one channel of the same direction always goes through a pipe. 1 tx + 1 rx may be used separately.
- Never re-initialize an SDR to change its channels, as that would kill streams that are in use.
- The shared LO within a pipe, and changes of the master clock, are up to the user. Document them, don't block them.
- UHD can't run exactly 3 channels of a B210, so mantis turns on the 4th. It's marked as dead in the pipe and the TUI.
- The TUI stays quick and minimal.
- `mantis-app`: Qt, Linux only and virtual SDRs only for now. Missions stop when it is closed, and can't run other programs yet.
  How much is written is up to the user, there is only an optional limit when receiving.
- `scripts/install_local.sh` is separate, the existing install scripts weren't to be reworked.

## Next

1. Merge PR 40, once the owner wants to. Delete this file then.
2. Try `scripts/install_local.sh` on the Mac. The guide is in the README.
3. With a radio: `multi_channel_check` (needs `-DCOMPILE_EXAMPLES=ON`). It only receives, unless given `--tx`, which sends
   zeros. To look out for on a B210: whether opening another channel disturbs one that is streaming.
4. DPDK with a networked USRP and a 10 GbE card: whether it streams, and whether `uses_dpdk` can be trusted.
5. Later: pipes across several SDRs, and the mantis socket. For the socket, starting with information only was suggested,
   but nothing was decided.

Found while adding DPDK, and left: UHD calls the X410/X440 `x4xx`, but `uhd_device_finder::builders` only has `x400`. They are
opened as an unknown device, with a single tx and rx channel. The fix has to consider the master clock rates of the X440.

Known and left, as they need a radio: a one-shot receive that times out leaves its stream command pending, and `one_packet`
leaves the rest of the samples behind.

## Testing with UHD

UHD isn't installed on this machine, so it was built in a container. From the root of the repository:

```bash
docker build -t mantis-uhd-dev - <<'EOF'
FROM ubuntu:24.04
RUN apt-get update && DEBIAN_FRONTEND=noninteractive apt-get install -y --no-install-recommends build-essential cmake git \
    ca-certificates python3-dev python3-pybind11 pybind11-dev libboost-program-options-dev libboost-dev \
    nlohmann-json3-dev catch2 libuhd-dev
EOF
```

```bash
docker run --rm -v "$PWD":/src:ro mantis-uhd-dev bash -c 'cmake -S /src -B /b -DPYTHON=ON -DCOMPILE_EXAMPLES=ON -DMANTIS_TESTS=ON -DMANTIS_TUI=ON && cmake --build /b -j8 && ctest --test-dir /b -j4 --output-on-failure'
```

For clang, add `clang libc++-dev libc++abi-dev` to the packages and set `CC=clang CXX=clang++`. For TSan in a container, add
`--security-opt seccomp=unconfined` and use `setarch -R`.
