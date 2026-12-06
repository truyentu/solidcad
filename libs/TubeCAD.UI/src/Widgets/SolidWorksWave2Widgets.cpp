// libs/TubeCAD.UI/src/Widgets/SolidWorksWave2Widgets.cpp
#include <TubeCAD/UI/Widgets/SolidWorksWave2Widgets.h>

#include <TubeCAD/Model/Core/ViewOrientationMath.h>
#include <TubeCAD/UI/Shell/ViewportHudOverlay.h>
#include <TubeCAD/UI/Widgets/FloatingCommandCard.h>
#include <TubeCAD/UI/Widgets/SolidWorksHudWidgets.h>

#include <QHBoxLayout>
#include <QHideEvent>
#include <QKeyEvent>
#include <QLabel>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QResizeEvent>
#include <QVBoxLayout>
#include <QWheelEvent>

#include <algorithm>
#include <cmath>

namespace TubeCAD::UI {

namespace {

constexpr double kPi = 3.14159265358979323846;

QString categoryBadgeText(Viewer::SelectionCategory cat)
{
    using Cat = Viewer::SelectionCategory;
    switch (cat) {
        case Cat::ScanMeshTriangle: return QStringLiteral("STL Scan");
        case Cat::BRepFace:         return QStringLiteral("Solid Face");
        case Cat::BRepEdge:         return QStringLiteral("Solid Edge");
        case Cat::TubeBody:
        case Cat::TubeCenterline:   return QStringLiteral("Roll Cage");
        case Cat::DatumPlane:       return QStringLiteral("Datum Plane");
        case Cat::SketchProfile:
        case Cat::SketchCurve:      return QStringLiteral("Sketch 2D");
        default:                    return QStringLiteral("Entity");
    }
}

QString categoryPillColor(Viewer::SelectionCategory cat)
{
    using Cat = Viewer::SelectionCategory;
    switch (cat) {
        case Cat::ScanMeshTriangle: return QStringLiteral("#f59e0b");
        case Cat::BRepFace:         return QStringLiteral("#0284c7");
        case Cat::BRepEdge:         return QStringLiteral("#06b6d4");
        case Cat::TubeBody:
        case Cat::TubeCenterline:   return QStringLiteral("#10b981");
        case Cat::DatumPlane:       return QStringLiteral("#8b5cf6");
        default:                    return QStringLiteral("#64748b");
    }
}

} // namespace

// ============================================================================
// 1. SelectOtherPopup
// ============================================================================

SelectOtherPopup::SelectOtherPopup(QWidget* parent)
    : QFrame(parent)
{
    setObjectName(QStringLiteral("SolidWorksSelectOtherPopup"));
    setAttribute(Qt::WA_StyledBackground, true);
    setStyleSheet(QStringLiteral(
        "QFrame#SolidWorksSelectOtherPopup {"
        "  background: rgba(15, 23, 42, 246);"
        "  border: 1.5px solid #38bdf8;"
        "  border-radius: 9px;"
        "}"
        "QFrame#SolidWorksSelectOtherPopup QLabel { background: transparent; border: none; }"));

    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(8, 7, 8, 7);
    root->setSpacing(5);

    auto* hdr = new QHBoxLayout();
    hdr->setContentsMargins(0, 0, 0, 0);
    m_titleLabel = new QLabel(QStringLiteral("Select Other"), this);
    m_titleLabel->setStyleSheet(QStringLiteral(
        "color:#f8fafc; font-size:11.5px; font-weight:800; background:transparent; border:none;"));
    auto* closeBtn = new QPushButton(QStringLiteral("X"), this);
    closeBtn->setFixedSize(20, 20);
    closeBtn->setCursor(Qt::PointingHandCursor);
    closeBtn->setStyleSheet(QStringLiteral(
        "QPushButton { background:rgba(51,65,85,220); color:#f8fafc; border:1px solid #64748b; border-radius:4px; font-weight:800; font-size:10px; padding:0px; }"
        "QPushButton:hover { background:#ef4444; color:white; border-color:#f87171; }"));
    connect(closeBtn, &QPushButton::clicked, this, &QWidget::hide);
    hdr->addWidget(m_titleLabel, 1);
    hdr->addWidget(closeBtn);
    root->addLayout(hdr);

    m_rowsHost = new QWidget(this);
    m_rowsHost->setStyleSheet(QStringLiteral("background:transparent; border:none;"));
    m_rowsLayout = new QVBoxLayout(m_rowsHost);
    m_rowsLayout->setContentsMargins(0, 0, 0, 0);
    m_rowsLayout->setSpacing(3);
    root->addWidget(m_rowsHost);

    auto* hint = new QLabel(QStringLiteral("LMB: Select · RMB: Hide Occluder · Wheel: Cycle"), this);
    hint->setStyleSheet(QStringLiteral(
        "color:#94a3b8; font-size:9.8px; font-weight:600; background:transparent; border:none; padding-top:2px;"));
    root->addWidget(hint);

    hide();
}

void SelectOtherPopup::showCandidates(
    const std::vector<Viewer::PickCandidate>& candidates,
    const QPoint& anchorParentPos)
{
    hide();
    m_candidates = candidates;
    m_hiddenIndices.clear();
    m_highlightedIdx = 0;
    m_titleLabel->setText(QStringLiteral("Select Other (%1 Ray Hits)").arg(m_candidates.size()));
    rebuildRows();

    layout()->activate();
    const QSize sz = layout()->totalSizeHint();
    resize(std::clamp(sz.width() + 16, 336, 460), std::max(88, sz.height()));

    if (QWidget* p = parentWidget()) {
        int rightMargin = 14, topMargin = 12;
        for (QObject* ch : p->children()) {
            auto* w = qobject_cast<QWidget*>(ch);
            if (!w || w == this || w->isHidden()) continue;
            if (qobject_cast<FloatingCommandCard*>(w)) rightMargin = std::max(rightMargin, p->width() - w->geometry().left() + 14);
            else if (qobject_cast<ViewportHudOverlay*>(w) || qobject_cast<ConfirmationCornerWidget*>(w)) topMargin = std::max(topMargin, w->geometry().bottom() + 8);
        }
        const int x = std::clamp(anchorParentPos.x() + 14, 10, std::max(10, p->width() - width() - rightMargin));
        const int y = std::clamp(anchorParentPos.y() + 10, topMargin, std::max(topMargin, p->height() - height() - 12));
        move(x, y);
    } else {
        move(anchorParentPos);
    }
    show();
    raise();
    setFocus();
    if (!m_candidates.empty()) emit candidateHighlighted(0);
}

void SelectOtherPopup::rebuildRows()
{
    for (QWidget* w : m_rowWidgets) {
        m_rowsLayout->removeWidget(w);
        delete w;
    }
    m_rowWidgets.clear();

    for (size_t i = 0; i < m_candidates.size(); ++i) {
        const auto& c = m_candidates[i];
        const bool isHidden = (m_hiddenIndices.count(static_cast<int>(i)) != 0);
        const bool isHi = (static_cast<int>(i) == m_highlightedIdx);

        auto* row = new QFrame(m_rowsHost);
        row->setProperty("rowIndex", static_cast<int>(i));
        row->setCursor(Qt::PointingHandCursor);
        row->installEventFilter(this);
        row->setStyleSheet(isHi
            ? QStringLiteral("QFrame { background:rgba(2,132,199,210); border:1px solid #7dd3fc; border-radius:5px; }")
            : QStringLiteral("QFrame { background:rgba(30,41,59,190); border:1px solid rgba(71,85,105,150); border-radius:5px; }"));

        auto* hl = new QHBoxLayout(row);
        hl->setContentsMargins(6, 4, 6, 4);
        hl->setSpacing(6);

        auto* badge = new QLabel(categoryBadgeText(c.category), row);
        badge->setAttribute(Qt::WA_TransparentForMouseEvents, true);
        badge->setStyleSheet(QStringLiteral(
            "background:%1; color:#0f172a; border-radius:3px; padding:1px 5px; font-size:9.5px; font-weight:800; border:none;")
            .arg(categoryPillColor(c.category)));
        badge->show();

        const QString mainText = c.label.isEmpty()
            ? QStringLiteral("%1 #%2").arg(categoryBadgeText(c.category)).arg(c.entityId)
            : c.label;
        auto* nameLbl = new QLabel(isHidden ? (mainText + QStringLiteral(" [RMB Hid]")) : mainText, row);
        nameLbl->setAttribute(Qt::WA_TransparentForMouseEvents, true);
        nameLbl->setStyleSheet(isHidden
            ? QStringLiteral("color:#fbbf24; font-size:10.8px; font-weight:700; text-decoration:line-through; background:transparent; border:none;")
            : QStringLiteral("color:#f1f5f9; font-size:10.8px; font-weight:700; background:transparent; border:none;"));
        nameLbl->show();

        auto* depthLbl = new QLabel(QStringLiteral("%1 mm").arg(c.rayDepth, 0, 'f', 1), row);
        depthLbl->setAttribute(Qt::WA_TransparentForMouseEvents, true);
        depthLbl->setStyleSheet(QStringLiteral(
            "color:#bae6fd; font-size:9.8px; font-weight:600; background:transparent; border:none;"));
        depthLbl->show();

        hl->addWidget(badge);
        hl->addWidget(nameLbl, 1);
        hl->addWidget(depthLbl);
        row->show();
        m_rowsLayout->addWidget(row);
        m_rowWidgets.push_back(row);
    }
    m_rowsHost->show();
    m_rowsLayout->activate();
}

void SelectOtherPopup::setHighlightedRow(int idx)
{
    if (m_candidates.empty()) return;
    const int n = static_cast<int>(m_candidates.size());
    m_highlightedIdx = ((idx % n) + n) % n;
    for (size_t i = 0; i < m_rowWidgets.size(); ++i) {
        const bool isHi = (static_cast<int>(i) == m_highlightedIdx);
        m_rowWidgets[i]->setStyleSheet(isHi
            ? QStringLiteral("QFrame { background:rgba(2,132,199,210); border:1px solid #7dd3fc; border-radius:5px; }")
            : QStringLiteral("QFrame { background:rgba(30,41,59,190); border:1px solid rgba(71,85,105,150); border-radius:5px; }"));
    }
    emit candidateHighlighted(m_highlightedIdx);
}

void SelectOtherPopup::hideEvent(QHideEvent* event)
{
    QFrame::hideEvent(event);
    emit popupClosed();
}

void SelectOtherPopup::wheelEvent(QWheelEvent* event)
{
    const int step = (event->angleDelta().y() < 0) ? 1 : -1;
    setHighlightedRow(m_highlightedIdx + step);
    event->accept();
}

void SelectOtherPopup::keyPressEvent(QKeyEvent* event)
{
    if (event->key() == Qt::Key_Escape) { hide(); event->accept(); return; }
    if (event->key() == Qt::Key_Tab || event->key() == Qt::Key_Down) { setHighlightedRow(m_highlightedIdx + 1); event->accept(); return; }
    if (event->key() == Qt::Key_Up) { setHighlightedRow(m_highlightedIdx - 1); event->accept(); return; }
    if (event->key() == Qt::Key_Return || event->key() == Qt::Key_Enter) {
        if (!m_candidates.empty()) { const int sel = m_highlightedIdx; hide(); emit candidateSelected(sel); }
        event->accept();
        return;
    }
    QFrame::keyPressEvent(event);
}

bool SelectOtherPopup::eventFilter(QObject* watched, QEvent* event)
{
    const QVariant prop = watched ? watched->property("rowIndex") : QVariant();
    if (prop.isValid()) {
        const int idx = prop.toInt();
        if (event->type() == QEvent::Enter) {
            setHighlightedRow(idx);
        } else if (event->type() == QEvent::MouseButtonPress) {
            auto* me = static_cast<QMouseEvent*>(event);
            if (me->button() == Qt::LeftButton) {
                hide();
                emit candidateSelected(idx);
                return true;
            }
            if (me->button() == Qt::RightButton) {
                const bool nowHidden = (m_hiddenIndices.count(idx) == 0);
                if (nowHidden) m_hiddenIndices.insert(idx);
                else m_hiddenIndices.erase(idx);
                rebuildRows();
                emit candidateHideToggled(idx, nowHidden);
                return true;
            }
        }
    }
    return QFrame::eventFilter(watched, event);
}

// ============================================================================
// 2. MouseGestureWheelOverlay
// ============================================================================

std::array<GestureWheelSector, 8> MouseGestureWheelOverlay::ringSectors(bool sketchMode)
{
    if (sketchMode) {
        return {{
            {QStringLiteral("sketch.line"),        QStringLiteral("Line"),    QStringLiteral("╱")},
            {QStringLiteral("sketch.centerline"),  QStringLiteral("CLine"),   QStringLiteral("⤡")},
            {QStringLiteral("sketch.center_rect"), QStringLiteral("CRect"),   QStringLiteral("⊡")},
            {QStringLiteral("sketch.circle"),      QStringLiteral("Circle"),  QStringLiteral("◯")},
            {QStringLiteral("sketch.dim"),         QStringLiteral("Dim"),     QStringLiteral("↔")},
            {QStringLiteral("sketch.offset"),      QStringLiteral("Offset"),  QStringLiteral("⧉")},
            {QStringLiteral("sketch.mirror_2d"),   QStringLiteral("Mirror"),  QStringLiteral("◫")},
            {QStringLiteral("sketch.power_trim"),  QStringLiteral("PTrim"),   QStringLiteral("✂")}
        }};
    }
    return {{
        {QStringLiteral("part.new_sketch"),  QStringLiteral("Sketch"),   QStringLiteral("✎")},
        {QStringLiteral("part.cut_extrude"), QStringLiteral("Cut"),      QStringLiteral("⬓")},
        {QStringLiteral("part.extrude"),     QStringLiteral("Extrude"),  QStringLiteral("⬒")},
        {QStringLiteral("part.hole_wizard"), QStringLiteral("Hole"),     QStringLiteral("⊕")},
        {QStringLiteral("part.fillet"),      QStringLiteral("Fillet"),   QStringLiteral("╭")},
        {QStringLiteral("eval.section_3d"),  QStringLiteral("Section"),  QStringLiteral("⊘")},
        {QStringLiteral("scan.measure"),     QStringLiteral("Measure"),  QStringLiteral("📏")},
        {QStringLiteral("sketch.normal_to"), QStringLiteral("NormalTo"), QStringLiteral("⌖")}
    }};
}

MouseGestureWheelOverlay::MouseGestureWheelOverlay(QWidget* parent)
    : QWidget(parent)
{
    setAttribute(Qt::WA_TransparentForMouseEvents, true);
    setAttribute(Qt::WA_TranslucentBackground, true);
    hide();
}

void MouseGestureWheelOverlay::openWheel(const QPoint& centerInParent, bool sketchMode)
{
    if (QWidget* p = parentWidget()) {
        setGeometry(p->rect());
        m_origin = QPoint(
            std::clamp(centerInParent.x(), 134, std::max(134, p->width() - 134)),
            std::clamp(centerInParent.y(), 134, std::max(134, p->height() - 134)));
    } else {
        m_origin = centerInParent;
    }
    m_cursor = centerInParent;
    m_sketchMode = sketchMode;
    m_activeSector = Model::ViewOrientationMath::classifyMouseGestureSector8Way(
        m_cursor.x() - m_origin.x(), m_cursor.y() - m_origin.y(), 44.0);
    show();
    raise();
    update();
}

void MouseGestureWheelOverlay::updateCursorPos(const QPoint& posInParent)
{
    m_cursor = posInParent;
    m_activeSector = Model::ViewOrientationMath::classifyMouseGestureSector8Way(
        m_cursor.x() - m_origin.x(), m_cursor.y() - m_origin.y(), 44.0);
    update();
}

QString MouseGestureWheelOverlay::finishGesture()
{
    const int sec = m_activeSector;
    const bool sk = m_sketchMode;
    hide();
    m_activeSector = -1;
    if (sec < 0 || sec >= 8) return QString();
    return ringSectors(sk)[static_cast<size_t>(sec)].commandId;
}

void MouseGestureWheelOverlay::paintEvent(QPaintEvent*)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);

    const double rInner = 44.0;
    const double rOuter = 118.0;
    const QPointF C(m_origin);
    const auto sectors = ringSectors(m_sketchMode);

    for (int i = 0; i < 8; ++i) {
        // Sector i center clockwise from North: cwDeg = i * 45 => Qt angle ccw from +X = 90 - cwDeg
        const double startQtDeg = 90.0 - (i * 45.0 + 22.5);
        const double spanQtDeg = 45.0;

        QPainterPath wedge;
        const QRectF outerBox(C.x() - rOuter, C.y() - rOuter, 2 * rOuter, 2 * rOuter);
        const QRectF innerBox(C.x() - rInner, C.y() - rInner, 2 * rInner, 2 * rInner);
        wedge.arcMoveTo(outerBox, startQtDeg);
        wedge.arcTo(outerBox, startQtDeg, spanQtDeg);
        wedge.arcTo(innerBox, startQtDeg + spanQtDeg, -spanQtDeg);
        wedge.closeSubpath();

        const bool hi = (i == m_activeSector);
        p.setPen(QPen(hi ? QColor(186, 230, 253) : QColor(71, 85, 105, 220), hi ? 2.0 : 1.2));
        p.setBrush(hi ? QColor(2, 132, 199, 236) : QColor(15, 23, 42, 226));
        p.drawPath(wedge);

        const double midRad = (i * 45.0) * kPi / 180.0;
        const double rText = 0.5 * (rInner + rOuter) + 2.0;
        const QPointF txtCenter(C.x() + rText * std::sin(midRad), C.y() - rText * std::cos(midRad));

        QFont f = font();
        f.setPixelSize(10);
        f.setBold(true);
        p.setFont(f);
        p.setPen(hi ? QColor(255, 255, 255) : QColor(226, 232, 240));
        const QRectF lblRect(txtCenter.x() - 36.0, txtCenter.y() - 18.0, 72.0, 36.0);
        const auto& sec = sectors[static_cast<size_t>(i)];
        p.drawText(lblRect, Qt::AlignCenter, QStringLiteral("%1\n%2").arg(sec.badgeGlyph, sec.shortLabel));
    }

    // Inner cancel hub
    p.setPen(QPen(QColor(56, 189, 248, 210), 1.6));
    p.setBrush(QColor(15, 23, 42, 242));
    p.drawEllipse(C, rInner - 2.0, rInner - 2.0);

    QFont hubF = font();
    hubF.setPixelSize(9);
    hubF.setBold(true);
    p.setFont(hubF);
    p.setPen(QColor(125, 211, 252));
    p.drawText(QRectF(C.x() - 40.0, C.y() - 16.0, 80.0, 32.0), Qt::AlignCenter,
               m_sketchMode ? QStringLiteral("SKETCH 2D\nGESTURE") : QStringLiteral("3D PART\nGESTURE"));

    // Live stroke ray (clamped to inner ring rim so cursor dot never occludes sector text)
    const QPointF rawDelta = QPointF(m_cursor) - C;
    const double rawDist = std::hypot(rawDelta.x(), rawDelta.y());
    const double rayLen = std::min(rawDist, rInner + 6.0);
    const QPointF rayEnd = (rawDist > 1e-4) ? (C + rawDelta * (rayLen / rawDist)) : C;
    p.setPen(QPen(QColor(250, 204, 21, 230), 2.2, Qt::SolidLine, Qt::RoundCap));
    p.drawLine(C, rayEnd);
    p.setBrush(QColor(250, 204, 21));
    p.drawEllipse(rayEnd, 3.5, 3.5);
}

} // namespace TubeCAD::UI
