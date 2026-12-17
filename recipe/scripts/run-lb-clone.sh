#!/bin/bash
# Clone upstream Ladybird and check out the catch-up target.
# Target: release tag 2026.51.1 == e73588885f (2026-12-17), replacing the old
# 90998c5d (2026-10-04) pin. A release tag is a tested point, preferred over
# master. Pinned by its commit sha as well as the tag so a re-tag cannot move
# the build out from under the recipe.
export PATH=/boot/system/bin:$PATH
cd /boot/home
rm -rf lb
git clone https://github.com/LadybirdBrowser/ladybird.git lb && \
cd lb && git checkout e73588885f
echo "LB_CLONE_RC=$? SENTINEL_DONE"
