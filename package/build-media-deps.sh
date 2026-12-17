#!/bin/sh
# Package the media runtime dependencies that Ladybird 2026.51.1 (upstream
# e73588885f) needs and that the DeBeOS arm64 repository does NOT already
# provide, as proper DeBeOS pool packages so the ladybird hpkg can `requires`
# them normally.
#
# This is the media-stack companion to build-dep-packages.sh (which core owns).
# It follows the same shape: a built devel tree lives in $D, the real shared
# objects are copied out with their SONAME symlinks, a .PackageInfo is written,
# and `package create` produces the hpkg.
#
# WHAT UPSTREAM NEEDS (vcpkg.json at e73588885f):
#   ffmpeg 9.1, default-features off, features: avcodec, swresample, dav1d,
#   opus, vpx, zlib, ladybird-components.  libyuv 1916.  (dav1d, opus, vpx are
#   also standalone deps pulled in through ffmpeg.)
#
# WHAT THIS SCRIPT BUILDS/PACKAGES, AND WHY ONLY THESE TWO:
#   ffmpeg9   NET-NEW.  The repo ships no ffmpeg devel (only the ffmpeg_x264
#             encoder-proof binary), so nothing provides lib:libavcodec /
#             lib:libswresample.  ffmpeg 9.1's libavcodec is SONAME major 62 vs
#             the ffmpeg7 package's 61, so the two coexist; this build is LGPL
#             (no --enable-gpl).  Built with avcodec + swresample ONLY:
#             avformat/avfilter/avdevice/swscale/postproc are off because
#             Ladybird demuxes containers itself in LibMedia and uses ffmpeg
#             purely for codec decode + resample -- which is exactly why the
#             vcpkg feature list carries no avformat.
#   libyuv    NET-NEW.  Nothing named libyuv (or yuv) exists in the repo; the
#             colour-conversion library Ladybird links for decoded video frames
#             has to be built.
#
# WHAT THIS SCRIPT DELIBERATELY DOES NOT PACKAGE:
#   opus / libvpx / dav1d are ALREADY in the DeBeOS arm64 repo (opus,
#   libvpx1.16, dav1d, each with an _devel).  Re-packaging them would duplicate
#   -- and in opus's case collide on name with -- published packages for no
#   gain.  ffmpeg9 is built AGAINST those repo copies, so the ladybird hpkg
#   requires them at runtime (opus, libvpx1.16, dav1d) and the build host just
#   installs their _devel.  This mirrors build-dep-packages.sh only packaging
#   the deps that actually diverge from the repo.
#
# PREREQUISITES on the build host (install from the DeBeOS repo):
#   pkgman install gcc make cmake ninja pkgconf nasm yasm \
#                  opus_devel libvpx1.16_devel dav1d_devel zlib_devel
#   ffmpeg 9.1 and libyuv built/installed into $D (see BUILD below), so that
#   $D/lib/libavcodec.so.*, libavutil.so.*, libswresample.so.* and libyuv.so.*
#   exist with their SONAME symlinks.
#
# BUILD (what produced $D before this packaging step; recorded here so the tree
# documents the reproduction path, the way run-ffmpeg.sh does for ffmpeg7):
#   ffmpeg:  ./configure --prefix=$D --cc=gcc --enable-shared --disable-static \
#              --disable-programs --disable-doc \
#              --disable-avformat --disable-avfilter --disable-avdevice \
#              --disable-swscale --disable-postproc \
#              --disable-encoders --disable-muxers --disable-devices \
#              --enable-libopus --enable-libvpx --enable-libdav1d --enable-zlib
#            make -j"$(nproc)" && make install
#   libyuv:  cmake -G Ninja -DCMAKE_BUILD_TYPE=Release -DBUILD_SHARED_LIBS=ON \
#              -DCMAKE_INSTALL_PREFIX=$D .. && ninja yuv && ninja install
set -eu

D=${D:-/boot/home/lbdeps}
OUT=${OUT:-/boot/home/lbpkg}
mkdir -p "$OUT"
cd "$OUT"

