// libs/TubeCAD.Workspace/src/PngAndFontCodec.h
#pragma once

#include <QByteArray>
#include <QString>
#include <cstdint>
#include <vector>

namespace TubeCAD::Workspace::detail {

QByteArray encodeRgb888ToPng(int width, int height, const std::vector<std::uint8_t>& rgbPixels);
bool decodePngToRgb888(const QByteArray& pngBytes, int& outWidth, int& outHeight, std::vector<std::uint8_t>& outRgb);
void drawSomPillRgb888(std::vector<std::uint8_t>& rgbPixels, int imgW, int imgH,
                       int tileMinX, int tileMinY, int tileMaxX, int tileMaxY,
                       int anchorX, int anchorY, int rectX, int rectY, int rectW, int rectH,
                       const QString& text, bool isTubeOrBody);
void drawViewTitleRgb888(std::vector<std::uint8_t>& rgbPixels, int imgW, int imgH,
                         int x, int y, const QString& title);
void measureSomPillText(const QString& text, int& outW, int& outH);

} // namespace TubeCAD::Workspace::detail
