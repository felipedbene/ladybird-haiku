# Keeping the Haiku port current with upstream Ladybird

Upstream Ladybird ships a tagged alpha roughly weekly. The gap that this
catch-up closed (pin `90998c5d` → tag `2026.51.1`, ~15k commits) must not build
up again. This document describes the automation that watches upstream, the
policy for moving the pin, and the two structural changes that keep the patch
stack cheap to maintain.

## The automation

Two files, both owned by the release work group:

- `.github/workflows/upstream-apply-check.yml` — the scheduled job.
- `.github/scripts/upstream-apply-check.sh` — the apply-check logic (also
  runnable by hand, see below).

### What it does, each run

1. Resolves the newest upstream release tag
   (`gh api repos/LadybirdBrowser/ladybird/releases/latest`, falling back to the
   newest tag if no release is published). A manual run can override the tag.
2. Shallow-fetches upstream at that tag (`--filter=blob:none --depth 1`).
3. Reads the patch stack **in the order `recipe/scripts/run-wall-build.sh`
   applies it** (parsed from `phase_lbpatch`), and applies the patches
   cumulatively into the upstream tree with `git apply --check` — a patch that
   applies is committed to the tree so the next patch is checked against the
   state it really expects. If the script cannot be parsed, a hard-coded
   fallback order is used (`ladybird-haiku.patch`, `ladybird-services-haiku.patch`,
   `ladybird-wasm-haiku.patch`, `ladybird-audio-haiku.patch`,
   `ladybird-haiku-ui.patch`); missing files are skipped, never failed.
