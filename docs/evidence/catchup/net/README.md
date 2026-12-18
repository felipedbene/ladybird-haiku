# net group — evidence for #71

Box: lbcu-net-1 i-0727f9f19032ed789 (c9g.24xlarge, us-east-2).
Binary: ladybird-net sha256 bda65ec329c63138d3e5e96513a871ee4ce4c7c233db34c4889b8181b0e341cf
Patch: recipe/patches/ladybird-net-haiku.patch sha256 30533312835e59f59de27bd9b5dea10810fa68794cf6d0e8ebe2089a7ec812d8

## Text mode (`headless-shot --headless=text`)
- text-news.ycombinator.com.txt — 3834 bytes, full front page (was 0 before fix).
- text-example.org.txt — 1302 bytes (regression check, still works).
- text-danluu.com.txt — 9279 bytes (regression check, still works).

## Screenshot mode (`--headless=screenshot --screenshot-path`)
- news.ycombinator.com.png — 1200x1600, 268 KB, non-blank front page.
- example.org.png — 800x793, 76 KB.

## #71 item 2 — engine-only `--headless=screenshot` produced no PNG
Not a code defect: `--headless=screenshot=/path` is invalid syntax and prints
usage with exit 1. The binary needs `--headless=screenshot --screenshot-path
<path>` (optionally `--screenshot-delay`). With correct flags a PNG is written.
