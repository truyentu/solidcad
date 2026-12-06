// src/app/SketchInContextRelationPopup.h
// Floating contextual relation toolbar near cursor [— | ⊥ // = ◎ ≡ ⫼ ⚓ ⤭] with viewport clamp & card avoidance.
#pragma once

#include <TubeCAD/Model/Sketch/SketchRelationOps.h>

#include <QFrame>
#include <QPoint>
#include <QRect>

#include <vector>

class QHBoxLayout;
class QWidget;

class SketchInContextRelationPopup : public QFrame
{
    Q_OBJECT

public:
    explicit SketchInContextRelationPopup(QWidget* parentViewport);
    ~SketchInContextRelationPopup() override = default;

    void applyTheme(bool dark);

    void showNear(const QPoint& anchorLocalPos,
                  const std::vector<TubeCAD::Model::RelationOption>& options,
                  const QRect& avoidRect = QRect());
    void dismiss();

    bool shouldAutoHideForCursor(const QPoint& cursorLocalPos, int thresholdPx = 120) const;
    int optionCount() const noexcept { return m_optionCount; }

signals:
    void relationTriggered(TubeCAD::Model::SketchRelationKind kind);

private:
    QRect computeClampedGeometry(const QPoint& anchorLocalPos, const QRect& avoidRect) const;

    QHBoxLayout* m_layout = nullptr;
    bool m_darkTheme = false;
    int m_optionCount = 0;
};
