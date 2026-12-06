/**
 * @file PlaneContextToolbar.cpp
 * @brief Implements SolidWorks-inspired floating quick-action bar with automatic anti-overlap below Breadcrumbs
 */

#include "PlaneContextToolbar.h"

#include <QEvent>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QTimer>

#include <algorithm>

PlaneContextToolbar::PlaneContextToolbar(QWidget* viewportParent)
    : QFrame(viewportParent)
    , m_viewport(viewportParent)
{
    setObjectName(QStringLiteral("swPlaneContextToolbar"));
    setFrameShape(QFrame::StyledPanel);
    setAttribute(Qt::WA_StyledBackground, true);
    setStyleSheet(QStringLiteral(
        "#swPlaneContextToolbar {"
        "  background-color: rgba(15, 23, 42, 242);"
        "  border: 1.5px solid #38BDF8;"
        "  border-radius: 8px;"
        "}"
        "#swPlaneContextToolbar QLabel {"
        "  background-color: transparent;"
        "  border: none;"
        "}"
        "QLabel#swPlaneBadge {"
        "  background-color: rgba(56, 189, 248, 32);"
        "  border: 1px solid rgba(56, 189, 248, 95);"
        "  border-radius: 4px;"
        "  color: #7DD3FC; font-weight: 800; font-size: 11.5px; padding: 3px 8px;"
        "}"
        "QPushButton {"
        "  background-color: #1E293B; color: #F8FAFC; border: 1px solid #334155;"
        "  border-radius: 5px; padding: 4px 10px; font-weight: 600; font-size: 11.5px;"
        "}"
        "QPushButton:hover { background-color: #0284C7; color: #FFFFFF; border-color: #7DD3FC; }"
        "QPushButton#swPrimarySketchBtn {"
        "  background-color: #0284C7; color: #FFFFFF; border: 1px solid #7DD3FC; font-weight: 700;"
        "}"
        "QPushButton#swPrimarySketchBtn:hover { background-color: #0369A1; }"));

    auto* row = new QHBoxLayout(this);
    row->setContentsMargins(10, 5, 10, 5);
    row->setSpacing(6);

    m_planeBadge = new QLabel(QStringLiteral("Plane"), this);
    m_planeBadge->setObjectName(QStringLiteral("swPlaneBadge"));
    row->addWidget(m_planeBadge);

    m_primaryBtn = new QPushButton(tr("Sketch"), this);
    m_primaryBtn->setObjectName(QStringLiteral("swPrimarySketchBtn"));
    m_primaryBtn->setToolTip(tr("Create or Edit 2D Sketch (SOLIDWORKS context workflow)"));
    connect(m_primaryBtn, &QPushButton::clicked, this, [this]() {
        if (m_mode == TargetMode::SolidEdge) emit solidEdgeInstantModeRequested(0);
        else if (m_mode == TargetMode::SolidFace) emit solidFaceSketchRequested();
        else if (m_mode == TargetMode::Sketch && m_sketchId >= 0) emit sketchEditRequested(m_sketchId);
        else if (m_mode == TargetMode::Plane && m_planeId != 0) emit sketchRequested(m_planeId);
    });
    row->addWidget(m_primaryBtn);

    m_extrudeBtn = new QPushButton(tr("Extrude"), this);
    m_extrudeBtn->setToolTip(tr("Boss Extrude this Sketch into a 3D Solid"));
    connect(m_extrudeBtn, &QPushButton::clicked, this, [this]() {
        if (m_mode == TargetMode::SolidEdge) emit solidEdgeInstantModeRequested(1);
        else if (m_mode == TargetMode::Sketch && m_sketchId >= 0) emit sketchExtrudeRequested(m_sketchId);
    });
    row->addWidget(m_extrudeBtn);

    m_cutBtn = new QPushButton(tr("Cut"), this);
    m_cutBtn->setToolTip(tr("Cut Extrude this Sketch through an active 3D Solid"));
    connect(m_cutBtn, &QPushButton::clicked, this, [this]() {
        if (m_mode == TargetMode::SolidEdge) emit solidEdgeInstantModeRequested(2);
        else if (m_mode == TargetMode::Sketch && m_sketchId >= 0) emit sketchCutRequested(m_sketchId);
    });
    row->addWidget(m_cutBtn);

    m_normalBtn = new QPushButton(tr("Normal To (Ctrl+8)"), this);
    m_normalBtn->setToolTip(tr("Align camera perpendicular to this plane, face, or sketch (Ctrl+8)"));
    connect(m_normalBtn, &QPushButton::clicked, this, [this]() {
        if (m_mode == TargetMode::SolidFace) emit solidFaceNormalToRequested();
        else if (m_mode == TargetMode::Sketch && m_sketchId >= 0) emit sketchNormalToRequested(m_sketchId);
        else if (m_mode == TargetMode::Plane && m_planeId != 0) emit normalToRequested(m_planeId);
    });
    row->addWidget(m_normalBtn);

    m_sliceBtn = new QPushButton(tr("Slice STL"), this);
    m_sliceBtn->setToolTip(tr("Slice STL scan along this exact plane to inspect cross-section contour"));
    connect(m_sliceBtn, &QPushButton::clicked, this, [this]() {
        if (m_mode == TargetMode::SolidFace) emit solidFaceSliceStlRequested();
        else if (m_mode == TargetMode::Plane && m_planeId != 0) emit sliceStlRequested(m_planeId);
    });
    row->addWidget(m_sliceBtn);

    m_hideBtn = new QPushButton(tr("Hide"), this);
    m_hideBtn->setToolTip(tr("Toggle visibility in 3D viewport"));
    connect(m_hideBtn, &QPushButton::clicked, this, [this]() {
        if (m_mode == TargetMode::Plane && m_planeId != 0) emit hidePlaneRequested(m_planeId);
        else if (m_mode == TargetMode::Sketch && m_sketchId >= 0) emit sketchHideRequested(m_sketchId);
    });
    row->addWidget(m_hideBtn);

    m_extrudeBtn->hide();
    m_cutBtn->hide();

    if (m_viewport) m_viewport->installEventFilter(this);
    setDarkTheme(false);
    hide();
}

