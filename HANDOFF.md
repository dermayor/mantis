# Handoff

Where the work stands as of 2026-12-24, for whoever continues it. Temporary: delete it once this is merged. The rules for
working on the code are in `CLAUDE.md`, all changes in `OVERNIGHT_CHANGELOG.md`, and postponed ideas in `FUTURE_CHANGES.md`.

## State

- Everything is committed locally in `/home/mayord/projects/mantis-overnight`, branch `overnight-review`, on top of 71e5761.
  Nothing was pushed, and there is no pull request.
- `/home/mayord/projects/mantis` is the original. It has the owner's own uncommitted changes, so it was left alone. The copy
  started from those changes, so they are also in here.
- Done: bug fixes, docs and diagrams, CI, `mantis-tui`, macOS (Apple Silicon) port, `scripts/install_local.sh`, multi channel
  pipes, and a fake USRP for tests.

## What was and wasn't tested

- Passing on Linux: 76 tests without UHD, 90 with UHD 4.6. Also clang, ASan/UBSan and TSan.
- Passing on an M1 Mac (macOS 27.2) without UHD: all 76 tests. UHD and `scripts/install_local.sh` weren't tried on it.
- **Never run**: a real radio, and CI on GitHub (the workflows only exist locally).
- The fake USRP only has the restrictions we found in the source of UHD. Passing on it doesn't prove that a radio works.
- Without a test: releasing the GIL when taking channels in python, and the TUI waiting for all channels to finish sending.

## Decisions by the owner

- B200 series: more than one channel of the same direction always goes through a pipe. 1 tx + 1 rx may be used separately.
- Never re-initialize an SDR to change its channels, as that would kill streams that are in use.
- The shared LO within a pipe, and changes of the master clock, are up to the user. Document them, don't block them.
- UHD can't run exactly 3 channels of a B210, so mantis turns on the 4th. It's marked as dead in the pipe and the TUI.
- The TUI stays quick and minimal.
- `scripts/install_local.sh` is separate, the existing install scripts weren't to be reworked.

## Next

1. Push and open a PR, once the owner asks for it. The project will probably move back to GitHub first. That is also the
   first real run of CI.
2. Try `scripts/install_local.sh` on the Mac. The guide is in the README.
3. With a radio: `multi_channel_check` (needs `-DCOMPILE_EXAMPLES=ON`). It only receives, unless given `--tx`, which sends
   zeros. To look out for on a B210: whether opening another channel disturbs one that is streaming.
4. Later: pipes across several SDRs, and the mantis socket. For the socket, starting with information only was suggested,
   but nothing was decided.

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
