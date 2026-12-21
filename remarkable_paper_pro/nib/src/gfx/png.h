// Minimal PNG writer for screenshots and test output. No zlib dependency:
// pixel data goes in uncompressed ("stored") deflate blocks. Files are
// large (about 10 MB for a full screen) but any viewer opens them.
#pragma once

#include "gfx/canvas.h"

#include <string>

namespace nib {

// Writes `area` of the canvas as 8-bit RGB. Returns false on I/O error.
bool writePng(const Canvas& canvas, const Rect& area, const std::string& path);

} // namespace nib
