/**
 * @file SketchToolbar.h
 * @brief Toolbar for sketch mode with drawing and constraint tools
 */

#pragma once

#include <QToolBar>
#include <vector>

class QAction;
class QLabel;

/**
 * @class SketchToolbar
 * @brief Toolbar shown during Sketch editing mode
 *
 * Contains:
 * - Drawing tools: Line, Rectangle, Circle, Arc, Trim, Offset
 * - Constraint tools: Coincident, Horizontal, Vertical, Parallel, Equal, Distance, Angle, Radius, Fix
 * - DOF status display
 */
class SketchToolbar : public QToolBar
{
    Q_OBJECT

public:
    explicit SketchToolbar(QWidget* parent = nullptr);
    ~SketchToolbar() override;

    void updateDOF(int dof);
    void updateConflictDiagnostics(const std::vector<int>& conflictingIds);

signals:
    // Drawing tools
    void lineToolActivated();
    void rectangleToolActivated();
    void circleToolActivated();
    void arcToolActivated();
    void trimToolActivated();
    void offsetToolActivated();
    void smartDimensionToolActivated();

    // Constraint tools
    void coincidentConstraint();
    void horizontalConstraint();
    void verticalConstraint();
    void parallelConstraint();
    void perpendicularConstraint();
    void equalConstraint();
    void tangentConstraint();
    void distanceConstraint();
    void angleConstraint();
    void radiusConstraint();
    void fixConstraint();

    // Sketch operations
    void closeSketch();

private:
    void setupDrawingTools();
    void setupConstraintTools();
    void setupSketchOperations();

    // Drawing tools
    QAction* m_lineAction;
    QAction* m_rectangleAction;
    QAction* m_circleAction;
    QAction* m_arcAction;
    QAction* m_trimAction;
    QAction* m_offsetAction;
    QAction* m_smartDimensionAction;

    // Constraint tools
    QAction* m_coincidentAction;
    QAction* m_horizontalAction;
    QAction* m_verticalAction;
    QAction* m_parallelAction;
    QAction* m_perpendicularAction;
    QAction* m_equalAction;
    QAction* m_tangentAction;
    QAction* m_distanceAction;
    QAction* m_angleAction;
    QAction* m_radiusAction;
    QAction* m_fixAction;

    // Sketch operations
    QAction* m_closeAction;

    // Status
    QLabel* m_dofLabel;
};
