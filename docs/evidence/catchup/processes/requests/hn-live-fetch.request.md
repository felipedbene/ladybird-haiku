<!-- Copyright (c) 2026 Amazon.com and Affiliates. -->
<!-- SPDX-License-Identifier: CC-BY-4.0 -->

# Finding for `core`/RequestServer: HN live fetch renders blank (#45 Phase 2)

`https://news.ycombinator.com/` renders a blank (all-white, 10,199-byte) PNG on
every live attempt. This is NOT a rendering bug and NOT the process model.

Isolation on box `i-07c7232686a61c62d` (core M2 tree + Compositor):
- The engine renders HN's own HTML from a local `file://` copy at 392,046 bytes.
- The engine fetches+renders `example.org` (76 KB), `danluu.com` (1.0 MB),
  `www.w3.org` (469 KB) live.
- `curl --compressed https://news.ycombinator.com/` from the box returns HTTP/2 200
  with 31,611 bytes of HTML.
- `headless-shot --headless=text` on HN never completes (0 bytes); the live load stalls.
- Blank result is identical with the default UA and with
  `--user-agent-preset "Chrome Linux Desktop"`, so it is not UA-based blocking.

Conclusion: the engine's live fetch of `news.ycombinator.com` specifically yields an
empty/undecodable document, with no `ResourceLoader` error logged. Leading hypothesis:
a negotiated `Content-Encoding` (HN sends `vary: Accept-Encoding`; candidates br/zstd)
that `ladybird-net` (RequestServer) advertises in `Accept-Encoding` but cannot decode
on this Haiku build, so the body decodes to nothing. danluu/w3.org/example negotiate an
encoding that works.

Suggested next steps for the owning group (RequestServer / HTTP stack):
1. Capture `ladybird-net`'s request `Accept-Encoding` and HN's response
   `Content-Encoding` for the live fetch.
2. Confirm which decoders (gzip/deflate/br/zstd) are compiled into the Haiku
   `ladybird-net` (its libcurl/decompressor build).
3. Either stop advertising an encoding Haiku cannot decode, or add the missing decoder.

Evidence PNGs/logs:
`s3://haiku-graviton-668984504585-us-east-2/staging/ladybird-catchup/processes/phase2-evidence/`
(`hn.png` live-blank, `hn-local.png` markup-from-file, `site-danluu.com.png`,
`site-www.w3.org.png`, `ex-https.png`, `hn.log`).
