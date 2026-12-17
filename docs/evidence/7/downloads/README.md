<!-- Copyright (c) 2026 Amazon.com and Affiliates. -->
<!-- SPDX-License-Identifier: CC-BY-4.0 -->
# Downloads window (#7 P1) — evidence

Native Downloads window (Cmd+J / `kMsgCmdShowDownloads`), captured on a c9g.8xlarge
Haiku builder (ami-08d98825dd913c94c) running the chrome built from this branch, driven over
the remote app_server desktop (`TARGET_SCREEN=10900`). Downloads were served from a
127.0.0.1-only test server throttled to ~1 MB/s so a 20 MB transfer stays in progress long
enough to capture.

| File | What it shows |
|---|---|
| `01-test-page.png` | Test page with a download link and a plain link, loaded in the chrome. |
| `02-in-progress.png` | Downloads window open while a transfer runs: `big.bin`, `7.5 MiB of 20.0 MiB — 903.4 KiB/s`, live progress bar. |
| `03-completed.png` | Same row after completion: `big.bin`, `Completed — 20.0 MiB` (updated live via the FileDownloader observer). |
| `04-show-in-tracker.png` | Row selected, **Show in Tracker** clicked: Tracker opened `/boot/home/Downloads` showing `big.bin` (20.0 MiB). Open and Show in Tracker enabled; Cancel disabled for a finished download. |
| `05-context-menu.png` | Page context menu on the plain link, including **Download Linked File**. |
| `06-two-downloads-live.png` | A second download started from **Download Linked File** appears as a new row while the window is open: `plain.bin`, `5.7 MiB of 20.0 MiB — 910.2 KiB/s`, alongside the completed `big.bin`. |
| `07-buttons-on-selection.png` | Button state follows the selected row: Open and Show in Tracker enabled for a completed download, Cancel disabled (Cancel is enabled only while a download is active). |

Downloaded files verified on disk under `/boot/home/Downloads` (`big.bin`, `plain.bin`, each 20 MB).