# copy_lib <srcfile> <destdir>: copy the real .so and recreate the SONAME
# symlinks that pointed at it (NEEDED names are the symlinks, not the realname).
copy_lib() {
    src=$1; dst=$2; dir=$(dirname "$src"); base=$(basename "$src")
    mkdir -p "$dst"; cp "$src" "$dst/$base"
    for l in "$dir"/*.so "$dir"/*.so.*; do
        [ -L "$l" ] || continue
        [ "$(basename "$(readlink "$l")")" = "$base" ] || continue
        ln -sf "$base" "$dst/$(basename "$l")"
    done
}

mklic() { # mklic <pkgroot> <license-name>...
    r=$1; shift; mkdir -p "$r/data/licenses"
    for l in "$@"; do
        [ -f "/boot/system/data/licenses/$l" ] && cp "/boot/system/data/licenses/$l" "$r/data/licenses/$l" || true
    done
}

# realname <libbase>: the real (non-symlink) object for a SONAME stem, e.g.
# realname libavcodec -> libavcodec.so.62.3.100
realname() {
    for f in "$D"/lib/$1.so.*; do
        [ -f "$f" ] && [ ! -L "$f" ] && { echo "$f"; return; }
    done
    echo ""   # not found
}

# soname_version <realfile>: the X.Y.Z after .so. (e.g. 62.3.100)
soname_version() { echo "$1" | sed -n 's/.*\.so\.//p'; }
# soname_major <realfile>: the major (e.g. 62)
soname_major() { soname_version "$1" | cut -d. -f1; }

################################################################ ffmpeg9
AVCODEC=$(realname libavcodec)
AVUTIL=$(realname libavutil)
SWRES=$(realname libswresample)
[ -n "$AVCODEC" ] && [ -n "$AVUTIL" ] && [ -n "$SWRES" ] || {
    echo "ERROR: ffmpeg libs not found under $D/lib (build ffmpeg 9.1 first)"; exit 1; }

FFM_VER=$(sed -n 's/.*FFMPEG_VERSION *"\(.*\)".*/\1/p' "$D/include/libavutil/ffversion.h" 2>/dev/null | head -1)
FFM_VER=${FFM_VER#n}
: "${FFM_VER:=9.1}"
AVCODEC_SO=$(soname_version "$AVCODEC");  AVCODEC_MAJ=$(soname_major "$AVCODEC")
AVUTIL_SO=$(soname_version "$AVUTIL");    AVUTIL_MAJ=$(soname_major "$AVUTIL")
SWRES_SO=$(soname_version "$SWRES");      SWRES_MAJ=$(soname_major "$SWRES")
echo "ffmpeg9: ver=$FFM_VER avcodec=$AVCODEC_SO avutil=$AVUTIL_SO swresample=$SWRES_SO"

R=$OUT/root-ffmpeg9; rm -rf "$R"; mkdir -p "$R/lib"
copy_lib "$AVCODEC" "$R/lib"
copy_lib "$AVUTIL" "$R/lib"
copy_lib "$SWRES" "$R/lib"
rm -f "$R"/lib/libav*.so "$R"/lib/libsw*.so   # unversioned links belong to _devel
mklic "$R" "GNU LGPL v2.1"
cat > "$R/.PackageInfo" <<EOF
name			ffmpeg9
version			${FFM_VER}-1
architecture	arm64
summary			"FFmpeg 9.x decode + resample runtime for Ladybird"
description		"FFmpeg is a collection of libraries and tools to process multimedia content. This is the ${FFM_VER} shared-library runtime for DeBeOS arm64, built LGPL (no --enable-gpl) with avcodec and swresample only -- Ladybird demuxes containers itself and uses ffmpeg purely for codec decode and resampling. It is net-new: nothing in the repository provided lib:libavcodec or lib:libswresample, and its libavcodec SONAME is major ${AVCODEC_MAJ} (vs ffmpeg7's 61), so the two coexist. Decoders link the repo's opus, libvpx1.16 and dav1d."
packager		"DeBeOS Haiku-Graviton"
vendor			"DeBeOS"
copyrights { "2000-present the FFmpeg developers" }
licenses { "GNU LGPL v2.1" }
provides {
	ffmpeg9 = ${FFM_VER} compat >= 9
	lib:libavcodec = ${AVCODEC_SO} compat >= ${AVCODEC_MAJ}
	lib:libavutil = ${AVUTIL_SO} compat >= ${AVUTIL_MAJ}
	lib:libswresample = ${SWRES_SO} compat >= ${SWRES_MAJ}
}
requires {
	haiku
	lib:libz
	opus
	libvpx1.16
	dav1d
}
EOF
package create -C "$R" "ffmpeg9-${FFM_VER}-1-arm64.hpkg" >/dev/null

################################################################ libyuv
# libyuv's shared target (yuv_shared) produces an UNVERSIONED libyuv.so whose
# SONAME is simply "libyuv.so" (no .so.MAJOR), so there is no symlink chain:
# the .so IS the real object and is what consumers record as NEEDED. Prefer a
# versioned object if a future build grows one, else take the plain libyuv.so.
YUV=$(realname libyuv)
if [ -z "$YUV" ] && [ -f "$D/lib/libyuv.so" ]; then
    YUV="$D/lib/libyuv.so"
fi
[ -n "$YUV" ] || { echo "ERROR: libyuv.so not found under $D/lib (build libyuv first)"; exit 1; }
YUV_SO=$(soname_version "$YUV"); YUV_MAJ=$(soname_major "$YUV")
# libyuv has no release version number baked into the soname; use the version
# recorded in README.chromium if present, else a sensible default. Overridable
# with LIBYUV_VER.
LIBYUV_VER=${LIBYUV_VER:-$(sed -n 's/^Version: *//p' "$D/../libyuv-src/README.chromium" 2>/dev/null | head -1)}
: "${LIBYUV_VER:=1994}"
echo "libyuv: pkgver=$LIBYUV_VER object=$(basename "$YUV") soname_ver=${YUV_SO:-none}"

R=$OUT/root-libyuv; rm -rf "$R"; mkdir -p "$R/lib"
if [ -n "$YUV_SO" ]; then
    # Versioned: copy the real object and its SONAME symlinks, drop the bare link.
    copy_lib "$YUV" "$R/lib"
    rm -f "$R"/lib/libyuv.so
    YUV_PROVIDE="lib:libyuv = ${YUV_SO} compat >= ${YUV_MAJ}"
else
    # Unversioned: libyuv.so is the real library; keep it as-is.
    cp "$YUV" "$R/lib/libyuv.so"
    YUV_PROVIDE="lib:libyuv = ${LIBYUV_VER}"
fi
mklic "$R" "BSD (3-clause)" "libyuv"
cat > "$R/.PackageInfo" <<EOF
name			libyuv
version			${LIBYUV_VER}-1
architecture	arm64
summary			"YUV scaling and conversion library"
description		"libyuv is Google's open source project for cross-platform YUV scaling, conversion and rotation. This is the DeBeOS arm64 shared-library runtime; it is net-new (the repository ships no libyuv). Ladybird links it to convert decoded video frames."
packager		"DeBeOS Haiku-Graviton"
vendor			"DeBeOS"
copyrights { "2011 The LibYuv Project Authors" }
licenses { "BSD (3-clause)" }
provides {
	libyuv = ${LIBYUV_VER}
	${YUV_PROVIDE}
}
requires {
	haiku
	lib:libstdc++
}
EOF
package create -C "$R" "libyuv-${LIBYUV_VER}-1-arm64.hpkg" >/dev/null

echo "=== media dep packages built ==="
ls -l "$OUT"/ffmpeg9-*.hpkg "$OUT"/libyuv-*.hpkg
for p in "$OUT"/ffmpeg9-*.hpkg "$OUT"/libyuv-*.hpkg; do
    echo "---- $(basename "$p")"
    package list -i "$p" | grep -E '^[[:space:]]*(provides|requires|version)'
done