4. Writes a **per-patch, per-file apply/fail table** to the run's job summary.
5. When any patch fails, opens or refreshes **one** tracking issue labelled
   `catch-up` (title *"Upstream apply-check: Haiku patch stack needs
   rebasing"*). When the stack applies cleanly again, that issue is closed.

Permissions are least-privilege: `contents: read`, `issues: write`. The only
credential is the run's `GITHUB_TOKEN`.

### Scheduling constraint (read before expecting the cron to fire)

GitHub Actions only runs `schedule` triggers from the workflow file **on the
default branch**. While this port keeps `main` on the shipped revision and does
catch-up work on an integration branch (e.g. `catchup/2026.51.1`), the daily
cron does **not** fire until the workflow is merged to `main`. Until then, run
it on demand from the **Actions** tab (*Run workflow* → pick the integration
branch), or merge the workflow to `main` early — it is read-only against the
port and only writes a `catch-up` issue, so landing it ahead of the rest of the
catch-up is safe. The `port_ref` input controls which branch's patch stack is
checked (default `catchup/2026.51.1`).

### Reading the report

The job summary (and the tracking-issue body) has one section per patch:

| What you see | Meaning |
|---|---|
| `### <patch>` with a file table | Each file's `git apply --check` result against the cumulative tree. |
| ✅ on a file | That file's hunks still apply. |
| ❌ `patch failed: <file>:<line>` | A hunk no longer applies there; the file moved under it upstream. |
| ❌ `No such file or directory` | Upstream deleted or renamed the file the patch targets (a rewrite, not a rebase). |
| `**Result: ✅/❌**` per patch | Whole-patch verdict; ❌ means later patches are checked without it applied. |
| `**Overall**` line | FAIL names every patch needing a rebase. |

A `No such file` failure is a louder signal than a `patch failed`: it means the
area was rewritten upstream (for `2026.51.1`, LibWasm moved to a Rust engine and
the old `BytecodeInterpreter.cpp` is gone), so that patch needs a port, not a
rebase. See `docs/evidence/catchup/automation/` for a captured run against
`2026.51.1`.

### Running it by hand

```sh
# Upstream checkout at the target tag (throwaway — the script mutates it):
git clone --filter=blob:none --no-checkout --depth 1 --branch 2026.51.1 \
  https://github.com/LadybirdBrowser/ladybird.git /tmp/lb-upstream
git -C /tmp/lb-upstream checkout 2026.51.1

# From the port checkout:
PORT_DIR="$PWD" UPSTREAM_DIR=/tmp/lb-upstream UPSTREAM_TAG=2026.51.1 \
  .github/scripts/upstream-apply-check.sh         # report → stdout
```

Exit status is `0` when every present patch applies, `1` when any fails, `2` on
a usage error.

## Pin-bump policy (proposal)

Goal: never fall more than one upstream feature-window behind, so a rebase is
always small enough to do by eye.

- **Bump on every upstream release tag** whose apply-check is green (the stack
  applies with at most a trivial offset). These cost only a pin edit and a
  rebuild.
- **At least every two weeks**, bump to the newest tag even if a patch needs a
  rebase — do the rebase then, while the delta is one or two releases, rather
  than letting it compound. Two weeks is ~2–3 upstream releases; beyond that the
  per-area patches below start colliding with each other's moved context.
- **Hold the pin** only for a tag the apply-check shows rewrote an area the port
  depends on (a `No such file` failure). File the port work as its own issue,
  land it, then bump — do not sit on an un-bumped pin waiting for unrelated
  work.
- The pin lives in `recipe/scripts/run-lb-clone.sh` (the upstream SHA the port
  clones). Record the tag it corresponds to in the commit that bumps it.

## Proposal: split `ladybird-haiku.patch` per area

`recipe/patches/ladybird-haiku.patch` is one 23 KB patch spanning 13 files
across four unrelated concerns. When it fails to apply, the report names the
file but not the owner, and a conflict in one concern blocks the rest. Splitting
it into per-area patches makes a failing hunk name its work group and lets each
area rebase independently. **Core owns this patch — do not split it here; this
is the proposed cut list.** The apply order in `run-wall-build.sh` would list
them in the sequence below (platform first, since the others build on its CMake
changes).

| Proposed patch | Files from today's `ladybird-haiku.patch` | Owner |
|---|---|---|
| `ladybird-platform-haiku.patch` | `AK/ThreadID.cpp`, `Libraries/LibCore/Environment.cpp`, `Libraries/LibCore/LocalServer.cpp`, `CMakeLists.txt` (Haiku detection), `Meta/CMake/cmake_options.cmake`, `Meta/CMake/compile_options.cmake` | `wg:platform` |
| `ladybird-wasm-haiku.patch` | `Libraries/LibWasm/AbstractMachine/BytecodeInterpreter.cpp`, `Libraries/LibWasm/CMakeLists.txt`, `Libraries/LibJS/CMakeLists.txt`, `Meta/CMake/rust_crate.cmake`, `Meta/CMake/sync_rust_ffi_header.cmake` | `wg:platform` (#47) |
| `ladybird-compositing-haiku.patch` | `Libraries/LibCompositing/CMakeLists.txt`, the ANGLE-shim branch of `Meta/CMake/check_for_dependencies.cmake` | `wg:chrome` / compositing |

The already-separate patches (`ladybird-services-haiku.patch` if/when it lands,
`ladybird-audio-haiku.patch`, `ladybird-haiku-ui.patch`, `ladybird-622.patch`)
are unaffected. The fallback order in the workflow script already anticipates
the `-wasm-` and `-services-` names; add the real names to `run-wall-build.sh`
when the split lands and the parser picks them up automatically.

## Changes to send upstream (shrink the stack)

Every hunk that lands upstream is one fewer hunk to rebase every release. These
are the parts of the Haiku stack that are **platform-generic improvements**, not
DeBeOS-specific chrome, and are good candidates for an upstream PR. Each row is
the file and why it is safe to upstream.

| File / change | Rationale |
|---|---|
| `AK/ThreadID.cpp` — add an `AK_OS_HAIKU` branch returning `find_thread(nullptr)` | Haiku has no `gettid()`; the generic `else` returned `0`, so every thread id was invalid and `IPC::Connection`'s owner-thread `VERIFY` always failed. A self-contained platform branch next to the existing FreeBSD one. **Start here — smallest, highest-value.** |
| `Libraries/LibCore/Environment.cpp` — exclude Haiku from the `secure_getenv` path | Haiku's libc has no `secure_getenv`; the fix just adds `&& !defined(AK_OS_HAIKU)` to the existing guard that already excludes Android/Windows/generic BSD. One-line, same shape as upstream's existing exclusions. |
| `Libraries/LibCore/LocalServer.cpp` — add `#include <sys/ioctl.h>` | `FIONREAD` needs the explicit include on Haiku; other platforms pull it transitively. A portable include addition that is harmless everywhere. |
| `Libraries/LibCompositing/CMakeLists.txt` — `add_dependencies(LibCompositing generate_GLFunctions.cpp)` | Not Haiku-specific: any Compositor-less build (`ninja WebContent WebDriver`, the headless render path) fails with `LibCompositing/WebGL/GLFunctions.h: No such file or directory` because the generator edge only exists through the Compositor service. This is a genuine upstream build bug. |
| `Meta/CMake/compile_options.cmake` — Haiku platform block (`link_libraries(bsd network)`, `-femulated-tls`, Haiku ET_DYN PIE handling) | Proper Haiku platform support belongs upstream alongside the other per-OS blocks. **Caveat:** the `CMAKE_*_COMPILE_OPTIONS_PIE` override is a DeBeOS-local workaround (DeBeOS #715/#727) that belongs in Haiku's own `Platform/Haiku.cmake`, not in Ladybird — upstream only the `bsd/network` link and emulated-TLS lines, and drop the PIE override once the toolchain carries DeBeOS #727. |

Changes that are **not** upstream candidates (keep as port patches): the
no-device ANGLE/GLES shim in `check_for_dependencies.cmake`, the `UI/Haiku`
native chrome, the `BSoundPlayer` audio backend, and the `#622` damage
refinement — all DeBeOS-platform-specific.

Track progress by opening an upstream PR per row and linking it back to #50.
When a change lands upstream, delete its hunk from the port patch in the same
pin-bump that moves past the release containing it.
