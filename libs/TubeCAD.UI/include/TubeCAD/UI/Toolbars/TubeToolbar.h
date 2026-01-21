// libs/TubeCAD.UI/include/TubeCAD/UI/Toolbars/TubeToolbar.h
#pragma once

#include <QToolBar>
#include <QDoubleSpinBox>

namespace TubeCAD::UI {

/**
 * @brief Toolbar for tube drawing and editing
 */
class TubeToolbar : public QToolBar {
    Q_OBJECT

public:
    explicit TubeToolbar(QWidget* parent = nullptr);
    ~TubeToolbar() override = default;

    // === State ===
    void setDrawingMode(bool drawing);
    void setEditingMode(bool editing);

    // === Current Parameters ===
    double outerDiameter() const;
    double wallThickness() const;
    double bendRadius() const;
    bool autoArcEnabled() const;

    void setOuterDiameter(double od);
    void setWallThickness(double wt);
    void setBendRadius(double br);
    void setAutoArcEnabled(bool enabled);

signals:
    // Tube creation
    void newTubeRequested();
    void editTubeRequested();
    void finishTubeRequested();
    void cancelTubeRequested();

    // Build operations
    void buildAllRequested();
    void buildSelectedRequested();
    void trimIntersectionsRequested();
    void detectNodesRequested();

    // Parameter changes
    void outerDiameterChanged(double od);
    void wallThicknessChanged(double wt);
    void bendRadiusChanged(double br);
    void autoArcChanged(bool enabled);

    // Export
    void exportBendDataRequested();

private:
    void setupActions();
    void setupParameterWidgets();
    void updateActionStates();

    QAction* m_newTubeAction = nullptr;
    QAction* m_editTubeAction = nullptr;
    QAction* m_finishAction = nullptr;
    QAction* m_cancelAction = nullptr;
    QAction* m_buildAllAction = nullptr;
    QAction* m_trimAction = nullptr;
    QAction* m_autoArcAction = nullptr;

    QDoubleSpinBox* m_odSpinBox = nullptr;
    QDoubleSpinBox* m_wtSpinBox = nullptr;
    QDoubleSpinBox* m_brSpinBox = nullptr;

    bool m_isDrawing = false;
    bool m_isEditing = false;
};

} // namespace TubeCAD::UI
