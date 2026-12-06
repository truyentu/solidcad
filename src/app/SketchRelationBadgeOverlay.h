// src/app/SketchRelationBadgeOverlay.h
// Interactive screen-space relation badge overlay: hover highlights linked entities, click selects & Delete removes 1 constraint.
#pragma once

#include <QPoint>
#include <QRect>
#include <QString>
#include <QWidget>

#include <functional>
#include <vector>

namespace TubeCAD::Model {
class Sketch;
}

class SketchRelationBadgeOverlay : public QWidget
{
    Q_OBJECT

public:
    struct BadgeItem {
        int constraintId = -1;
        std::vector<int> entityIds;
        QRect hitRect;
        QString glyph;
        QString tooltip;
        bool conflicting = false;
    };

    using Project2DFn = std::function<bool(double u, double v, QPoint& outQtPos)>;

    explicit SketchRelationBadgeOverlay(QWidget* parentViewport);
    ~SketchRelationBadgeOverlay() override = default;

    void applyTheme(bool dark);
    void setBadgesVisible(bool visible);
    bool badgesVisible() const noexcept { return m_badgesVisible; }

    void refreshFromSketch(const TubeCAD::Model::Sketch& sketch, const Project2DFn& project2D);
    void clearBadges();

    int badgeCount() const noexcept { return static_cast<int>(m_badges.size()); }
    int selectedConstraintId() const noexcept { return m_selectedConstraintId; }
    int hoveredConstraintId() const noexcept { return m_hoveredConstraintId; }
    int hitTestConstraintAt(const QPoint& qtLocalPos) const;
    QRect badgeRectForConstraint(int constraintId) const;
    bool selectConstraint(int constraintId);
    bool triggerDeleteSelected();

signals:
    void badgeHovered(int constraintId, const std::vector<int>& linkedEntityIds);
    void badgeSelected(int constraintId, const std::vector<int>& linkedEntityIds);
    void deleteConstraintRequested(int constraintId);

protected:
    void paintEvent(QPaintEvent* event) override;
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    const BadgeItem* findBadgeById(int constraintId) const;

    std::vector<BadgeItem> m_badges;
    bool m_badgesVisible = true;
    bool m_darkTheme = false;
    int m_hoveredConstraintId = -1;
    int m_selectedConstraintId = -1;
};
