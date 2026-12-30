#!/bin/sh
# DeBeOS Ladybird dependency provisioning (run natively on a Graviton
# Haiku builder). Produces a /boot/home/lbdeps prefix that satisfies every
# Ladybird CMake dependency EXCEPT Skia (built separately, see README).
#
# Toolchain assumed already installed via:
#   pkgman install -y llvm21_clang llvm21_lld llvm21_libs cmake ninja gn \
#                     rust_bin pkgconf git
set -e
export PATH=/boot/system/bin:$PATH
export CC=clang CXX=clang++
PREFIX=/boot/home/lbdeps
mkdir -p $PREFIX/lib/pkgconfig $PREFIX/include/wuffs

# 1. System devel deps. NOTE: icu74_devel here is for harfbuzz_devel and the
#    rest of the C++ stack, which are built against icu74; forcing icu77_devel
#    conflicts with harfbuzz_devel's devel:libicuuc dep. Ladybird itself needs
#    ICU 78.3, which run-icu2.sh builds from source into lbdeps/icu78 -- that
#    step is mandatory, not optional. LibUnicode uses ICU 78 C++ internals
#    (UnicodeSet::strings(), the Calendar::internalGetMonth signature), so
#    pointing it at icu74 does not compile however the version pin is set.
#    simdjson_devel and libtommath_devel are deliberately NOT in this list: the
#    DeBeOS arm64 repo publishes each _devel subpackage at an older version than
#    its own runtime package (simdjson 5.0.2-1 vs simdjson_devel 3.11.5-1;
#    libtommath 1.3.0-1 vs libtommath_devel 1.2.0-3), so each _devel's
#    `<name>==<old version>` requirement cannot be satisfied and pkgman fails
#    the whole transaction with "nothing provides". Both are built from source
#    into $PREFIX below instead, at the versions pkgconfig/simdjson.pc and
#    pkgconfig/libtommath.pc already declare.
#    AVIF comes from libavif1.0_devel (1.4.2), NOT libavif_devel: the latter is
#    0.9.3 from 2021 and has no avifDecoder::repetitionCount, which
#    Libraries/LibGfx/ImageFormats/AVIFLoader.cpp:92 reads, and
#    find_package(LIBAVIF) carries no version constraint so configure cannot
#    catch it -- the build dies ~1900 targets in, inside the ImageDecoder
#    service (DeBeOS #731). The two packages declare a CONFLICTS on each other
#    and pkgman does not resolve it for you; it stops the whole transaction
#    ("package libavif1.0_devel-1.4.2-2 conflicts with libavif_devel provided
#    by libavif_devel-0.9.3-6"), which is why the 0.9.3 devel package is taken
#    off first below. dav1d_devel stays -- libavif1.0 links the system dav1d.
#    `dejavu` is a runtime, not a devel, dependency, and it is not optional:
#    Web::Platform::FontPlugin VERIFYs that a fixed-width font exists at
#    construction (Libraries/LibWeb/Platform/FontPlugin.cpp:55), and it looks
#    only for the nine families in its monospace fallback list ("Andale Mono",
#    "Courier New", "Courier", "FreeMono", "OCR A Std", "Noto Sans Mono",
#    "DejaVu Sans Mono", "Droid Sans Mono", "Liberation Mono"). A stock DeBeOS
#    install ships exactly one monospace family and it is called "Noto Mono"
#    (fc-query: family `Noto Mono`, spacing 100), which matches none of them --
#    nor any of fontconfig 60-latin.conf's monospace preferences -- so every
#    process that constructs a FontPlugin aborts with
#    `VERIFICATION FAILED: m_default_fixed_width_font`. dejavu provides
#    "DejaVu Sans Mono", which is on both lists.
#    `mesa_devel` is here for its headers only -- nothing links against Mesa.
#    The DeBeOS ANGLE shim (angle-shim/) authors only the
#    ANGLE-private declarations (EGL/eglext_angle.h, GLES2/gl2ext_angle.h); the
#    base Khronos headers its gles_null_backend.cpp includes -- GLES2/gl2.h,
#    GLES2/gl2ext.h, GLES3/gl3.h, gl31.h, gl32.h, EGL/egl.h, EGL/eglext.h -- are
#    expected to come from the system, and a lean DeBeOS install ships none of
#    them, so the debeos_angle_shim target dies at
#    `fatal error: 'GLES2/gl2.h' file not found`. mesa_devel pulls
#    libglvnd_devel, which installs them under
#    /boot/system/develop/headers/os/opengl -- already on clang's default
#    `#include <...>` search path, so no extra -I is needed.
#
#    `libavif1.0_devel` CONFLICTS with the 0.9.3 `libavif_devel` and pkgman does
#    NOT auto-resolve it -- `pkgman -y` reports the conflict and exits 1 -- so the
#    old devel has to come off first. `|| true` because `pkgman uninstall` of an
#    absent package is also an error (`Name not found`), which is the normal case
#    on a fresh builder (issue 731).
#    `libyuv` is wg:media's runtime-only pool package (lib:libyuv, no devel
#    subpackage yet). check_for_dependencies.cmake at 2026.52.1 runs
#    find_library(LIBYUV_LIBRARY yuv REQUIRED) for every configure (it moved
#    there from Services/CameraServer), and CMake resolves it from
#    /boot/system/lib, so the runtime package satisfies the link requirement;
#    the matching headers are staged into $PREFIX by step 3f below.
pkgman uninstall -y libavif_devel || true
pkgman install -y \
  libfmt_devel mimalloc_devel libsdl3_devel \
  fontconfig_devel libedit_devel harfbuzz_devel freetype_devel \
  libpng16_devel libjpeg_turbo_devel libwebp_devel brotli_devel woff2_devel \
  openssl3_devel curl_devel libxml2_devel sqlite_devel zlib_devel libpsl_devel \
  dav1d_devel libavif1.0_devel libdwarf_devel icu74_devel mesa_devel dejavu \
  libyuv

