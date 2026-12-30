#!/bin/sh
# RUSTC_WRAPPER: cargo passes the real rustc as $1; force a single-threaded
# frontend on every rustc (host build scripts and proc-macros included) --
# the parallel frontend corrupts crate metadata on Haiku (rustc ICEs:
# "Missing SyntaxContext", "no encoded ident for item"; DeBeOS #638 family).
real="$1"; shift
exec "$real" -Zthreads=1 "$@"