void PlaneContextToolbar::setDarkTheme(bool dark)
{
    if (dark) {
        setStyleSheet(QStringLiteral(
            "#swPlaneContextToolbar { background-color: rgba(15, 23, 42, 242); border: 1px solid #334155; border-radius: 8px; }"
            "#swPlaneContextToolbar QLabel { background-color: transparent; border: none; }"
            "QLabel#swPlaneBadge { background-color: rgba(56, 189, 248, 32); border: 1px solid rgba(56, 189, 248, 95); border-radius: 4px; color: #7DD3FC; font-weight: 800; font-size: 11.5px; padding: 3px 8px; }"
            "QPushButton { background-color: #1E293B; color: #F8FAFC; border: 1px solid #334155; border-radius: 5px; padding: 4px 10px; font-weight: 600; font-size: 11.5px; }"
            "QPushButton:hover { background-color: #2563EB; color: #FFFFFF; border-color: #60A5FA; }"
            "QPushButton#swPrimarySketchBtn { background-color: #2563EB; color: #FFFFFF; border: 1px solid #60A5FA; font-weight: 700; }"
            "QPushButton#swPrimarySketchBtn:hover { background-color: #1D4ED8; }"));
    } else {
        setStyleSheet(QStringLiteral(
            "#swPlaneContextToolbar { background-color: rgba(255, 255, 255, 246); border: 1px solid #CBD5E1; border-radius: 8px; }"
            "#swPlaneContextToolbar QLabel { background-color: transparent; border: none; }"
            "QLabel#swPlaneBadge { background-color: #EFF6FF; border: 1px solid #BFDBFE; border-radius: 4px; color: #1D4ED8; font-weight: 800; font-size: 11.5px; padding: 3px 8px; }"
            "QPushButton { background-color: #F8FAFC; color: #0F172A; border: 1px solid #CBD5E1; border-radius: 5px; padding: 4px 10px; font-weight: 600; font-size: 11.5px; }"
            "QPushButton:hover { background-color: #2563EB; color: #FFFFFF; border-color: #1D4ED8; }"
            "QPushButton#swPrimarySketchBtn { background-color: #2563EB; color: #FFFFFF; border: 1px solid #1D4ED8; font-weight: 700; }"
            "QPushButton#swPrimarySketchBtn:hover { background-color: #1D4ED8; }"));
    }
}

PlaneContextToolbar::~PlaneContextToolbar()
{
    if (m_viewport) m_viewport->removeEventFilter(this);
}

void PlaneContextToolbar::showForPlane(int planeId, const QString& planeName)
{
    if (planeId == 0) { dismiss(); return; }
    m_mode = TargetMode::Plane;
    m_planeId = planeId;
    m_sketchId = -1;
    m_primaryBtn->setText(tr("Sketch"));
    m_extrudeBtn->setText(tr("Extrude"));
    m_cutBtn->setText(tr("Cut"));
    m_extrudeBtn->hide();
    m_cutBtn->hide();
    m_normalBtn->show();
    m_sliceBtn->show();
    m_hideBtn->show();
    m_planeBadge->setText(planeName.isEmpty() ? tr("Plane") : planeName);
    adjustSize();
    repositionInViewport();
    show();
    raise();
    QTimer::singleShot(0, this, [this]() { if (isVisible()) repositionInViewport(); });
}

