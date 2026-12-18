# net group — STATUS: DONE

Issue #71. PR: https://github.com/felipedbene/ladybird-haiku/pull/76
(base catchup/2026.51.1, head catchup/net @ 7d9d9a2, MERGEABLE).

Fix: recipe/patches/ladybird-net-haiku.patch — Haiku readable-edge miss in
RequestServer curl_multi+tokio watch (level-poll fallback) + dns.rs AI_CANONNAME.
Build green; HN renders in --headless=text (3834 B) and screenshot (non-blank
1200x1600 PNG); example.org + danluu unchanged. #71 item 2 = wrong flag syntax,
not a defect.

Box lbcu-net-1 i-0727f9f19032ed789: artifacts staged to S3, then terminated.