# 1b. Assert the AVIF header LibImageDecoders will actually see, not the version
#     macro alone: a 1.x header installed without the decoder field Ladybird
#     reads is exactly DeBeOS #731's failure mode, and it is invisible at
#     configure time.
AVIF_H=/boot/system/develop/headers/avif/avif.h
grep -q 'define AVIF_VERSION_MAJOR 1' "$AVIF_H" \
  || { echo "installed avif.h is not 1.x -- is libavif_devel 0.9.3 back?" >&2; exit 1; }
grep -q repetitionCount "$AVIF_H" \
  || { echo "installed avif.h has no avifDecoder::repetitionCount" >&2; exit 1; }
test -e /boot/system/lib/cmake/libavif/libavif-config.cmake \
  || { echo "libavif1.0_devel installed no CMake config package" >&2; exit 1; }

# 2. FastFloat (header-only) -- build+install its real CMake config package.
cd /boot/home && git config --global core.fsync none || true
rm -rf fast_float && git clone --depth 1 --template= https://github.com/fastfloat/fast_float.git
cd fast_float && mkdir build && cd build
cmake -G Ninja -DCMAKE_INSTALL_PREFIX=$PREFIX \
  -DCMAKE_C_COMPILER=clang -DCMAKE_CXX_COMPILER=clang++ \
  -DCMAKE_AR=/boot/system/bin/ar -DCMAKE_RANLIB=/boot/system/bin/ranlib \
  -DFASTFLOAT_TEST=OFF -DFASTFLOAT_INSTALL=ON ..
ninja install

# 3. simdutf 9.5.0 -- build the static lib + its CMake config package. Pinned to
#    the version Ladybird 2026.51.1's vcpkg manifest overrides to (was 9.1.0).
cd /boot/home && rm -rf simdutf
git clone --depth 1 --template= -b v9.5.0 https://github.com/simdutf/simdutf.git
cd simdutf && mkdir build && cd build
cmake -G Ninja -DCMAKE_INSTALL_PREFIX=$PREFIX -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_C_COMPILER=clang -DCMAKE_CXX_COMPILER=clang++ \
  -DCMAKE_AR=/boot/system/bin/ar -DCMAKE_RANLIB=/boot/system/bin/ranlib \
  -DBUILD_SHARED_LIBS=OFF -DSIMDUTF_TESTS=OFF -DSIMDUTF_TOOLS=OFF \
  -DSIMDUTF_BENCHMARKS=OFF -DSIMDUTF_CXX_STANDARD=20 ..
