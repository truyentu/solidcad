// libs/TubeCAD.UI/src/Shell/FusionSvgRenderer.h
#pragma once

#include <QByteArray>
#include <QIcon>
#include <QImage>
#include <QString>

namespace TubeCAD::UI::Detail {

QImage renderSvgBytesToImage(const QByteArray& svgBytes, int pixelSize);
QImage renderSvgResourceToImage(const QString& resourcePath, int pixelSize);
QIcon makeHiDpiIconFrom2xImage(const QImage& img2x, int sizePx);
QIcon buildFallbackFusionIcon(int sizePx);

} // namespace TubeCAD::UI::Detail
