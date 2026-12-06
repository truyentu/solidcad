/**
 * @file SketchToolbar.cpp
 * @brief Toolbar for sketch mode implementation
 */

#include "SketchToolbar.h"

#include <QAction>
#include <QLabel>
#include <QActionGroup>
#include <QStringList>

SketchToolbar::SketchToolbar(QWidget* parent)
    : QToolBar(tr("Sketch Tools"), parent)
    , m_lineAction(nullptr)
    , m_rectangleAction(nullptr)
    , m_circleAction(nullptr)
    , m_arcAction(nullptr)
    , m_trimAction(nullptr)
    , m_offsetAction(nullptr)
    , m_smartDimensionAction(nullptr)
    , m_coincidentAction(nullptr)
    , m_horizontalAction(nullptr)
    , m_verticalAction(nullptr)
    , m_parallelAction(nullptr)
    , m_perpendicularAction(nullptr)
    , m_equalAction(nullptr)
    , m_tangentAction(nullptr)
    , m_distanceAction(nullptr)
    , m_angleAction(nullptr)
    , m_radiusAction(nullptr)
    , m_fixAction(nullptr)
    , m_closeAction(nullptr)
    , m_dofLabel(nullptr)
{
    setObjectName("SketchToolbar");
    setupDrawingTools();
    addSeparator();
    setupConstraintTools();
    addSeparator();
    setupSketchOperations();
}

SketchToolbar::~SketchToolbar() = default;

void SketchToolbar::setupDrawingTools()
{
    // Create action group for exclusive selection
    QActionGroup* drawingGroup = new QActionGroup(this);
    drawingGroup->setExclusive(true);

    // Line tool
    m_lineAction = new QAction(tr("Line"), this);
    m_lineAction->setToolTip(tr("Draw line segments (L)"));
    m_lineAction->setShortcut(QKeySequence(Qt::Key_L));
    m_lineAction->setCheckable(true);
    drawingGroup->addAction(m_lineAction);
    addAction(m_lineAction);
    connect(m_lineAction, &QAction::triggered, this, &SketchToolbar::lineToolActivated);

    // Rectangle tool
    m_rectangleAction = new QAction(tr("Rect"), this);
    m_rectangleAction->setToolTip(tr("Draw rectangle (R)"));
    m_rectangleAction->setShortcut(QKeySequence(Qt::Key_R));
    m_rectangleAction->setCheckable(true);
    drawingGroup->addAction(m_rectangleAction);
    addAction(m_rectangleAction);
    connect(m_rectangleAction, &QAction::triggered, this, &SketchToolbar::rectangleToolActivated);

    // Circle tool
    m_circleAction = new QAction(tr("Circle"), this);
    m_circleAction->setToolTip(tr("Draw circle (C)"));
    m_circleAction->setShortcut(QKeySequence(Qt::Key_C));
    m_circleAction->setCheckable(true);
    drawingGroup->addAction(m_circleAction);
    addAction(m_circleAction);
    connect(m_circleAction, &QAction::triggered, this, &SketchToolbar::circleToolActivated);

    // Arc tool
    m_arcAction = new QAction(tr("Arc"), this);
    m_arcAction->setToolTip(tr("Draw arc (A)"));
    m_arcAction->setShortcut(QKeySequence(Qt::Key_A));
    m_arcAction->setCheckable(true);
    drawingGroup->addAction(m_arcAction);
    addAction(m_arcAction);
    connect(m_arcAction, &QAction::triggered, this, &SketchToolbar::arcToolActivated);

    // Trim tool
    m_trimAction = new QAction(tr("Trim"), this);
    m_trimAction->setToolTip(tr("Trim entities (T)"));
    m_trimAction->setShortcut(QKeySequence(Qt::Key_T));
    m_trimAction->setCheckable(true);
    drawingGroup->addAction(m_trimAction);
    addAction(m_trimAction);
    connect(m_trimAction, &QAction::triggered, this, &SketchToolbar::trimToolActivated);

    // Offset tool
    m_offsetAction = new QAction(tr("Offset"), this);
    m_offsetAction->setToolTip(tr("Offset entities (O)"));
    m_offsetAction->setShortcut(QKeySequence(Qt::Key_O));
    m_offsetAction->setCheckable(true);
    drawingGroup->addAction(m_offsetAction);
    addAction(m_offsetAction);
    connect(m_offsetAction, &QAction::triggered, this, &SketchToolbar::offsetToolActivated);

    // Smart Dimension tool
    m_smartDimensionAction = new QAction(tr("Dimension"), this);
    m_smartDimensionAction->setToolTip(tr("Smart Dimension - add dimensional constraints (D)"));
    m_smartDimensionAction->setShortcut(QKeySequence(Qt::SHIFT | Qt::Key_D));
    m_smartDimensionAction->setCheckable(true);
    drawingGroup->addAction(m_smartDimensionAction);
    addAction(m_smartDimensionAction);
    connect(m_smartDimensionAction, &QAction::triggered, this, &SketchToolbar::smartDimensionToolActivated);
}