ninja && ninja install

# 3b. simdjson 5.1.1 -- the version Ladybird 2026.51.1's vcpkg manifest overrides
#     to (was 4.6.4 at the old pin, 5.0.2 built here before). Built from source
#     rather than the DeBeOS repo's simdjson_devel, which lags its own runtime
#     package. THREADS_ENABLED to match pkgconfig/simdjson.pc's
#     -DSIMDJSON_THREADS_ENABLED=1, or the header and the lib disagree about
#     simdjson::dom::parser's layout.
cd /boot/home && rm -rf simdjson-src
git clone --depth 1 --template= -b v5.1.1 https://github.com/simdjson/simdjson.git simdjson-src
cd simdjson-src && mkdir build && cd build
cmake -G Ninja -DCMAKE_INSTALL_PREFIX=$PREFIX -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_C_COMPILER=clang -DCMAKE_CXX_COMPILER=clang++ \
  -DCMAKE_AR=/boot/system/bin/ar -DCMAKE_RANLIB=/boot/system/bin/ranlib \
  -DBUILD_SHARED_LIBS=OFF -DSIMDJSON_THREADS_ENABLED=ON \
  -DSIMDJSON_DEVELOPER_MODE=OFF ..
ninja && ninja install

# 3c. libtommath 1.3.0 -- LibCrypto needs mp_expt_n, added after 1.2.0, so the
#     repo's 1.2.0 devel headers would not compile even if they installed. Its
#     own script because the IEEE-754 macro it has to assert needs explaining
#     and because a failed WebContent start is the only symptom of getting it
#     wrong, which makes it worth re-running on its own.
PREFIX=$PREFIX sh "$(dirname "$0")/build-tommath.sh"

# 3d. llvm-libc header-only math shim (NEW at 2026.51.1). AK's math uses LLVM
#     libc's header-only double/float functions; check_for_dependencies.cmake
#     does find_path(LLVM_LIBC_INCLUDE_DIR NAMES llvm-libc/shared/math.h REQUIRED)
#     and rust_crate.cmake passes LLVM_LIBC_INCLUDE_DIR/llvm-libc to cargo. Vendor
#     exactly the header subset Ladybird's vcpkg overlay port installs, at the
#     pinned commit, into $PREFIX/include/llvm-libc ($PREFIX is on
#     CMAKE_PREFIX_PATH, so find_path resolves it with no -D flag).
LLVMLIBC_COMMIT=e54169423e7ee5d8b41c2f1b6f7a59000c901ee0
cd /boot/home && rm -rf llvm-libc-src llvm-project.tar.gz
curl -fsSL -o llvm-project.tar.gz \
  "https://github.com/llvm/llvm-project/archive/$LLVMLIBC_COMMIT.tar.gz"
