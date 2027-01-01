#!/bin/bash
# Clone upstream Ladybird and check out the catch-up target.
# Target: release tag 2026.53.1 == bfaa25584bf4 (2026-12-31), replacing the old
# 20fa4e74eb (2026.52.1, 2026-12-27) pin. A release tag is a tested point,
# preferred over master. Pinned by its commit sha as well as the tag so a
# re-tag cannot move the build out from under the recipe.
export PATH=/boot/system/bin:$PATH
cd /boot/home
rm -rf lb
git clone https://github.com/LadybirdBrowser/ladybird.git lb && \
cd lb && git checkout bfaa25584bf4
echo "LB_CLONE_RC=$? SENTINEL_DONE"
