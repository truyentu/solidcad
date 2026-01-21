// libs/TubeCAD.UI/include/TubeCAD/UI/Toolbars/SketchToolbar.h
#pragma once

#include <QToolBar>
#include <QActionGroup>

namespace TubeCAD::UI {

/**
 * @brief Toolbar for sketch editing tools
 */
class SketchToolbar : public QToolBar {
    Q_OBJECT

public:
    explicit SketchToolbar(QWidget* parent = nullptr);
    ~SketchToolbar() override = default;

    enum class Tool {
        Select,
        Line,
        Circle,
        Arc,
        Rectangle,
        Point,
        Spline
    };

    Tool currentTool() const { return m_currentTool; }
    void setTool(Tool tool);

signals:
    void toolSelected(Tool tool);
    void exitSketchRequested();

    // Constraint actions
    void addHorizontalConstraint();
    void addVerticalConstraint();
    void addCoincidentConstraint();
    void addPerpendicularConstraint();
    void addParallelConstraint();
    void addEqualConstraint();
    void addFixedConstraint();

    // Dimension actions
    void addLinearDimension();
    void addRadialDimension();
    void addAngularDimension();

private:
    void setupActions();
    void setupDrawingTools();
    void setupConstraintTools();
    void setupDimensionTools();

    Tool m_currentTool = Tool::Select;
    QActionGroup* m_toolGroup = nullptr;

    // Tool actions
    QAction* m_selectAction = nullptr;
    QAction* m_lineAction = nullptr;
    QAction* m_circleAction = nullptr;
    QAction* m_arcAction = nullptr;
};

} // namespace TubeCAD::UI
