// libs/TubeCAD.UI/include/TubeCAD/UI/Shell/EngineeringStatusBarV2.h
// Desktop UI Shell v2.1 (UI2-S5): Single 26px Bottom Engineering Status Bar.
#pragma once

#include <QFrame>
#include <QString>

class QButtonGroup;
class QLabel;
class QToolButton;

namespace TubeCAD::UI {

class EngineeringStatusBarV2 final : public QFrame {
    Q_OBJECT
public:
    enum SelectionFilter {
        FilterAll = 0,
        FilterFace = 1,
        FilterEdge = 2,
        FilterBody = 3
    };

    explicit EngineeringStatusBarV2(QWidget* parent = nullptr);

    void setPromptText(const QString& text, bool accentActive = false);
    QString promptText() const;

    void setInstantMeasureText(const QString& text);
    QString instantMeasureText() const;

    void setSelectionFilter(int filterMode);
    int selectionFilter() const { return m_filterMode; }

    void setCursorCoords(double xMm, double yMm, double zMm, bool valid = true);
    QString cursorCoordsText() const;

    void setSketchDofState(bool inSketch, int dof, bool hasConflict = false);
    QString sketchDofText() const;

    void setPolygonStatus(const QString& text);
    QString polygonStatus() const;

    void setUnitBadge(const QString& unitText);
    QString unitBadge() const;

signals:
    void selectionFilterChanged(int filterMode);
    void unitsClicked();

private:
    QLabel* m_statusDot = nullptr;
    QLabel* m_promptLabel = nullptr;
    QLabel* m_instantMeasureBadge = nullptr;
    QButtonGroup* m_filterGroup = nullptr;
    QToolButton* m_filterBtns[4] = {nullptr, nullptr, nullptr, nullptr};
    QLabel* m_coordsLabel = nullptr;
    QLabel* m_dofPill = nullptr;
    QLabel* m_polygonLabel = nullptr;
    QToolButton* m_unitBtn = nullptr;
    int m_filterMode = FilterAll;
};

} // namespace TubeCAD::UI
