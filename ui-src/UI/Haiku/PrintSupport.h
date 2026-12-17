/*
 * Copyright (c) 2026, the DeBeOS developers
 *
 * SPDX-License-Identifier: BSD-2-Clause
 */

#pragma once

namespace Ladybird {

// Print the image file at `image_path` (a PNG produced by the engine's full-document screenshot API) using Haiku's
// Print Kit. It shows the native Page Setup and Print panels, scales the image to the printable page width and
// paginates it down the document, honouring the page range the user picks. Must be called on a BLooper thread
// (BrowserWindow's looper): BPrintJob's panels run a nested modal loop and DrawView needs a window-attached view.
//
// Why an image and not the document itself: upstream LibWeb/LibWebView at 90998c5d has no print path. Window.print()
// is a [FIXME] no-op in HTML/Window.idl, there is no print-to-PDF export and no paginated print layout, and UI/Qt has
// no print handler either. The only real engine output is take_screenshot(ScreenshotType::Full), so printing is the
// rendered page image paginated onto paper.
//
// Returns true when a job was committed, false if the image could not be loaded or the user cancelled a panel.
bool print_image_file(char const* image_path, char const* job_name);

}
