#!/usr/bin/env python3
# #622 fix 1: let the refinement engage even when m_present_needs_full_copy is set
# (background-color change / over-reported full-viewport damage on text edits).
# Only a just-(re)allocated buffer keeps the plain full copy.
p = "/boot/home/lb/UI/Haiku/WebViewBridge.cpp"
s = open(p, encoding="utf-8").read()
if "buffer_reset" in s:
    print("already patched"); raise SystemExit(0)

# 1) declare buffer_reset right after taking the surface lock (anchor to the realloc block)
a = "        BAutolock locker(m_surface->lock);\n        if (!m_surface->bitmap || m_surface->size != size) {\n"
assert s.count(a) == 1, "lock marker %d" % s.count(a)
s = s.replace(a, "        BAutolock locker(m_surface->lock);\n        bool buffer_reset = false;\n        if (!m_surface->bitmap || m_surface->size != size) {\n", 1)

# 2) mark buffer_reset in the realloc block
b = "            m_surface->size = size;\n            m_present_needs_full_copy = true;\n        }\n"
assert s.count(b) == 1, "realloc marker %d" % s.count(b)
s = s.replace(b,
    "            m_surface->size = size;\n            m_present_needs_full_copy = true;\n"
    "            buffer_reset = true; // destination has no prior frame: memcmp has no valid reference\n        }\n", 1)

# 3) branch on buffer_reset, not on the full-copy flag
c = "        if (m_present_needs_full_copy || !refine) {\n            auto copy_rect = m_present_needs_full_copy ? Gfx::IntRect { {}, size } : m_pending_damage.intersected({ {}, size });\n"
assert s.count(c) == 1, "branch marker %d" % s.count(c)
c2 = ("        // #622: m_present_needs_full_copy (a background-color change, or the first frame) must not force a\n"
      "        // full-window copy+report on a valid same-size buffer: that defeated the refinement on the text path,\n"
      "        // where the compositor sets the flag and/or over-reports full-viewport damage on every edit (ON == OFF).\n"
      "        // copy_changed() below brings the BBitmap fully up to the new frame across the whole viewport, so the\n"
      "        // refinement yields the SAME complete, correct BBitmap a full copy would -- while reporting only the\n"
      "        // rows that actually changed. Only a just-(re)allocated buffer has no prior frame to memcmp against, so\n"
      "        // only that case keeps the plain full copy.\n"
      "        if (buffer_reset || !refine) {\n"
      "            auto copy_rect = (buffer_reset || m_present_needs_full_copy) ? Gfx::IntRect { {}, size } : m_pending_damage.intersected({ {}, size });\n")
s = s.replace(c, c2, 1)

open(p, "w", encoding="utf-8").write(s)
print("patched OK")
