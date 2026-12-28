# Blood 0.0.25

Verified 2026-12-27 on Ubuntu 26.04.1 x86-64, Clang 21.1.8. The [official release](https://github.com/anomalyco/blood/releases/tag/v0.0.25) reports store vintage #e480e909. package.blood pins 0.0.25. The Linux x86_64 archive (140098080 bytes) matched the published SHA-256. Keep blood and std-store together.

## Installation

A standard installation needs Blood and Clang on PATH and the development packages listed in [README.md](README.md#build-and-run). The optional tools/env.sh script also detects user-local installations under ~/.local/opt/kairo-0.0.25.

To install Blood on Linux x86-64-v3, run these commands from the repository root. They unpack the compiler outside the project. Stop if the checksum check fails.

```sh
dest="$HOME/.local/opt/kairo-0.0.25/blood"
mkdir -p "$dest"
curl -fL https://github.com/anomalyco/blood/releases/download/v0.0.25/blood-0.0.25-linux-x86_64.tar.gz -o "$dest/blood.tar.gz"
echo "0c5e90877eda2a174500dbe02f37b35b0c5e771a7e60919b3eb42cb517fd7e84  $dest/blood.tar.gz" | sha256sum -c - && tar xzf "$dest/blood.tar.gz" -C "$dest"
. tools/env.sh
blood --version
make probe
make test
make smoke
```

## Verified observations

* probes/hello.blood compiled with blood build kairo.probe.main and exited zero. The engine built with both --dev and --release. The first 14 tests passed with the native and VM engines. The Mesa sandbox at tick 90 matched the pre-migration image byte for byte. NVIDIA passed pixel checks with small rasterization differences.
* The package scanner refuses symlinks even in an ignored build/deps subdirectory. Move unpacked compiler and distribution packages outside the source root. The error identified the symlink to clang++-21. No upstream defect identified.
* The native compilation step could not locate X11/Xutil.h with C_INCLUDE_PATH alone. On the original test server BLOOD_CC points to a local wrapper invoking clang-21 with -I and -L paths to extracted Ubuntu development files. Standard system installations should use normal Clang discovery.
* [FFI](https://github.com/anomalyco/blood/blob/v0.0.25/docs/guide/ffi.md) works with an extern service, explicit symbol grants and platform Link. Native.upload takes three synchronous borrowed slices and passes three pointer and size_t pairs. The bridge never retains Blood addresses. Full rendering and pixel tests exercise this ABI.
* [Language skill](https://github.com/anomalyco/blood/blob/v0.0.25/skills/blood/SKILL.md), [guide](https://github.com/anomalyco/blood/tree/v0.0.25/docs/guide), std/math.blood, std/vec.blood, pkg/pty and examples/c-host informed the implementation. Parameters borrow by default. Exclusive parameters and call sites use mut. Owned storage moves. Copies of larger value types warrant review with blood lint. Effects use needs, fails and root provide. The renderer stays on one thread. PoolTasks and deterministic VM scheduling have different semantics.
* The VM test engine has a step budget. A test that exceeds it reports `the VM stopped without a verdict (trap 7)`, while the native engine passes. This test alone in a new package passes with 1,000,000 iterations and stops with 10,000,000. Split long tests instead of shortening them.

  ```blood
  test "loop" {
      let n: u64 = 0
      for i in 0..10000000 { n += i }
      assert n > 0
  }
  ```
* The initial temporary C++ translator was removed after genuine Blood verification. No current build uses it.
