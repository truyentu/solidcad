// libs/TubeCAD.UI/src/Shell/FusionSvgRenderer.cpp
#include "FusionSvgRenderer.h"

#include <QColor>
#include <QFile>
#include <QPainter>
#include <QPainterPath>
#include <QPen>
#include <QPixmap>
#include <QPolygonF>
#include <QRectF>
#include <QXmlStreamAttributes>
#include <QXmlStreamReader>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <vector>

namespace TubeCAD::UI::Detail {

namespace {

bool parseDoubleToken(const QString& s, int& pos, double& out) {
    const int n = s.size();
    while (pos < n && (s[pos].isSpace() || s[pos] == QLatin1Char(','))) ++pos;
    if (pos >= n) return false;

    const int start = pos;
    if (s[pos] == QLatin1Char('+') || s[pos] == QLatin1Char('-')) ++pos;
    bool hasDigit = false;
    while (pos < n && s[pos].isDigit()) { hasDigit = true; ++pos; }
    if (pos < n && s[pos] == QLatin1Char('.')) {
        ++pos;
        while (pos < n && s[pos].isDigit()) { hasDigit = true; ++pos; }
    }
    if (!hasDigit) {
        pos = start;
        return false;
    }
    if (pos < n && (s[pos] == QLatin1Char('e') || s[pos] == QLatin1Char('E'))) {
        int expPos = pos + 1;
        if (expPos < n && (s[expPos] == QLatin1Char('+') || s[expPos] == QLatin1Char('-'))) ++expPos;
        int expDigits = 0;
        while (expPos < n && s[expPos].isDigit()) { ++expPos; ++expDigits; }
        if (expDigits > 0) pos = expPos;
    }

    bool ok = false;
    out = s.mid(start, pos - start).toDouble(&ok);
    return ok && std::isfinite(out);
}

QColor parseColor(const QString& value, double opacity) {
    const QString trimmed = value.trimmed();
    if (trimmed.isEmpty() || trimmed.compare(QStringLiteral("none"), Qt::CaseInsensitive) == 0) return {};
    QColor c(trimmed);
    if (!c.isValid()) return {};
    c.setAlphaF(static_cast<float>(c.alphaF() * std::clamp(opacity, 0.0, 1.0)));
    return c;
}

double attrDouble(const QXmlStreamAttributes& attrs, const char* name, double fallback = 0.0) {
    const QStringView raw = attrs.value(QLatin1String(name));
    if (raw.isEmpty()) return fallback;
    bool ok = false;
    const double val = raw.toDouble(&ok);
    return (ok && std::isfinite(val)) ? val : fallback;
}

void applyPaintStyle(QPainter& painter, const QXmlStreamAttributes& attrs) {
    const double elemOpacity = attrDouble(attrs, "opacity", 1.0);
    const double fillOpacity = attrDouble(attrs, "fill-opacity", 1.0) * elemOpacity;
    const double strokeOpacity = attrDouble(attrs, "stroke-opacity", 1.0) * elemOpacity;

    const QString fillStr = attrs.hasAttribute(QLatin1String("fill"))
        ? attrs.value(QLatin1String("fill")).toString()
        : QStringLiteral("#000000");
    const QColor fillColor = parseColor(fillStr, fillOpacity);
    painter.setBrush(fillColor.isValid() ? QBrush(fillColor) : Qt::NoBrush);

    const QString strokeStr = attrs.value(QLatin1String("stroke")).toString();
    const QColor strokeColor = parseColor(strokeStr, strokeOpacity);
    if (!strokeColor.isValid()) {
        painter.setPen(Qt::NoPen);
        return;
    }

    const double strokeWidth = std::max(0.0, attrDouble(attrs, "stroke-width", 1.0));
    QPen pen(strokeColor, strokeWidth);

    const QString cap = attrs.value(QLatin1String("stroke-linecap")).toString().trimmed();
    if (cap == QLatin1String("round")) {
        pen.setCapStyle(Qt::RoundCap);
    } else if (cap == QLatin1String("square")) {
        pen.setCapStyle(Qt::SquareCap);
    } else {
        pen.setCapStyle(Qt::FlatCap);
    }

    const QString join = attrs.value(QLatin1String("stroke-linejoin")).toString().trimmed();
    if (join == QLatin1String("round")) {
        pen.setJoinStyle(Qt::RoundJoin);
    } else if (join == QLatin1String("bevel")) {
        pen.setJoinStyle(Qt::BevelJoin);
    } else {
        pen.setJoinStyle(Qt::MiterJoin);
    }

    const QString dashStr = attrs.value(QLatin1String("stroke-dasharray")).toString().trimmed();
    if (!dashStr.isEmpty() && dashStr != QLatin1String("none")) {
        QList<qreal> pattern;
        int pos = 0;
        double v = 0.0;
        const double invW = (strokeWidth > 1e-6) ? (1.0 / strokeWidth) : 1.0;
        while (parseDoubleToken(dashStr, pos, v)) {
            pattern.push_back(std::max(0.1, v * invW));
        }
        if (!pattern.isEmpty() && (pattern.size() % 2) != 0) {
            const QList<qreal> copy = pattern;
            pattern.append(copy);
        }
        if (!pattern.isEmpty()) {
            pen.setDashPattern(pattern);
        }
    }

    painter.setPen(pen);
}

QPolygonF parsePointsAttr(const QString& raw) {
    QPolygonF poly;
    int pos = 0;
    double x = 0.0;
    double y = 0.0;
    while (parseDoubleToken(raw, pos, x) && parseDoubleToken(raw, pos, y)) {
        poly.append(QPointF(x, y));
    }
    return poly;
}

QPainterPath parseSvgPath(const QString& d) {
    QPainterPath path;
    int pos = 0;
    const int n = d.size();
    char cmd = 0;
    QPointF curr(0.0, 0.0);
    QPointF startPt(0.0, 0.0);

    while (pos < n) {
        while (pos < n && (d[pos].isSpace() || d[pos] == QLatin1Char(','))) {
            ++pos;
        }
        if (pos >= n) {
            break;
        }

        if (d[pos].isLetter()) {
            cmd = d[pos].toLatin1();
            ++pos;
        } else if (cmd == 0) {
            break;
        }

        switch (cmd) {
            case 'M':
            case 'm': {
                double x = 0.0;
                double y = 0.0;
                if (!parseDoubleToken(d, pos, x) || !parseDoubleToken(d, pos, y)) {
                    return path;
                }
                curr = (cmd == 'm') ? (curr + QPointF(x, y)) : QPointF(x, y);
                startPt = curr;
                path.moveTo(curr);
                cmd = (cmd == 'm') ? 'l' : 'L';
                break;
            }
            case 'L':
            case 'l': {
                double x = 0.0;
                double y = 0.0;
                if (!parseDoubleToken(d, pos, x) || !parseDoubleToken(d, pos, y)) {
                    return path;
                }
                curr = (cmd == 'l') ? (curr + QPointF(x, y)) : QPointF(x, y);
                path.lineTo(curr);
                break;
            }
            case 'H':
            case 'h': {
                double x = 0.0;
                if (!parseDoubleToken(d, pos, x)) {
                    return path;
                }
                curr.setX((cmd == 'h') ? (curr.x() + x) : x);
                path.lineTo(curr);
                break;
            }
            case 'V':
            case 'v': {
                double y = 0.0;
                if (!parseDoubleToken(d, pos, y)) {
                    return path;
                }
                curr.setY((cmd == 'v') ? (curr.y() + y) : y);
                path.lineTo(curr);
                break;
            }
            case 'C':
            case 'c': {
                double x1 = 0, y1 = 0, x2 = 0, y2 = 0, x = 0, y = 0;
                if (!parseDoubleToken(d, pos, x1) || !parseDoubleToken(d, pos, y1) ||
                    !parseDoubleToken(d, pos, x2) || !parseDoubleToken(d, pos, y2) ||
                    !parseDoubleToken(d, pos, x) || !parseDoubleToken(d, pos, y)) {
                    return path;
                }
                const QPointF base = (cmd == 'c') ? curr : QPointF(0.0, 0.0);
                path.cubicTo(base + QPointF(x1, y1), base + QPointF(x2, y2), base + QPointF(x, y));
                curr = base + QPointF(x, y);
                break;
            }
            case 'Q':
            case 'q': {
                double x1 = 0, y1 = 0, x = 0, y = 0;
                if (!parseDoubleToken(d, pos, x1) || !parseDoubleToken(d, pos, y1) ||
                    !parseDoubleToken(d, pos, x) || !parseDoubleToken(d, pos, y)) {
                    return path;
                }
                const QPointF base = (cmd == 'q') ? curr : QPointF(0.0, 0.0);
                path.quadTo(base + QPointF(x1, y1), base + QPointF(x, y));
                curr = base + QPointF(x, y);
                break;
            }
            case 'Z':
            case 'z':
                path.closeSubpath();
                curr = startPt;
                cmd = 0;
                break;
            default:
                return path;
        }
    }
    return path;
}

QRectF parseViewBox(const QXmlStreamAttributes& attrs) {
    const QString vb = attrs.value(QLatin1String("viewBox")).toString();
    int pos = 0;
    double x = 0.0, y = 0.0, w = 24.0, h = 24.0;
    if (parseDoubleToken(vb, pos, x) && parseDoubleToken(vb, pos, y) &&
        parseDoubleToken(vb, pos, w) && parseDoubleToken(vb, pos, h) &&
        std::isfinite(x) && std::isfinite(y) && std::isfinite(w) && std::isfinite(h) &&
        w > 1e-6 && h > 1e-6) {
        return QRectF(x, y, w, h);
    }
    return QRectF(0.0, 0.0, 24.0, 24.0);
}

void drawSvgElement(QPainter& painter, const QStringView tag, const QXmlStreamAttributes& attrs) {
    applyPaintStyle(painter, attrs);

    if (tag == QLatin1String("rect")) {
        const QRectF r(
            attrDouble(attrs, "x", 0.0),
            attrDouble(attrs, "y", 0.0),
            attrDouble(attrs, "width", 0.0),
            attrDouble(attrs, "height", 0.0));
        const double rx = attrDouble(attrs, "rx", 0.0);
        const double ry = attrDouble(attrs, "ry", rx);
        if (rx > 0.0 || ry > 0.0) {
            painter.drawRoundedRect(r, rx, ry);
        } else {
            painter.drawRect(r);
        }
    } else if (tag == QLatin1String("circle")) {
        const double cx = attrDouble(attrs, "cx", 0.0);
        const double cy = attrDouble(attrs, "cy", 0.0);
        const double r = attrDouble(attrs, "r", 0.0);
        painter.drawEllipse(QPointF(cx, cy), r, r);
    } else if (tag == QLatin1String("ellipse")) {
        const double cx = attrDouble(attrs, "cx", 0.0);
        const double cy = attrDouble(attrs, "cy", 0.0);
        const double rx = attrDouble(attrs, "rx", 0.0);
        const double ry = attrDouble(attrs, "ry", 0.0);
        painter.drawEllipse(QPointF(cx, cy), rx, ry);
    } else if (tag == QLatin1String("line")) {
        painter.drawLine(
            QPointF(attrDouble(attrs, "x1", 0.0), attrDouble(attrs, "y1", 0.0)),
            QPointF(attrDouble(attrs, "x2", 0.0), attrDouble(attrs, "y2", 0.0)));
    } else if (tag == QLatin1String("polyline")) {
        painter.drawPolyline(parsePointsAttr(attrs.value(QLatin1String("points")).toString()));
    } else if (tag == QLatin1String("polygon")) {
        painter.drawPolygon(parsePointsAttr(attrs.value(QLatin1String("points")).toString()));
    } else if (tag == QLatin1String("path")) {
        painter.drawPath(parseSvgPath(attrs.value(QLatin1String("d")).toString()));
    }
}

} // namespace

QIcon makeHiDpiIconFrom2xImage(const QImage& img2x, int sizePx) {
    QIcon icon;
    if (img2x.isNull() || sizePx <= 0) {
        return icon;
    }
    const int clampedSize = std::clamp(sizePx, 8, 512);
    const QImage img1x = img2x.scaled(
        clampedSize, clampedSize, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
    QPixmap pm1x = QPixmap::fromImage(img1x);
    pm1x.setDevicePixelRatio(1.0);
    icon.addPixmap(pm1x);

    QPixmap pm2x = QPixmap::fromImage(img2x);
    pm2x.setDevicePixelRatio(2.0);
    icon.addPixmap(pm2x);
    return icon;
}

QImage renderSvgBytesToImage(const QByteArray& svgBytes, int pixelSize) {
    if (pixelSize <= 0 || svgBytes.isEmpty()) {
        return {};
    }
    const int px = std::clamp(pixelSize, 1, 1024);

    QImage image(px, px, QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);

    QPainter painter(&image);
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.setRenderHint(QPainter::SmoothPixmapTransform, true);

    QXmlStreamReader xml(svgBytes);
    bool transformApplied = false;
    bool drewPrimitive = false;

    while (!xml.atEnd()) {
        const auto token = xml.readNext();
        if (token != QXmlStreamReader::StartElement) {
            continue;
        }
        const QStringView tag = xml.name();
        const QXmlStreamAttributes attrs = xml.attributes();
        if (tag == QLatin1String("svg")) {
            if (!transformApplied) {
                const QRectF vb = parseViewBox(attrs);
                painter.scale(px / vb.width(), px / vb.height());
                painter.translate(-vb.left(), -vb.top());
                transformApplied = true;
            }
            continue;
        }
        if (!transformApplied) {
            painter.scale(px / 24.0, px / 24.0);
            transformApplied = true;
        }
        if (tag == QLatin1String("rect") || tag == QLatin1String("circle") ||
            tag == QLatin1String("ellipse") || tag == QLatin1String("line") ||
            tag == QLatin1String("polyline") || tag == QLatin1String("polygon") ||
            tag == QLatin1String("path")) {
            drawSvgElement(painter, tag, attrs);
            drewPrimitive = true;
        }
    }

    painter.end();
    if (xml.hasError() || !drewPrimitive) {
        return {};
    }
    return image;
}

QImage renderSvgResourceToImage(const QString& resourcePath, int pixelSize) {
    if (pixelSize <= 0 || resourcePath.isEmpty()) {
        return {};
    }
    QFile file(resourcePath);
    if (!file.open(QIODevice::ReadOnly)) {
        return {};
    }
    return renderSvgBytesToImage(file.readAll(), pixelSize);
}

QIcon buildFallbackFusionIcon(int sizePx) {
    const int clampedSize = std::clamp(sizePx, 8, 512);
    const int px = clampedSize * 2;
    QImage img2x(px, px, QImage::Format_ARGB32_Premultiplied);
    img2x.fill(Qt::transparent);

    QPainter painter(&img2x);
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.scale(px / 24.0, px / 24.0);

    painter.setBrush(QColor(6, 150, 215, 58));
    painter.setPen(QPen(QColor(6, 150, 215), 1.8, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    painter.drawRoundedRect(QRectF(4.0, 4.0, 16.0, 16.0), 3.0, 3.0);

    painter.setBrush(QColor(107, 114, 128));
    painter.setPen(Qt::NoPen);
    painter.drawEllipse(QPointF(12.0, 12.0), 3.0, 3.0);
    painter.end();

    return makeHiDpiIconFrom2xImage(img2x, clampedSize);
}

} // namespace TubeCAD::UI::Detail
