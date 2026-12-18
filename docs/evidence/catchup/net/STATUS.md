# net group — STATUS

Issue: #71 — live news.ycombinator.com renders empty (RequestServer).
Branch: catchup/net. Box: lbcu-net-1 i-0727f9f19032ed789 (c9g.24xlarge, us-east-2), running.

## Root cause (confirmed)
RequestServer Rust curl_multi+tokio integration. On each curl interest change
`update_watches` aborts the old watch and registers a NEW `WatchedSocket`
(`AsyncFd::register_with_interest` on a dup'd fd). After the request is sent the
watch flips to READABLE-only; on Haiku the reactor never delivers the readable
edge for data arriving after re-registration, so the `watch` task's
`ready().await` blocks forever. Slow dynamic responses (HN) stall; fast cached
ones (example.org) are already buffered and read. HTTP/1.1 also hangs → not h2.

Secondary: upstream dns.rs uses `libc::AI_CANONNAME`, absent from the Haiku libc
crate (0.2.190); the net crate does not compile on Haiku without a fix.

## Fix — recipe/patches/ladybird-net-haiku.patch (slot already in OPTIONAL_PATCHES)
- curl.rs `Multi::watch`: on `target_os="haiku"`, race the reactor against a
  20ms level-poll; when `is_ready` says the socket is ready but the reactor was
  silent, drive libcurl directly (`socket_action`), draining while data remains.
  Other platforms keep the plain await (unchanged).
- dns.rs: cfg-gate `AI_CANONNAME` = 0x0000_0002 on Haiku (value from Haiku
  <netdb.h>), `libc::AI_CANONNAME` elsewhere.

## Done
- Patch authored + applied on box; `ninja ladybird-net` green (rc=0, relinked).

## Next
- Live proof: HN non-blank in --headless=text and --headless=screenshot;
  example.org + danluu still work. Then PR into catchup/2026.51.1.
- Check #71 item 2: engine-only --headless=screenshot produced no PNG on core box.
