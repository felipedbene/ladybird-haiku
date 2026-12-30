#!/bin/sh
# install-pdfjs.sh -- bundle the pdf.js viewer into the Ladybird resource tree.
#
# Why this exists
# ---------------
# The engine renders PDFs inline with the bundled Mozilla pdf.js viewer:
# LibWeb/DOM/DocumentLoading.cpp routes application/pdf (and text/pdf) to
# load_pdf_document(), which does
#     MUST(Core::Resource::load_from_uri("resource://ladybird/pdfjs/web/viewer.html"))
# Upstream obtains those assets through the vcpkg overlay-port at
# Meta/CMake/vcpkg/overlay-ports/pdfjs (it downloads pdfjs-<ver>-dist.zip and
# applies 0001-ladybird-embed.patch). This native DeBeOS/Haiku recipe does not
# use vcpkg, so the assets are never fetched, resource://ladybird/pdfjs is
# absent, and the MUST() aborts -- every PDF navigation crashes WebContent.
#
# This script performs the same fetch/patch/install the vcpkg port does, placing
# the result under the ladybird resource directory so the inline viewer works
# and the packaged hpkg ships it.
#
# Usage: install-pdfjs.sh <resource_pdfjs_dir> [embed_patch]
#   <resource_pdfjs_dir>  e.g. /boot/home/lb/build-599/share/Lagom/ladybird/pdfjs
#   [embed_patch]         defaults to the overlay-port patch in the checkout
set -e
export PATH=/boot/system/bin:$PATH

RESDIR="${1:?usage: install-pdfjs.sh <resource_pdfjs_dir> [embed_patch]}"
REPO="${REPO:-/boot/home/debeos/ladybird-haiku}"
SRC="${SRC:-/boot/home/lb}"
EMBED_PATCH="${2:-$SRC/Meta/CMake/vcpkg/overlay-ports/pdfjs/0001-ladybird-embed.patch}"
TRANSPORT="$SRC/Base/res/ladybird/pdfjs/pdfjs-ladybird-transport.mjs"

# Keep in step with Meta/CMake/vcpkg/overlay-ports/pdfjs/portfile.cmake
# (version from the port's vcpkg.json; 6.5.438 is what the 2026.5x embed patch
# is cut against -- the old 5.6.205 viewer no longer takes its hunks).
VERSION="6.5.438"
SHA512="708da0d1e90058bfb974991c39fa46dbd81fa1882003d05964071be753866dc2502ff21c135170b42a915ad4704f9969863f2d0ce78f55658adc4a67b776779e"
URL="https://github.com/mozilla/pdf.js/releases/download/v${VERSION}/pdfjs-${VERSION}-dist.zip"

work="$(mktemp -d /boot/home/pdfjs-work.XXXXXX)"
trap 'rm -rf "$work"' EXIT
cd "$work"

echo "install-pdfjs: downloading pdf.js ${VERSION}"
# Primary source: the upstream GitHub release. Fallback: the project S3 mirror
# (override with PDFJS_MIRROR), so a GitHub outage does not block a build. The
# sha512 is verified the same way whichever source wins.
MIRROR="${PDFJS_MIRROR:-s3://haiku-graviton-668984504585-us-east-2/staging/ladybird-catchup/release/pdfjs-${VERSION}-dist.zip}"
fetch_ok() { [ -s pdfjs.zip ] && [ "$(sha512sum pdfjs.zip | awk '{print $1}')" = "$SHA512" ]; }
curl -sL --max-time 300 -o pdfjs.zip "$URL" || true
if ! fetch_ok; then
	echo "install-pdfjs: GitHub fetch failed or hash mismatch; trying mirror $MIRROR" >&2
	rm -f pdfjs.zip
	aws s3 cp "$MIRROR" pdfjs.zip >/dev/null 2>&1 || true
fi
if ! fetch_ok; then
	echo "install-pdfjs: no verified pdfjs.zip from GitHub or mirror $MIRROR" >&2
	exit 1
fi

mkdir dist && cd dist && unzip -q ../pdfjs.zip
# Accept the internal viewer origin and load the Ladybird transport shim.
patch -p1 --no-backup-if-mismatch < "$EMBED_PATCH"

echo "install-pdfjs: installing into $RESDIR"
rm -rf "$RESDIR"
mkdir -p "$RESDIR/build" "$RESDIR/web/images" "$RESDIR/web/locale/en-US"
cp build/*.mjs "$RESDIR/build/"
cp web/viewer.html web/viewer.mjs web/viewer.css "$RESDIR/web/"
cp -r web/images/. "$RESDIR/web/images/"
cp web/locale/en-US/viewer.ftl "$RESDIR/web/locale/en-US/" 2>/dev/null || true
printf '{"en-us":"en-US/viewer.ftl"}' > "$RESDIR/web/locale/locale.json"
# The transport shim viewer.html loads relative to web/ (it sets <base href=.../pdfjs/web/>).
cp "$TRANSPORT" "$RESDIR/web/"
cp "$TRANSPORT" "$RESDIR/"

test -f "$RESDIR/web/viewer.html" || { echo "install-pdfjs: viewer.html missing after install" >&2; exit 1; }
echo "install-pdfjs: done ($(find "$RESDIR" -type f | wc -l | tr -d ' ') files)"
