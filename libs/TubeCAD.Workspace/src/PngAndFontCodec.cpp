// libs/TubeCAD.Workspace/src/PngAndFontCodec.cpp
// Layer 2 Pure-CPU RFC 2083 PNG Encoder/Decoder (qCompress/qUncompress + IEEE 802.3 CRC-32) & 5x7 Set-of-Mark Font (ZERO QtGui/VTK).
#include "PngAndFontCodec.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>

namespace TubeCAD::Workspace::detail {

namespace {

constexpr std::uint8_t kPngSig[8] = {0x89U, 'P', 'N', 'G', '\r', '\n', 0x1AU, '\n'};

const std::array<std::uint32_t, 256>& crc32Table()
{
    static const std::array<std::uint32_t, 256> tbl = []() {
        std::array<std::uint32_t, 256> t{};
        for (std::uint32_t i = 0; i < 256; ++i) {
            std::uint32_t c = i;
            for (int k = 0; k < 8; ++k) {
                c = (c & 1U) ? (0xEDB88320U ^ (c >> 1U)) : (c >> 1U);
            }
            t[i] = c;
        }
        return t;
    }();
    return tbl;
}

std::uint32_t computeCrc32(const std::uint8_t* data, std::size_t len, std::uint32_t seed = 0xFFFFFFFFU)
{
    const auto& tbl = crc32Table();
    std::uint32_t c = seed;
    for (std::size_t i = 0; i < len; ++i) {
        c = tbl[(c ^ data[i]) & 0xFFU] ^ (c >> 8U);
    }
    return c ^ 0xFFFFFFFFU;
}

void appendU32BE(QByteArray& dst, std::uint32_t v)
{
    const char b[4] = {
        static_cast<char>((v >> 24U) & 0xFFU),
        static_cast<char>((v >> 16U) & 0xFFU),
        static_cast<char>((v >> 8U) & 0xFFU),
        static_cast<char>(v & 0xFFU)
    };
    dst.append(b, 4);
}

std::uint32_t readU32BE(const std::uint8_t* p)
{
    return (static_cast<std::uint32_t>(p[0]) << 24U) |
           (static_cast<std::uint32_t>(p[1]) << 16U) |
           (static_cast<std::uint32_t>(p[2]) << 8U) |
           static_cast<std::uint32_t>(p[3]);
}

void appendPngChunk(QByteArray& dst, const char type[4], const QByteArray& payload)
{
    appendU32BE(dst, static_cast<std::uint32_t>(payload.size()));
    const int typeStart = dst.size();
    dst.append(type, 4);
    if (!payload.isEmpty()) dst.append(payload);
    const std::uint32_t crc = computeCrc32(
        reinterpret_cast<const std::uint8_t*>(dst.constData() + typeStart),
        static_cast<std::size_t>(4 + payload.size()));
    appendU32BE(dst, crc);
}

// Compact 5x7 uppercase/digit/symbol bitmap font (each entry = 7 rows of 5 bits, MSB on left)
const std::uint8_t* glyph5x7(char ch)
{
    static const std::uint8_t kSpace[7]  = {0x00,0x00,0x00,0x00,0x00,0x00,0x00};
    static const std::uint8_t kDot[7]    = {0x00,0x00,0x00,0x00,0x00,0x0C,0x0C};
    static const std::uint8_t kDash[7]   = {0x00,0x00,0x00,0x1F,0x00,0x00,0x00};
    static const std::uint8_t kUnder[7]  = {0x00,0x00,0x00,0x00,0x00,0x00,0x1F};
    static const std::uint8_t kDigits[10][7] = {
        {0x0E,0x11,0x13,0x15,0x19,0x11,0x0E}, // 0
        {0x04,0x0C,0x04,0x04,0x04,0x04,0x0E}, // 1
        {0x0E,0x11,0x01,0x06,0x08,0x10,0x1F}, // 2
        {0x1F,0x02,0x04,0x06,0x01,0x11,0x0E}, // 3
        {0x02,0x06,0x0A,0x12,0x1F,0x02,0x02}, // 4
        {0x1F,0x10,0x1E,0x01,0x01,0x11,0x0E}, // 5
        {0x06,0x08,0x10,0x1E,0x11,0x11,0x0E}, // 6
        {0x1F,0x01,0x02,0x04,0x08,0x08,0x08}, // 7
        {0x0E,0x11,0x11,0x0E,0x11,0x11,0x0E}, // 8
        {0x0E,0x11,0x11,0x0F,0x01,0x02,0x0C}  // 9
    };
    static const std::uint8_t kAlpha[26][7] = {
        {0x0E,0x11,0x11,0x1F,0x11,0x11,0x11}, // A
        {0x1E,0x11,0x11,0x1E,0x11,0x11,0x1E}, // B
        {0x0E,0x11,0x10,0x10,0x10,0x11,0x0E}, // C
        {0x1C,0x12,0x11,0x11,0x11,0x12,0x1C}, // D
        {0x1F,0x10,0x10,0x1E,0x10,0x10,0x1F}, // E
        {0x1F,0x10,0x10,0x1E,0x10,0x10,0x10}, // F
        {0x0E,0x11,0x10,0x17,0x11,0x11,0x0F}, // G
        {0x11,0x11,0x11,0x1F,0x11,0x11,0x11}, // H
        {0x0E,0x04,0x04,0x04,0x04,0x04,0x0E}, // I
        {0x07,0x02,0x02,0x02,0x12,0x12,0x0C}, // J
        {0x11,0x12,0x14,0x18,0x14,0x12,0x11}, // K
        {0x10,0x10,0x10,0x10,0x10,0x10,0x1F}, // L
        {0x11,0x1B,0x15,0x15,0x11,0x11,0x11}, // M
        {0x11,0x19,0x15,0x13,0x11,0x11,0x11}, // N
        {0x0E,0x11,0x11,0x11,0x11,0x11,0x0E}, // O
        {0x1E,0x11,0x11,0x1E,0x10,0x10,0x10}, // P
        {0x0E,0x11,0x11,0x11,0x15,0x12,0x0D}, // Q
        {0x1E,0x11,0x11,0x1E,0x14,0x12,0x11}, // R
        {0x0F,0x10,0x10,0x0E,0x01,0x01,0x1E}, // S
        {0x1F,0x04,0x04,0x04,0x04,0x04,0x04}, // T
        {0x11,0x11,0x11,0x11,0x11,0x11,0x0E}, // U
        {0x11,0x11,0x11,0x11,0x11,0x0A,0x04}, // V
        {0x11,0x11,0x11,0x15,0x15,0x1B,0x11}, // W
        {0x11,0x11,0x0A,0x04,0x0A,0x11,0x11}, // X
        {0x11,0x11,0x0A,0x04,0x04,0x04,0x04}, // Y
        {0x1F,0x01,0x02,0x04,0x08,0x10,0x1F}  // Z
    };
    if (ch >= 'a' && ch <= 'z') ch = static_cast<char>(ch - 'a' + 'A');
    if (ch >= '0' && ch <= '9') return kDigits[ch - '0'];
    if (ch >= 'A' && ch <= 'Z') return kAlpha[ch - 'A'];
    if (ch == '.') return kDot;
    if (ch == '-') return kDash;
    if (ch == '_') return kUnder;
    return kSpace;
}

inline void putPixelClamped(std::vector<std::uint8_t>& rgb, int w, int h,
                            int minX, int minY, int maxX, int maxY,
                            int x, int y, std::uint8_t r, std::uint8_t g, std::uint8_t b)
{
    if (x < minX || x > maxX || y < minY || y > maxY || x < 0 || x >= w || y < 0 || y >= h) return;
    const std::size_t idx = (static_cast<std::size_t>(y) * static_cast<std::size_t>(w) + static_cast<std::size_t>(x)) * 3ULL;
    rgb[idx + 0] = r;
    rgb[idx + 1] = g;
    rgb[idx + 2] = b;
}

void drawLineClamped(std::vector<std::uint8_t>& rgb, int w, int h,
                     int minX, int minY, int maxX, int maxY,
                     int x0, int y0, int x1, int y1,
                     std::uint8_t r, std::uint8_t g, std::uint8_t b)
{
    int dx = std::abs(x1 - x0), sx = (x0 < x1) ? 1 : -1;
    int dy = -std::abs(y1 - y0), sy = (y0 < y1) ? 1 : -1;
    int err = dx + dy;
    while (true) {
        putPixelClamped(rgb, w, h, minX, minY, maxX, maxY, x0, y0, r, g, b);
        if (x0 == x1 && y0 == y1) break;
        const int e2 = 2 * err;
        if (e2 >= dy) { err += dy; x0 += sx; }
        if (e2 <= dx) { err += dx; y0 += sy; }
    }
}

void drawText5x7(std::vector<std::uint8_t>& rgb, int w, int h,
                 int minX, int minY, int maxX, int maxY,
                 int x, int y, const QString& text,
                 std::uint8_t r, std::uint8_t g, std::uint8_t b)
{
    const QByteArray lat = text.toLatin1();
    int curX = x;
    for (int i = 0; i < lat.size(); ++i) {
        const std::uint8_t* gRows = glyph5x7(lat[i]);
        for (int ry = 0; ry < 7; ++ry) {
            const std::uint8_t bits = gRows[ry];
            for (int rx = 0; rx < 5; ++rx) {
                if ((bits & (1U << (4 - rx))) != 0U) {
                    putPixelClamped(rgb, w, h, minX, minY, maxX, maxY, curX + rx, y + ry, r, g, b);
                }
            }
        }
        curX += 6;
    }
}

} // namespace

QByteArray encodeRgb888ToPng(int width, int height, const std::vector<std::uint8_t>& rgbPixels)
{
    if (width <= 0 || height <= 0 ||
        rgbPixels.size() != static_cast<std::size_t>(width) * static_cast<std::size_t>(height) * 3ULL) {
        return {};
    }

    const std::size_t rowBytes = static_cast<std::size_t>(width) * 3ULL;
    QByteArray rawScanlines;
    rawScanlines.resize(static_cast<qsizetype>((rowBytes + 1ULL) * static_cast<std::size_t>(height)));
    auto* dst = reinterpret_cast<std::uint8_t*>(rawScanlines.data());
    for (int y = 0; y < height; ++y) {
        *dst++ = 0x00U; // Filter type 0 (None)
        std::memcpy(dst, rgbPixels.data() + static_cast<std::size_t>(y) * rowBytes, rowBytes);
        dst += rowBytes;
    }

    // qCompress prepends a 4-byte big-endian size header before the RFC 1950 zlib stream
    const QByteArray qz = qCompress(rawScanlines, 6);
    if (qz.size() <= 6) return {};
    const QByteArray zlibStream = qz.mid(4);

    QByteArray ihdr;
    appendU32BE(ihdr, static_cast<std::uint32_t>(width));
    appendU32BE(ihdr, static_cast<std::uint32_t>(height));
    const char ihdrTail[5] = {8, 2, 0, 0, 0}; // 8-bit Truecolor RGB, deflate, adaptive filter, non-interlaced
    ihdr.append(ihdrTail, 5);

    QByteArray out;
    out.reserve(64 + zlibStream.size());
    out.append(reinterpret_cast<const char*>(kPngSig), 8);
    appendPngChunk(out, "IHDR", ihdr);
    appendPngChunk(out, "IDAT", zlibStream);
    appendPngChunk(out, "IEND", QByteArray{});
    return out;
}

bool decodePngToRgb888(const QByteArray& pngBytes, int& outWidth, int& outHeight, std::vector<std::uint8_t>& outRgb)
{
    outWidth = 0;
    outHeight = 0;
    outRgb.clear();
    if (pngBytes.size() < 33) return false;
    const auto* raw = reinterpret_cast<const std::uint8_t*>(pngBytes.constData());
    if (std::memcmp(raw, kPngSig, 8) != 0) return false;

    std::size_t pos = 8;
    const std::size_t total = static_cast<std::size_t>(pngBytes.size());
    bool gotIhdr = false, gotIend = false;
    QByteArray idatZlib;

    while (pos + 12 <= total) {
        const std::uint32_t len = readU32BE(raw + pos);
        if (pos + 12ULL + len > total) return false;
        const char* ctype = reinterpret_cast<const char*>(raw + pos + 4);
        const std::uint32_t expectedCrc = readU32BE(raw + pos + 8 + len);
        const std::uint32_t actualCrc = computeCrc32(raw + pos + 4, 4ULL + len);
        if (expectedCrc != actualCrc) return false;

        if (std::memcmp(ctype, "IHDR", 4) == 0) {
            if (len != 13) return false;
            outWidth = static_cast<int>(readU32BE(raw + pos + 8));
            outHeight = static_cast<int>(readU32BE(raw + pos + 12));
            if (outWidth <= 0 || outHeight <= 0 || raw[pos + 16] != 8 || raw[pos + 17] != 2) return false;
            gotIhdr = true;
        } else if (std::memcmp(ctype, "IDAT", 4) == 0) {
            idatZlib.append(reinterpret_cast<const char*>(raw + pos + 8), static_cast<qsizetype>(len));
        } else if (std::memcmp(ctype, "IEND", 4) == 0) {
            gotIend = true;
            break;
        }
        pos += 12ULL + len;
    }

    if (!gotIhdr || !gotIend || idatZlib.isEmpty()) return false;
    const std::uint64_t expectedRawLen =
        static_cast<std::uint64_t>(outHeight) * (static_cast<std::uint64_t>(outWidth) * 3ULL + 1ULL);
    if (expectedRawLen > 0x7FFFFFFFULL) return false;

    QByteArray qzInput;
    appendU32BE(qzInput, static_cast<std::uint32_t>(expectedRawLen));
    qzInput.append(idatZlib);
    const QByteArray inflated = qUncompress(qzInput);
    if (static_cast<std::uint64_t>(inflated.size()) != expectedRawLen) return false;

    outRgb.resize(static_cast<std::size_t>(outWidth) * static_cast<std::size_t>(outHeight) * 3ULL);
    const std::size_t rowBytes = static_cast<std::size_t>(outWidth) * 3ULL;
    const auto* src = reinterpret_cast<const std::uint8_t*>(inflated.constData());
    for (int y = 0; y < outHeight; ++y) {
        if (*src++ != 0x00U) return false; // Filter 0
        std::memcpy(outRgb.data() + static_cast<std::size_t>(y) * rowBytes, src, rowBytes);
        src += rowBytes;
    }
    return true;
}

void measureSomPillText(const QString& text, int& outW, int& outH)
{
    const int n = static_cast<int>(text.size());
    outW = std::max(16, n * 6 + 7);
    outH = 13;
}

void drawSomPillRgb888(std::vector<std::uint8_t>& rgbPixels, int imgW, int imgH,
                       int tileMinX, int tileMinY, int tileMaxX, int tileMaxY,
                       int anchorX, int anchorY, int rectX, int rectY, int rectW, int rectH,
                       const QString& text, bool isTubeOrBody)
{
    const std::uint8_t br = isTubeOrBody ? 250U : 56U;
    const std::uint8_t bg = isTubeOrBody ? 204U : 189U;
    const std::uint8_t bb = isTubeOrBody ? 21U  : 248U;

    const int cx = rectX + rectW / 2;
    const int cy = rectY + rectH / 2;
    if (std::hypot(cx - anchorX, cy - anchorY) > 4.0) {
        drawLineClamped(rgbPixels, imgW, imgH, tileMinX, tileMinY, tileMaxX, tileMaxY,
                        anchorX, anchorY, cx, cy, br, bg, bb);
    }
    for (int dy = -1; dy <= 1; ++dy) {
        for (int dx = -1; dx <= 1; ++dx) {
            putPixelClamped(rgbPixels, imgW, imgH, tileMinX, tileMinY, tileMaxX, tileMaxY,
                            anchorX + dx, anchorY + dy, br, bg, bb);
        }
    }

    for (int y = rectY; y < rectY + rectH; ++y) {
        for (int x = rectX; x < rectX + rectW; ++x) {
            const bool border = (x == rectX || x == rectX + rectW - 1 || y == rectY || y == rectY + rectH - 1);
            if (border) {
                putPixelClamped(rgbPixels, imgW, imgH, tileMinX, tileMinY, tileMaxX, tileMaxY, x, y, br, bg, bb);
            } else {
                putPixelClamped(rgbPixels, imgW, imgH, tileMinX, tileMinY, tileMaxX, tileMaxY, x, y, 17U, 24U, 39U);
            }
        }
    }
    drawText5x7(rgbPixels, imgW, imgH, tileMinX, tileMinY, tileMaxX, tileMaxY,
                rectX + 4, rectY + 3, text, 248U, 250U, 252U);
}

void drawViewTitleRgb888(std::vector<std::uint8_t>& rgbPixels, int imgW, int imgH,
                         int x, int y, const QString& title)
{
    drawText5x7(rgbPixels, imgW, imgH, 0, 0, imgW - 1, imgH - 1, x, y, title, 148U, 163U, 184U);
}

} // namespace TubeCAD::Workspace::detail
