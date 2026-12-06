// libs/TubeCAD.UI/include/TubeCAD/UI/Widgets/SheetFlatPatternCanvas2D.h
// Layer-4 1:1 2D Flat Pattern vector canvas (5 DXF layers, BBox, Grain Dir, DFM rings, 2-way sync).
#pragma once

#include <QPointF>
#include <QString>
#include <QWidget>

#include <vector>

namespace TubeCAD::UI {

struct FlatBendLineView {
    int bendId = 0;
    int sequenceOrder = 1;
    bool isBendUp = true;
    bool isRip = false;
    double angleDeg = 90.0;
    double insideRadiusMm = 2.0;
    double kFactor = 0.42;
    double bendAllowanceMm = 0.0;
    QPointF p0;
    QPointF p1;
    bool hasDfmAlert = false;
    QString dfmShortTag;
};

struct FlatDfmMarkerView {
    int violationIndex = 0;
    int bendId = -1;
    bool isError = true;
    QPointF posMm;
    QString shortTag;
};

struct FlatPatternCanvasData {
    bool valid = false;
    double minX = 0.0;
    double minY = 0.0;
    double maxX = 0.0;
    double maxY = 0.0;
    double blankLengthMm = 0.0;
    double blankWidthMm = 0.0;
    double grainDirectionDeg = 0.0;
    bool hasSelfIntersection = false;

    std::vector<QPointF> outerBoundaryCCW;
    std::vector<std::vector<QPointF>> innerCutLoopsCW;
    std::vector<std::vector<QPointF>> etchPolylines;
    std::vector<std::vector<QPointF>> flangePolygons;
    std::vector<FlatBendLineView> bendLines;
    std::vector<FlatDfmMarkerView> dfmMarkers;
};

class SheetFlatPatternCanvas2D final : public QWidget {
    Q_OBJECT

public:
    explicit SheetFlatPatternCanvas2D(QWidget* parent = nullptr);

    void setFlatPatternData(const FlatPatternCanvasData& data);
    const FlatPatternCanvasData& flatPatternData() const noexcept { return m_data; }

    void setSelectedBendId(int bendId);
    int selectedBendId() const noexcept { return m_selectedBendId; }

    void setDarkTheme(bool dark);
    bool isDarkTheme() const noexcept { return m_darkTheme; }

    void resetView();
    void focusPoint2D(const QPointF& ptMm);
    double zoomFactor() const noexcept { return m_zoom; }

signals:
    void bendLineClicked(int bendId);
    void dfmMarkerClicked(int violationIndex);

protected:
    void paintEvent(QPaintEvent* event) override;
    void wheelEvent(QWheelEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void mouseDoubleClickEvent(QMouseEvent* event) override;

private:
    QPointF worldToScreen(const QPointF& worldMm) const;
    QPointF screenToWorld(const QPointF& screenPx) const;
    double computeFitScale() const;
    int hitTestBendLine(const QPointF& screenPx) const;
    int hitTestDfmMarker(const QPointF& screenPx) const;

    FlatPatternCanvasData m_data;
    int m_selectedBendId = -1;
    bool m_darkTheme = false;
    double m_zoom = 1.0;
    QPointF m_panOffsetPx;
    bool m_panning = false;
    QPoint m_lastMousePos;
};

} // namespace TubeCAD::UI