void PlaneContextToolbar::showForSolidFace(const QString& faceLabel)
{
    m_mode = TargetMode::SolidFace;
    m_planeId = 0;
    m_sketchId = -1;
    m_primaryBtn->setText(tr("Sketch"));
    m_extrudeBtn->setText(tr("Extrude"));
    m_cutBtn->setText(tr("Cut"));
    m_extrudeBtn->hide();
    m_cutBtn->hide();
    m_normalBtn->show();
    m_sliceBtn->show();
    m_hideBtn->hide();
    m_planeBadge->setText(faceLabel.isEmpty() ? tr("Solid Face") : faceLabel);
    adjustSize();
    repositionInViewport();
    show();
    raise();
    QTimer::singleShot(0, this, [this]() { if (isVisible()) repositionInViewport(); });
}

void PlaneContextToolbar::showForSolidEdge(const QString& edgeLabel, int activeEdgeMode)
{
    m_mode = TargetMode::SolidEdge;
    m_planeId = 0;
    m_sketchId = -1;
    m_primaryBtn->setText(activeEdgeMode == 0 ? tr("✓ Fillet R") : tr("Fillet R"));
    m_extrudeBtn->setText(activeEdgeMode == 1 ? tr("✓ Chamfer D×45°") : tr("Chamfer D×45°"));
    m_cutBtn->setText(activeEdgeMode == 2 ? tr("✓ Chamfer D1×D2") : tr("Chamfer D1×D2"));
    m_extrudeBtn->show();
    m_cutBtn->show();
    m_normalBtn->hide();
    m_sliceBtn->hide();
    m_hideBtn->hide();
    m_planeBadge->setText(edgeLabel.isEmpty() ? tr("3D Edge") : edgeLabel);
    adjustSize();
    repositionInViewport();
    show();
    raise();
    QTimer::singleShot(0, this, [this]() { if (isVisible()) repositionInViewport(); });
}

void PlaneContextToolbar::showForSketch(int sketchId, const QString& sketchName)
{
    if (sketchId < 0) { dismiss(); return; }
    m_mode = TargetMode::Sketch;
    m_planeId = 0;
    m_sketchId = sketchId;
    m_primaryBtn->setText(tr("Edit Sketch"));
    m_extrudeBtn->setText(tr("Extrude"));
    m_cutBtn->setText(tr("Cut"));
    m_extrudeBtn->show();
    m_cutBtn->show();
    m_normalBtn->show();
    m_sliceBtn->hide();
    m_hideBtn->show();
    m_planeBadge->setText(sketchName.isEmpty() ? tr("Sketch") : sketchName);
    adjustSize();
    repositionInViewport();
    show();
    raise();
    QTimer::singleShot(0, this, [this]() { if (isVisible()) repositionInViewport(); });
}

void PlaneContextToolbar::dismiss()
{
    m_mode = TargetMode::None;
    m_planeId = 0;
    m_sketchId = -1;
    hide();
}

bool PlaneContextToolbar::eventFilter(QObject* watched, QEvent* event)
{
    if (watched == m_viewport && event &&
        (event->type() == QEvent::Resize || event->type() == QEvent::Show || event->type() == QEvent::LayoutRequest)) {
        if (isVisible()) repositionInViewport();
    }
    return QFrame::eventFilter(watched, event);
}

void PlaneContextToolbar::repositionInViewport()
{
    if (!m_viewport) return;
    const int x = std::max(12, (m_viewport->width() - width()) / 2);
    int y = 56;
    QRect candidate(x, y, width(), height());

    for (QObject* ch : m_viewport->children()) {
        auto* w = qobject_cast<QWidget*>(ch);
        if (!w || w == this || !w->isVisible()) continue;
        const QString cls = QString::fromLatin1(w->metaObject()->className());
        const QString obj = w->objectName();
        if (cls.contains(QLatin1String("SelectionBreadcrumbBar")) ||
            cls.contains(QLatin1String("ViewportHudOverlay")) ||
            cls.contains(QLatin1String("HeadsUpViewPillV2")) ||
            cls.contains(QLatin1String("ConfirmationCornerWidget")) ||
            obj == QLatin1String("HeadsUpViewPillV2") ||
            obj == QLatin1String("swSketchActiveToolPill")) {
            const QRect sib = w->geometry();
            if (sib.right() >= candidate.left() - 6 && sib.left() <= candidate.right() + 6 &&
                sib.bottom() >= candidate.top() - 4 && sib.top() <= candidate.bottom() + 4) {
                y = std::max(y, sib.bottom() + 8);
                candidate.moveTop(y);
            }
        }
    }
    move(x, y);
}
