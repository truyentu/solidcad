// libs/TubeCAD.UI/src/Toolbars/SketchToolbar.cpp
#include <TubeCAD/UI/Toolbars/SketchToolbar.h>
#include <QAction>

namespace TubeCAD::UI {

SketchToolbar::SketchToolbar(QWidget* parent)
    : QToolBar(tr("Sketch Tools"), parent)
{
    setupActions();
}

void SketchToolbar::setupActions() {
    m_toolGroup = new QActionGroup(this);
    m_toolGroup->setExclusive(true);

    setupDrawingTools();
    addSeparator();
    setupConstraintTools();
    addSeparator();
    setupDimensionTools();
    addSeparator();

    // Exit sketch action
    auto* exitAction = addAction(tr("Exit Sketch"));
    exitAction->setShortcut(Qt::Key_Escape);
    connect(exitAction, &QAction::triggered, this, &SketchToolbar::exitSketchRequested);
}

void SketchToolbar::setupDrawingTools() {
    m_selectAction = addAction(tr("Select"));
    m_selectAction->setCheckable(true);
    m_selectAction->setChecked(true);
    m_selectAction->setShortcut(Qt::Key_S);
    m_toolGroup->addAction(m_selectAction);
    connect(m_selectAction, &QAction::triggered, this, [this]() {
        m_currentTool = Tool::Select;
        emit toolSelected(Tool::Select);
    });

    m_lineAction = addAction(tr("Line"));
    m_lineAction->setCheckable(true);
    m_lineAction->setShortcut(Qt::Key_L);
    m_toolGroup->addAction(m_lineAction);
    connect(m_lineAction, &QAction::triggered, this, [this]() {
        m_currentTool = Tool::Line;
        emit toolSelected(Tool::Line);
    });

    m_circleAction = addAction(tr("Circle"));
    m_circleAction->setCheckable(true);
    m_circleAction->setShortcut(Qt::Key_C);
    m_toolGroup->addAction(m_circleAction);
    connect(m_circleAction, &QAction::triggered, this, [this]() {
        m_currentTool = Tool::Circle;
        emit toolSelected(Tool::Circle);
    });

    m_arcAction = addAction(tr("Arc"));
    m_arcAction->setCheckable(true);
    m_arcAction->setShortcut(Qt::Key_A);
    m_toolGroup->addAction(m_arcAction);
    connect(m_arcAction, &QAction::triggered, this, [this]() {
        m_currentTool = Tool::Arc;
        emit toolSelected(Tool::Arc);
    });

    auto* rectAction = addAction(tr("Rectangle"));
    rectAction->setCheckable(true);
    m_toolGroup->addAction(rectAction);
    connect(rectAction, &QAction::triggered, this, [this]() {
        m_currentTool = Tool::Rectangle;
        emit toolSelected(Tool::Rectangle);
    });

    auto* pointAction = addAction(tr("Point"));
    pointAction->setCheckable(true);
    m_toolGroup->addAction(pointAction);
    connect(pointAction, &QAction::triggered, this, [this]() {
        m_currentTool = Tool::Point;
        emit toolSelected(Tool::Point);
    });
}

void SketchToolbar::setupConstraintTools() {
    auto* hAction = addAction(tr("Horizontal"));
    hAction->setShortcut(Qt::Key_H);
    connect(hAction, &QAction::triggered, this, &SketchToolbar::addHorizontalConstraint);

    auto* vAction = addAction(tr("Vertical"));
    vAction->setShortcut(Qt::Key_V);
    connect(vAction, &QAction::triggered, this, &SketchToolbar::addVerticalConstraint);

    auto* coincidentAction = addAction(tr("Coincident"));
    connect(coincidentAction, &QAction::triggered, this, &SketchToolbar::addCoincidentConstraint);

    auto* perpAction = addAction(tr("Perpendicular"));
    connect(perpAction, &QAction::triggered, this, &SketchToolbar::addPerpendicularConstraint);

    auto* parallelAction = addAction(tr("Parallel"));
    connect(parallelAction, &QAction::triggered, this, &SketchToolbar::addParallelConstraint);

    auto* equalAction = addAction(tr("Equal"));
    connect(equalAction, &QAction::triggered, this, &SketchToolbar::addEqualConstraint);

    auto* fixedAction = addAction(tr("Fixed"));
    connect(fixedAction, &QAction::triggered, this, &SketchToolbar::addFixedConstraint);
}

void SketchToolbar::setupDimensionTools() {
    auto* linearAction = addAction(tr("Linear Dim"));
    connect(linearAction, &QAction::triggered, this, &SketchToolbar::addLinearDimension);

    auto* radialAction = addAction(tr("Radial Dim"));
    connect(radialAction, &QAction::triggered, this, &SketchToolbar::addRadialDimension);

    auto* angularAction = addAction(tr("Angular Dim"));
    connect(angularAction, &QAction::triggered, this, &SketchToolbar::addAngularDimension);
}

void SketchToolbar::setTool(Tool tool) {
    m_currentTool = tool;
    switch (tool) {
        case Tool::Select:
            if (m_selectAction) m_selectAction->setChecked(true);
            break;
        case Tool::Line:
            if (m_lineAction) m_lineAction->setChecked(true);
            break;
        case Tool::Circle:
            if (m_circleAction) m_circleAction->setChecked(true);
            break;
        case Tool::Arc:
            if (m_arcAction) m_arcAction->setChecked(true);
            break;
        default:
            break;
    }
}

} // namespace TubeCAD::UI
