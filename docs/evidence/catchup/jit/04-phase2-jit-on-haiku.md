<!-- Copyright (c) 2026 Amazon.com and Affiliates. -->
<!-- SPDX-License-Identifier: CC-BY-4.0 -->

# Step 5 (#47) Phase 2: end-to-end Wasm traps + LibJS JIT on Haiku arm64

Box: lbcu-jit-2 = i-0dd1780f02b720715 (c9g.8xlarge, us-east-2), launched from
warm AMI #2 `ami-0a72b4fcbd80342e6` (core M2 of `catchup/2026.51.1`, fffeebe).
Haiku R1~beta6+development hrev59996, rustc 1.101.0-nightly (2026-10-12).
Tree: `/boot/home/lb` at upstream `e73588885f` (tag 2026.51.1), core's
`ladybird-haiku.patch` + this group's `ladybird-wasm-haiku.patch` already
applied in the AMI. Build dir: `/boot/home/lb/build-core`.

## Done-when #1 — Wasm OOB read and i32.div_s by zero trap, not crash

`bin/wasm` and `bin/js` built in build-core (`ninja wasm js`, rc=0). The port's
`recipe/scripts/check-wasm-jit.sh` run against the build dir:

```
PASS [wasm-oob-read]: Execution trapped: Memory access out of bounds
PASS [wasm-div-s-zero]: Execution trapped: integer divide by zero
PASS [js-jit-smoke]: JIT-default and LIBJS_JIT=off both return 1299200000
check-wasm-jit: all checks passed   (rc=0)
```

The OOB load (i32.const 0x7fffffff; i32.load) faults into the 8 GiB guard
reservation and the SIGSEGV/SIGBUS handler turns it into a Wasm trap via the
Haiku `uc_mcontext.elr` arm in `ladybird-wasm-haiku.patch`; the process exits
normally. `i32.div_s` by zero is a software check in the interpreter and traps
the same everywhere. Both print "Execution trapped:" and exit 0, not a signal.

## Done-when #2 — JS JIT state: ON, works end-to-end on Haiku arm64

`ENABLE_JS_JIT` defaults OFF in the shipped headless build (core's
`configure-ladybird.sh` sets only `-DENABLE_QT_UI=OFF`; build-core came out
`ENABLE_JS_JIT:BOOL=OFF`). The issue asks to *try* `ENABLE_JS_JIT=ON` and ship
off only if it fails on Haiku. It does not fail:

1. `cmake -DENABLE_JS_JIT=ON . && ninja js` — rc=0. The LibJS Rust crate
   rebuilt with the `jit` feature (pulls in `libjs_jit`), `bin/js` relinked
   clean (15.9 MB JIT-off -> 19.4 MB JIT-on). So the JIT glue in
   `Libraries/LibJS/Rust/src/jit/` (the *enabled* variant, not just the
   standalone crate Phase 1 tested) compiles and links for
   `aarch64-unknown-haiku`.

2. `LIBJS_JIT=help ./bin/js` lists the real JIT option set ("on — Compile hot
   functions (the default)", off, threshold, dump-asm, hint-stats, ...), i.e.
   the runtime recognises this as a JIT build, not the disabled stub.

3. Tier-up actually happens on Haiku arm64. `LIBJS_JIT=sync,dump-asm` on the
   hot loop emits native aarch64 for the compiled function:

   ```
       000000  sub x21, sp, #0x240
       000004  ldr x16, [x19, #0xd8]
       00000c  b.hi 0x12c
       000010  stp x29, x30, [sp, #-0x10]!
       00001c  sub sp, sp, #0x220
       ...                               (360 instruction lines)
   ```

   `LIBJS_JIT=log-exits` shows the JIT compiling, running and managing that
   code:
   ```
   JIT exit: <anonymous> (/tmp/hot.js:2:5) pc 132 NoFeedback, code 0xf9000a0070/0
   JIT discard: <anonymous> (/tmp/hot.js:2:5), discard 1
   ```

4. Correctness: JIT-default (tiered up) and `LIBJS_JIT=off` (interpreter) both
   return `1299200000`, the expected 32-bit result. No crash in either mode.

This matches Phase 1's crate-level evidence (`libjs_jit` 265/265) and the
Haiku-compatible generic `mprotect` W^X + `__clear_cache` exec-memory path.

### Verdict

**JS JIT: ON — the LibJS optimizing JIT builds, compiles hot functions to
native aarch64, and runs correctly on Haiku arm64.** No patch was needed for
the LibJS JIT itself (only the Wasm engine's fault handler and CPU-feature
check, carried in `ladybird-wasm-haiku.patch`).

The shipped headless build still configures `ENABLE_JS_JIT=OFF` (core's
config default); flipping it ON is a build-config decision in
`recipe/scripts/configure-ladybird.sh` and the state line belongs in
`recipe/README.md` — both outside this group's file ownership. See the report's
"requests for other groups".

## check-wasm-jit.sh hardening

The JS smoke result extraction stripped non-numeric characters from js output,
but js colorizes with ANSI escapes, so the escape's own digits merged into the
number (reported `35112992000000` for the real `1299200000`). It still passed
because both runs were polluted identically, but the value was meaningless.
Fixed: strip ANSI (`tr -d '\033' | sed 's/\[[0-9;]*m//g'`), take the last
all-numeric line, and assert the exact expected value `1299200000` so a wrong
answer in either mode now fails. Re-verified: all three checks pass, rc=0.
