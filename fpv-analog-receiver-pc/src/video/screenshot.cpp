// SPDX-License-Identifier: GPL-3.0-or-later
#include "fpv/video/decoder.hpp"

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace fpv {
namespace {

std::uint32_t Crc32(const std::uint8_t* data, std::size_t n) {
    static std::uint32_t table[256]{};
    static bool ready = false;
    if (!ready) {
        for (std::uint32_t i = 0; i < 256; ++i) {
            std::uint32_t c = i;
            for (int k = 0; k < 8; ++k) c = (c & 1) ? (0xEDB88320u ^ (c >> 1)) : (c >> 1);
            table[i] = c;
        }
        ready = true;
    }
    std::uint32_t c = 0xFFFFFFFFu;
    for (std::size_t i = 0; i < n; ++i) c = table[(c ^ data[i]) & 0xFFu] ^ (c >> 8);
    return c ^ 0xFFFFFFFFu;
}

void PutBE32(std::vector<std::uint8_t>& v, std::uint32_t x) {
    v.push_back(static_cast<std::uint8_t>(x >> 24));
    v.push_back(static_cast<std::uint8_t>(x >> 16));
    v.push_back(static_cast<std::uint8_t>(x >> 8));
    v.push_back(static_cast<std::uint8_t>(x));
}

void AppendChunk(std::vector<std::uint8_t>& out, const char type[4],
                 const std::uint8_t* data, std::size_t n) {
    PutBE32(out, static_cast<std::uint32_t>(n));
    std::vector<std::uint8_t> crcInput;
    crcInput.reserve(4 + n);
    for (int i = 0; i < 4; ++i) crcInput.push_back(static_cast<std::uint8_t>(type[i]));
    for (std::size_t i = 0; i < n; ++i) crcInput.push_back(data[i]);
    for (int i = 0; i < 4; ++i) out.push_back(static_cast<std::uint8_t>(type[i]));
    for (std::size_t i = 0; i < n; ++i) out.push_back(data[i]);
    PutBE32(out, Crc32(crcInput.data(), crcInput.size()));
}

std::uint32_t Adler32(const std::uint8_t* data, std::size_t n) {
    std::uint32_t a = 1, b = 0;
    for (std::size_t i = 0; i < n; ++i) {
        a = (a + data[i]) % 65521;
        b = (b + a) % 65521;
    }
    return (b << 16) | a;
}

/// Dependency-free PNG writer (uncompressed DEFLATE stored blocks).
/// Avoids shipping zlib/stb/WIC just for the F12 screenshot key.
bool WritePng(const std::string& path, const std::uint8_t* bgra, std::uint32_t w,
              std::uint32_t h, std::uint32_t stride) {
    if (!bgra || w == 0 || h == 0) return false;
    if (stride == 0) stride = w * 4;

    std::vector<std::uint8_t> raw;
    raw.reserve(static_cast<std::size_t>(h) * (1 + w * 4));
    for (std::uint32_t y = 0; y < h; ++y) {
        raw.push_back(0);  // filter type: None
        const std::uint8_t* row = bgra + static_cast<std::size_t>(y) * stride;
        for (std::uint32_t x = 0; x < w; ++x) {
            raw.push_back(row[x * 4 + 2]);  // R
            raw.push_back(row[x * 4 + 1]);  // G
            raw.push_back(row[x * 4 + 0]);  // B
            raw.push_back(row[x * 4 + 3]);  // A
        }
    }

    std::vector<std::uint8_t> zlib{0x78, 0x01};
    constexpr std::size_t kBlock = 65535;
    for (std::size_t offset = 0; offset < raw.size(); offset += kBlock) {
        const std::size_t len = std::min(kBlock, raw.size() - offset);
        const bool last = (offset + len >= raw.size());
        zlib.push_back(last ? 1 : 0);  // BFINAL, BTYPE = 00 (stored)
        zlib.push_back(static_cast<std::uint8_t>(len & 0xFF));
        zlib.push_back(static_cast<std::uint8_t>((len >> 8) & 0xFF));
        zlib.push_back(static_cast<std::uint8_t>((~len) & 0xFF));
        zlib.push_back(static_cast<std::uint8_t>(((~len) >> 8) & 0xFF));
        zlib.insert(zlib.end(), raw.begin() + static_cast<std::ptrdiff_t>(offset),
                    raw.begin() + static_cast<std::ptrdiff_t>(offset + len));
    }
    PutBE32(zlib, Adler32(raw.data(), raw.size()));

    std::uint8_t ihdr[13];
    const auto put = [&](int at, std::uint32_t v) {
        ihdr[at] = static_cast<std::uint8_t>(v >> 24);
        ihdr[at + 1] = static_cast<std::uint8_t>(v >> 16);
        ihdr[at + 2] = static_cast<std::uint8_t>(v >> 8);
        ihdr[at + 3] = static_cast<std::uint8_t>(v);
    };
    put(0, w);
    put(4, h);
    ihdr[8] = 8;   // bit depth
    ihdr[9] = 6;   // RGBA
    ihdr[10] = 0;  // compression
    ihdr[11] = 0;  // filter
    ihdr[12] = 0;  // interlace

    std::vector<std::uint8_t> png = {0x89, 'P', 'N', 'G', 0x0D, 0x0A, 0x1A, 0x0A};
    AppendChunk(png, "IHDR", ihdr, sizeof(ihdr));
    AppendChunk(png, "IDAT", zlib.data(), zlib.size());
    AppendChunk(png, "IEND", nullptr, 0);

    std::ofstream f(path, std::ios::binary | std::ios::trunc);
    if (!f) return false;
    f.write(reinterpret_cast<const char*>(png.data()),
            static_cast<std::streamsize>(png.size()));
    return f.good();
}

}  // namespace

bool SaveScreenshot(const std::string& path, const std::uint8_t* bgra, std::uint32_t width,
                    std::uint32_t height, std::uint32_t stride) {
    std::error_code ec;
    const auto parent = std::filesystem::path(path).parent_path();
    if (!parent.empty()) std::filesystem::create_directories(parent, ec);
    return WritePng(path, bgra, width, height, stride);
}

}  // namespace fpv
