#!/bin/sh
# check-wasm-jit.sh -- replacement for the retired Cranelift gates
# (phase_craneliftcheck / phase_wasmjit).
#
# Upstream bc27e72565 removed the C++ Cranelift JIT. LibWasm is now a Rust
# engine whose memory32 traps are produced by a SIGSEGV/SIGBUS fault handler
# turning guard-region faults into Wasm traps (the interpreter relies on this,
# not only the optimizing JIT). This script proves, on a built tree, that:
#   1. a Wasm out-of-bounds memory read returns a trap, not a crash;
#   2. a Wasm i32.div_s by zero returns a trap, not a crash;
#   3. the LibJS path runs a hot loop to the same answer with the JIT on and
#      off (a JS JIT smoke test that also proves it does not crash).
#
# A "trap" means bin/wasm prints "Execution trapped:" AND exits normally. The
# tool deliberately returns 0 on a Wasm trap, so a crash is told apart by the
# process being killed by a signal (exit code > 128) or printing no trap line.
#
# Usage: check-wasm-jit.sh <build-dir>
#   <build-dir> holds bin/wasm and bin/js (e.g. /boot/home/lb/build-wall).
# Exit 0 if all checks pass, non-zero on the first failure.

set -eu
export PATH=/boot/system/bin:$PATH

BUILD="${1:?usage: check-wasm-jit.sh <build-dir>}"
WASM="$BUILD/bin/wasm"
JS="$BUILD/bin/js"
WORK="$(mktemp -d "${TMPDIR:-/tmp}/wasmjit.XXXXXX")"
trap 'rm -rf "$WORK"' EXIT

test -x "$WASM" || { echo "FAIL: $WASM not found or not executable" >&2; exit 1; }
test -x "$JS"   || { echo "FAIL: $JS not found or not executable" >&2; exit 1; }

# -- Emit the two probe modules -------------------------------------------
# Hand-rolled minimal WebAssembly binaries (text form shown per module), so the
# check depends on no .wat assembler and no BUILD_TESTING fixtures. Written by a
# small Python encoder; python3 is in the DeBeOS repo.
python3 - "$WORK" <<'PY'
import struct, sys, os
out = sys.argv[1]

def u(n):                       # unsigned LEB128
    b = bytearray()
    while True:
        x = n & 0x7f; n >>= 7
        b.append(x | (0x80 if n else 0))
        if not n:
            return bytes(b)

def s(n):                       # signed LEB128
    b = bytearray(); more = True
    while more:
        x = n & 0x7f; n >>= 7
        if (n == 0 and not (x & 0x40)) or (n == -1 and (x & 0x40)):
            more = False
        else:
            x |= 0x80
        b.append(x)
    return bytes(b)

def sec(i, body): return bytes([i]) + u(len(body)) + body
def vec(items):   return u(len(items)) + b"".join(items)

HEADER = b"\x00asm" + struct.pack("<I", 1)
# Shared: one type () -> i32 (index 0), one function of that type, exported "run".
typesec = sec(1, vec([b"\x60" + u(0) + u(1) + b"\x7f"]))   # func: 0 params, 1 result i32
funcsec = sec(3, vec([u(0)]))                              # function 0 has type 0
expname = b"run"
expsec  = sec(7, vec([u(len(expname)) + expname + b"\x00" + u(0)]))  # export kind 0=func, index 0

# oob.wasm: (memory min=1); i32.const 0x7fffffff; i32.load align=2 off=0; end  -> OOB read
memsec   = sec(5, vec([b"\x00" + u(1)]))                   # 1 memory, limits flag 0, min 1 page
oob_code = b"\x41" + s(0x7fffffff) + b"\x28" + u(2) + u(0) + b"\x0b"
oob_func = u(0) + oob_code                                 # 0 local groups
oob_cs   = sec(10, vec([u(len(oob_func)) + oob_func]))
open(os.path.join(out, "oob.wasm"), "wb").write(
    HEADER + typesec + funcsec + memsec + expsec + oob_cs)

