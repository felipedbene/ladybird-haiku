<!-- Copyright (c) 2026 Amazon.com and Affiliates. -->
<!-- SPDX-License-Identifier: CC-BY-4.0 -->

# Request to `core`/`release`: `package/build-package.sh` executable list (#45)

`package/build-package.sh` is owned by `core`. The process-model catch-up (#45)
requires two changes to its "— 1. binaries —" copy loop (currently lines 93-94).

## 1. Service binaries were renamed to `ladybird-*`

At `2026.51.1` every service target carries a new `OUTPUT_NAME`
(`Services/*/CMakeLists.txt`), so the built files are no longer `WebContent`,
`Compositor`, etc. The copy loop resolves files by name and will fail with
`missing binary:` on the old names.

| Old name in loop | New built file |
|---|---|
| `WebContent` | `ladybird-render` |
| `Compositor` | `ladybird-gpu` |
| `RequestServer` | `ladybird-net` |
| `ImageDecoder` | `ladybird-image` |
| `WebDriver` | `ladybird-driver` |
| `MediaServer` | `ladybird-media` |

New services (shipped only once the native chrome / media land; see #46, #48):
`ladybird-hub`, `ladybird-audio`, `ladybird-camera`, `ladybird-video`,
`ladybird-webrtc`, `ladybird-probe`. `ladybird-reaper` (ProcessReaper) is
Apple-only and must NOT be listed for Haiku.

## 2. Remove `WebWorker` and `WasmCompiler`

- `WebWorker` was folded into `WebContent` (`Services/WebContent/Worker/`); there
  is no `WebWorker` binary at this pin.
- `WasmCompiler` was removed upstream; there is no `WasmCompiler` binary.
- `cranelift-compiler` is the Wasm/JIT group's call (#47): the epic replaces
  Cranelift with a Rust Wasm engine, so this name likely also goes. Coordinate
  with #47 before keeping or dropping it.

## 3. `headless-shot` — OPEN QUESTION (do not assume)

The loop copies a binary named `headless-shot`, and the `ladybird-headless-shot`
launcher (build-package.sh ~line 168) execs it. At `2026.51.1` there is no
`headless-shot` target; `recipe/scripts/run-build.sh` already notes the
screenshot path moved into WebDriver. The correct target that produces the
render-to-PNG entry must be confirmed on a built `core` tree (candidates:
`ladybird-driver` via a WebDriver screenshot/headless mode, or a headless flag on
the UI binary owned by #48). Resolve before updating the launcher. Verified by
`processes` on-box in Phase 2 once `core` is ready.

## Suggested loop (headless subset; extend for the native chrome)

```sh
# Ladybird is the native front end (UI/Haiku, #48). The rest are the helper
# processes the multi-process engine launches, renamed to ladybird-* upstream
# at 2026.51.1. WebWorker folded into the renderer; WasmCompiler removed.
for b in Ladybird \
         ladybird-render ladybird-gpu ladybird-net ladybird-image ladybird-driver; do
    ...
done
# When the native chrome and media land, add:
#   ladybird-hub ladybird-audio ladybird-camera ladybird-video ladybird-webrtc ladybird-probe
# Resolve the headless render-to-PNG entry before updating ladybird-headless-shot.
```
