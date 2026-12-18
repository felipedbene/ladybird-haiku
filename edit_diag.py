#!/usr/bin/env python3
# Insert an env-gated #622 diagnostic into present_front_bitmap on the box.
import io
p = "/boot/home/lb/UI/Haiku/WebViewBridge.cpp"
s = open(p, encoding="utf-8").read()
if "LB622DIAG" in s:
    print("already patched"); raise SystemExit(0)
marker = "        m_surface->scroll_pending = false;\n"
assert s.count(marker) == 1, "marker count %d" % s.count(marker)
diag = (
'        // #622 diagnostic (LB622_DIAG): compare the new backing-store frame against our last complete frame\n'
'        // BEFORE any copy, to see how much actually changed and which branch runs.\n'
'        if (getenv("LB622_DIAG")) {\n'
'            int const dw = size.width(), dh = size.height();\n'
'            int diff_rows = 0, dtop = -1, dbot = -1;\n'
'            size_t const drb = static_cast<size_t>(dw) * 4;\n'
'            for (int y = 0; y < dh; ++y) {\n'
'                if (memcmp(destination + static_cast<size_t>(y) * destination_pitch, source + static_cast<size_t>(y) * source_pitch, drb) != 0) {\n'
'                    ++diff_rows; if (dtop < 0) dtop = y; dbot = y;\n'
'                }\n'
'            }\n'
'            fprintf(stderr, "[LB622DIAG] fullcopy=%d refine=%d size=%dx%d pend=(%d,%d %dx%d) diffrows=%d/%d rowspan=%d..%d\\n",\n'
'                (int)m_present_needs_full_copy, (int)refine, dw, dh,\n'
'                m_pending_damage.left(), m_pending_damage.top(), m_pending_damage.width(), m_pending_damage.height(),\n'
'                diff_rows, dh, dtop, dbot);\n'
'            fflush(stderr);\n'
'        }\n'
)
s = s.replace(marker, diag + marker, 1)
open(p, "w", encoding="utf-8").write(s)
print("patched OK")
