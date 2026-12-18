# net group — STATUS

Issue: #71 — live news.ycombinator.com renders empty (RequestServer).
Branch: catchup/net (from origin/catchup/2026.51.1).
Box: lbcu-net-1 i-0727f9f19032ed789 (c9g.24xlarge, us-east-2), running, reused from prior run.

## Root cause (confirmed by prior run)
RequestServer Rust curl_multi + tokio integration. `update_watches` aborts the old
watch and spawns a new `WatchedSocket` (`AsyncFd::register_with_interest` on a dup'd
fd) on every interest change. After the request is sent the watch flips to
READABLE-only; on Haiku the readable edge for data arriving after re-registration is
never delivered. Slow dynamic responses (HN) stall; fast cached ones (example.org)
are already buffered and work. HTTP/1.1 also hangs → not an h2 issue.

## Plan
1. Minimal Haiku fix in NEW recipe/patches/ladybird-net-haiku.patch:
   probe is_ready / non-blocking read right after (re)registration and kick curl,
   and/or a short periodic level-poll on Haiku as fallback.
2. Rebuild requestserver_service incrementally on box.
3. Prove HN renders non-blank in --headless=text and --headless=screenshot;
   example.org + danluu still work.
4. Check #71 second item: engine-only --headless=screenshot produced no PNG.

## Done
- Box verified running + SSM online. Clone + branch set up.

## Next
- Locate socket.rs/curl.rs in Ladybird tree on box, author fix.