void SketchToolbar::setupConstraintTools()
{
    // Coincident
    m_coincidentAction = new QAction(tr("Coinc"), this);
    m_coincidentAction->setToolTip(tr("Coincident constraint - make points coincide"));
    addAction(m_coincidentAction);
    connect(m_coincidentAction, &QAction::triggered, this, &SketchToolbar::coincidentConstraint);

    // Horizontal
    m_horizontalAction = new QAction(tr("Horiz"), this);
    m_horizontalAction->setToolTip(tr("Horizontal constraint (H)"));
    m_horizontalAction->setShortcut(QKeySequence(Qt::Key_H));
    addAction(m_horizontalAction);
    connect(m_horizontalAction, &QAction::triggered, this, &SketchToolbar::horizontalConstraint);

    // Vertical
    m_verticalAction = new QAction(tr("Vert"), this);
    m_verticalAction->setToolTip(tr("Vertical constraint (V)"));
    m_verticalAction->setShortcut(QKeySequence(Qt::Key_V));
    addAction(m_verticalAction);
    connect(m_verticalAction, &QAction::triggered, this, &SketchToolbar::verticalConstraint);

    // Parallel
    m_parallelAction = new QAction(tr("Para"), this);
    m_parallelAction->setToolTip(tr("Parallel constraint"));
    addAction(m_parallelAction);
    connect(m_parallelAction, &QAction::triggered, this, &SketchToolbar::parallelConstraint);

    // Perpendicular
    m_perpendicularAction = new QAction(tr("Perp"), this);
    m_perpendicularAction->setToolTip(tr("Perpendicular constraint"));
    addAction(m_perpendicularAction);
    connect(m_perpendicularAction, &QAction::triggered, this, &SketchToolbar::perpendicularConstraint);

    // Equal
    m_equalAction = new QAction(tr("Equal"), this);
    m_equalAction->setToolTip(tr("Equal constraint (E)"));
    m_equalAction->setShortcut(QKeySequence(Qt::Key_E));
    addAction(m_equalAction);
    connect(m_equalAction, &QAction::triggered, this, &SketchToolbar::equalConstraint);

    // Tangent
    m_tangentAction = new QAction(tr("Tangent"), this);
    m_tangentAction->setToolTip(tr("Tangent constraint (Line-Circle, Line-Arc, Circle-Circle)"));
    addAction(m_tangentAction);
    connect(m_tangentAction, &QAction::triggered, this, &SketchToolbar::tangentConstraint);

    // Distance
    m_distanceAction = new QAction(tr("Dist"), this);
    m_distanceAction->setToolTip(tr("Distance/Length constraint (D)"));
    m_distanceAction->setShortcut(QKeySequence(Qt::Key_D));
    addAction(m_distanceAction);
    connect(m_distanceAction, &QAction::triggered, this, &SketchToolbar::distanceConstraint);

    // Angle
    m_angleAction = new QAction(tr("Angle"), this);
    m_angleAction->setToolTip(tr("Angle constraint"));
    addAction(m_angleAction);
    connect(m_angleAction, &QAction::triggered, this, &SketchToolbar::angleConstraint);

    // Radius
    m_radiusAction = new QAction(tr("Radius"), this);
    m_radiusAction->setToolTip(tr("Radius constraint"));
    addAction(m_radiusAction);
    connect(m_radiusAction, &QAction::triggered, this, &SketchToolbar::radiusConstraint);

    // Fix
    m_fixAction = new QAction(tr("Fix"), this);
    m_fixAction->setToolTip(tr("Fix point/entity position (F)"));
    m_fixAction->setShortcut(QKeySequence(Qt::Key_F));
    addAction(m_fixAction);
    connect(m_fixAction, &QAction::triggered, this, &SketchToolbar::fixConstraint);
}

void SketchToolbar::setupSketchOperations()
{
    // DOF label
    m_dofLabel = new QLabel(tr("DOF: ?"), this);
    m_dofLabel->setStyleSheet("QLabel { font-weight: bold; padding: 0 8px; }");
    addWidget(m_dofLabel);

    addSeparator();

    // Close Sketch
    m_closeAction = new QAction(tr("Close Sketch"), this);
    m_closeAction->setToolTip(tr("Close sketch and return to 3D mode"));
    m_closeAction->setShortcut(QKeySequence(Qt::Key_Return));
    addAction(m_closeAction);
    connect(m_closeAction, &QAction::triggered, this, &SketchToolbar::closeSketch);
}

void SketchToolbar::updateDOF(int dof)
{
    if (m_dofLabel) {
        if (dof == 0) {
            m_dofLabel->setText(tr("DOF: 0 (Fully constrained)"));
            m_dofLabel->setStyleSheet("QLabel { font-weight: bold; padding: 0 8px; color: green; }");
        } else if (dof < 0) {
            m_dofLabel->setText(tr("DOF: %1 (Over-constrained)").arg(dof));
            m_dofLabel->setStyleSheet("QLabel { font-weight: bold; padding: 0 8px; color: red; }");
        } else {
            m_dofLabel->setText(tr("DOF: %1").arg(dof));
            m_dofLabel->setStyleSheet("QLabel { font-weight: bold; padding: 0 8px; color: orange; }");
        }
    }
}

void SketchToolbar::updateConflictDiagnostics(const std::vector<int>& conflictingIds)
{
    if (!m_dofLabel || conflictingIds.empty()) {
        return;
    }
    QStringList ids;
    for (int id : conflictingIds) {
        ids << QStringLiteral("#%1").arg(id);
    }
    m_dofLabel->setText(tr("Conflict: %1").arg(ids.join(QStringLiteral(", "))));
    m_dofLabel->setStyleSheet("QLabel { font-weight: bold; padding: 0 8px; color: #ff4d4f; }");
}