# div0.wasm: i32.const 1; i32.const 0; i32.div_s; end  -> integer divide by zero trap
div_code = b"\x41" + s(1) + b"\x41" + s(0) + b"\x6d" + b"\x0b"
div_func = u(0) + div_code
div_cs   = sec(10, vec([u(len(div_func)) + div_func]))
open(os.path.join(out, "div0.wasm"), "wb").write(
    HEADER + typesec + funcsec + expsec + div_cs)
PY

# -- Helper: assert a Wasm invocation traps (not crashes) -----------------
assert_traps() {
	label="$1"; module="$2"
	set +e
	out="$("$WASM" --execute run "$module" 2>&1)"
	rc=$?
	set -e
	if [ "$rc" -gt 128 ]; then
		echo "FAIL [$label]: wasm was killed by signal $((rc-128)) (crash, not a trap)" >&2
		echo "---- output ----" >&2; printf '%s\n' "$out" >&2
		exit 1
	fi
	if ! printf '%s' "$out" | grep -q 'Execution trapped:'; then
		echo "FAIL [$label]: no 'Execution trapped:' line; module did not trap" >&2
		echo "---- output (rc=$rc) ----" >&2; printf '%s\n' "$out" >&2
		exit 1
	fi
	echo "PASS [$label]: $(printf '%s' "$out" | grep 'Execution trapped:' | head -1)"
}

assert_traps "wasm-oob-read"   "$WORK/oob.wasm"
assert_traps "wasm-div-s-zero" "$WORK/div0.wasm"

# -- JS JIT smoke test ----------------------------------------------------
# A hot loop runs to a known 32-bit result. With the JIT compiled in
# (ENABLE_JS_JIT=ON) the default run tiers the hot function up to native
# aarch64; LIBJS_JIT=off forces the bytecode interpreter. Both must finish, not
# crash, and produce the same correct answer -- so this one script validates
# the JIT end-to-end on a JIT build and the interpreter on a JIT-off build
# (the shipped headless config), without the check needing to know which it is.
#
#   f(64) = sum_{i=0}^{63}(i*3+7) = 3*2016 + 7*64 = 6496
#   acc   = 6496 * 200000 = 1299200000  (fits int32, so (...|0) keeps it)
EXPECT=1299200000
cat > "$WORK/hot.js" <<'JS'
function f(n){var s=0;for(var i=0;i<n;i++){s=(s+i*3+7)|0;}return s|0;}
var acc=0;for(var k=0;k<200000;k++){acc=(acc+f(64))|0;}
print(acc|0);
JS

# js colorizes its output with ANSI escapes; strip them (ESC then the "[...m"
# remnant) before reading the number, else the escape's own digits merge into
# the result. Then take the last all-numeric line (the print() output).
js_result() {
	printf '%s' "$1" | tr -d '\033' | sed 's/\[[0-9;]*m//g' \
		| grep -E '^-?[0-9]+$' | tail -1
}

set +e
on_out="$("$JS" "$WORK/hot.js" 2>&1)";  on_rc=$?
off_out="$(LIBJS_JIT=off "$JS" "$WORK/hot.js" 2>&1)"; off_rc=$?
set -e

if [ "$on_rc" -ne 0 ]; then
	echo "FAIL [js-jit-smoke]: js (JIT default) exited $on_rc (crash)" >&2
	printf '%s\n' "$on_out" >&2; exit 1
fi
if [ "$off_rc" -ne 0 ]; then
	echo "FAIL [js-jit-smoke]: js (LIBJS_JIT=off) exited $off_rc (crash)" >&2
	printf '%s\n' "$off_out" >&2; exit 1
fi
on_val="$(js_result "$on_out")"
off_val="$(js_result "$off_out")"
if [ "$on_val" != "$EXPECT" ] || [ "$off_val" != "$EXPECT" ]; then
	echo "FAIL [js-jit-smoke]: wrong result (expected $EXPECT; JIT-default '$on_val', JIT-off '$off_val')" >&2
	exit 1
fi
echo "PASS [js-jit-smoke]: JIT-default and LIBJS_JIT=off both return $EXPECT"

echo "check-wasm-jit: all checks passed"