mkdir -p llvm-libc-src && cd llvm-libc-src
tar xzf ../llvm-project.tar.gz "llvm-project-$LLVMLIBC_COMMIT/libc"
LIBC="llvm-project-$LLVMLIBC_COMMIT/libc"
rm -rf "$PREFIX/include/llvm-libc"
for d in hdr include shared src/__support src/string/memory_utils; do
  for h in $(find "$LIBC/$d" -name '*.h' 2>/dev/null); do
    rel=${h#$LIBC/}
    mkdir -p "$PREFIX/include/llvm-libc/$(dirname "$rel")"
    cp "$h" "$PREFIX/include/llvm-libc/$rel"
  done
done
cd /boot/home && rm -f llvm-project.tar.gz
test -e "$PREFIX/include/llvm-libc/shared/math.h" \
  || { echo "llvm-libc headers missing" >&2; exit 1; }

# 3e. zmij 1.2 (NEW at 2026.51.1) -- vitaut/zmij, the float-to-string library AK
#     uses (Format.cpp, StringConversions.cpp). find_package(zmij CONFIG REQUIRED)
#     needs its CMake config package; build it into $PREFIX. The explicit-array-
#     sizes patch is the one Ladybird's vcpkg overlay port carries.
cd /boot/home && rm -rf zmij-src
git clone --depth 1 --template= -b v1.2 https://github.com/vitaut/zmij.git zmij-src
cd zmij-src
ZMIJ_PATCH=/boot/home/lb/Meta/CMake/vcpkg/overlay-ports/zmij/001-explicit-array-sizes.patch
[ -f "$ZMIJ_PATCH" ] && patch -p1 --no-backup-if-mismatch < "$ZMIJ_PATCH" || true
mkdir build && cd build
cmake -G Ninja -DCMAKE_INSTALL_PREFIX=$PREFIX -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_C_COMPILER=clang -DCMAKE_CXX_COMPILER=clang++ \
  -DCMAKE_AR=/boot/system/bin/ar -DCMAKE_RANLIB=/boot/system/bin/ranlib \
  -DCMAKE_POSITION_INDEPENDENT_CODE=ON -DZMIJ_TEST=OFF -DZMIJ_EXAMPLE=OFF ..
ninja && ninja install
test -e "$PREFIX/lib/cmake/zmij/zmij-config.cmake" \
  || { echo "zmij config package missing" >&2; exit 1; }

# 3f. libyuv headers (TEMPORARY, bring-up only). Services/CameraServer does
#     find_path(libyuv.h REQUIRED), so configure cannot complete without the
#     header even though the headless core does not build CameraServer. wg:media
#     stages a runtime-only libyuv hpkg (lib:libyuv, no devel headers), so pull
#     the matching include/ tree from upstream so configure resolves. REMOVE once
#     wg:media publishes a libyuv_devel (headers) package -- see core report.
cd /boot/home && rm -rf yuvh && mkdir yuvh && cd yuvh
curl -fsSL "https://chromium.googlesource.com/libyuv/libyuv/+archive/HEAD/include.tar.gz" \
  -o inc.tar.gz && tar xzf inc.tar.gz
cp libyuv.h "$PREFIX/include/" && cp -r libyuv "$PREFIX/include/"
test -e "$PREFIX/include/libyuv.h" || { echo "libyuv.h missing" >&2; exit 1; }

# 4. wuffs -- single-file header the LibImageDecoders find_path() needs.
curl -fsSL -o $PREFIX/include/wuffs/wuffs-v0.3.c \
  https://raw.githubusercontent.com/google/wuffs/v0.3.3/release/c/wuffs-v0.3.c

# 5. ffmpeg "-ladybird" pkg-config shims. The DeBeOS repo ships NO ffmpeg devel
#    (only a minimal ffmpeg_x264 binary), so these satisfy Ladybird's
#    pkg_check_modules(... libav*-ladybird) at CONFIGURE time only. These get
#    REPLACED by a REAL ffmpeg n7.1 devel build (run-ffmpeg.sh) before LibMedia
#    can LINK; the real .pc files point at $PREFIX, see pkgconfig/.
for m in avcodec:61.19.101 avformat:61.7.100 avutil:59.39.100 swresample:5.3.100; do
  name=${m%%:*}; ver=${m##*:}
  cat > $PREFIX/lib/pkgconfig/lib${name}-ladybird.pc <<EOF
prefix=/boot/system
exec_prefix=\${prefix}
libdir=\${exec_prefix}/develop/lib
includedir=\${prefix}/develop/headers

Name: lib${name}-ladybird
Description: DeBeOS configure shim for lib${name} (NO real libs yet)
Version: ${ver}
Libs: -L\${libdir} -l${name}
Cflags: -I\${includedir}
EOF
done
echo "provisioning done: $PREFIX"
