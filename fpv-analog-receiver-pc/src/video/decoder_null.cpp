// SPDX-License-Identifier: GPL-3.0-or-later
#include "fpv/video/decoder.hpp"

namespace fpv {

#if !defined(_WIN32) || defined(FPV_HEADLESS)
JpegDecoder MakePlatformJpegDecoder() {
    // No WIC on this platform. Media Foundation / the mock source deliver raw
    // frames here, so the JPEG path is simply unused.
    return {};
}

bool HardwareH264Available() { return false; }
#endif

}  // namespace fpv
