// libs/TubeCAD.UI/src/Widgets/SolidWorksViewCubeWidget.cpp
#include <TubeCAD/UI/Widgets/SolidWorksHudWidgets.h>

#include <QHBoxLayout>
#include <QLabel>
#include <QLayoutItem>
#include <QMouseEvent>
#include <QPainter>
#include <QPushButton>
#include <QToolButton>
#include <QVBoxLayout>

#include <algorithm>
#include <cmath>

namespace TubeCAD::UI {

ViewCubeOverlayWidget::ViewCubeOverlayWidget(QWidget* parent)
    : QFrame(parent)
{
    setObjectName(QStringLiteral("SolidWorksViewCubeHost"));
    setAttribute(Qt::WA_TranslucentBackground, true);
    setMouseTracking(true);
    setFixedSize(152, 192);

    m_ccwBtn = new QToolButton(this);
    m_ccwBtn->setText(QStringLiteral("↺90°"));
    m_ccwBtn->setToolTip(QStringLiteral("Roll camera 90° counter-clockwise"));
    m_ccwBtn->setGeometry(8, 6, 40, 20);
    connect(m_ccwBtn, &QToolButton::clicked, this, [this]() { emit roll90Requested(false); });

    m_isoBtn = new QToolButton(this);
    m_isoBtn->setText(QStringLiteral("ISO"));
    m_isoBtn->setToolTip(QStringLiteral("Isometric View (Ctrl+7)"));
    m_isoBtn->setGeometry(54, 6, 44, 20);
    connect(m_isoBtn, &QToolButton::clicked, this, [this]() { emit viewSelected(QStringLiteral("iso")); });

    m_cwBtn = new QToolButton(this);
    m_cwBtn->setText(QStringLiteral("↻90°"));
    m_cwBtn->setToolTip(QStringLiteral("Roll camera 90° clockwise"));
    m_cwBtn->setGeometry(104, 6, 40, 20);
    connect(m_cwBtn, &QToolButton::clicked, this, [this]() { emit roll90Requested(true); });

    m_normalBtn = new QPushButton(QStringLiteral("⌖ Normal To"), this);
    m_normalBtn->setObjectName(QStringLiteral("ViewCubeNormalToPill"));
    m_normalBtn->setToolTip(QStringLiteral("Align Normal To Plane/Face/Sketch (Ctrl+8; click twice to flip 180°)"));
    m_normalBtn->setGeometry(2, 160, 148, 30);
    connect(m_normalBtn, &QPushButton::clicked, this, &ViewCubeOverlayWidget::normalToRequested);

    setDarkTheme(false);
    rebuildHitRegions();
}

void ViewCubeOverlayWidget::setDarkTheme(bool dark)
{
    m_dark = dark;
    const QString miniBtnCss = dark
        ? QStringLiteral("QToolButton { background:#1e293b; color:#cbd5e1; border:1px solid #334155; border-radius:4px; font-size:10px; font-weight:700; } QToolButton:hover { background:#0284c7; color:white; }")
        : QStringLiteral("QToolButton { background:#f1f5f9; color:#334155; border:1px solid #cbd5e1; border-radius:4px; font-size:10px; font-weight:700; } QToolButton:hover { background:#0284c7; color:white; }");
    m_ccwBtn->setStyleSheet(miniBtnCss);
    m_cwBtn->setStyleSheet(miniBtnCss);
    m_isoBtn->setStyleSheet(QStringLiteral("QToolButton { background:#0284c7; color:white; border:1px solid #38bdf8; border-radius:4px; font-size:10px; font-weight:800; } QToolButton:hover { background:#0369a1; }"));
    setNormalFlipSign(m_flipSign);
    update();
}

void ViewCubeOverlayWidget::setCompactTriadMode(bool compact)
{
    m_compactTriad = compact;
    if (m_ccwBtn) m_ccwBtn->setVisible(!compact);
    if (m_isoBtn) m_isoBtn->setVisible(!compact);
    if (m_cwBtn) m_cwBtn->setVisible(!compact);
    if (m_normalBtn) m_normalBtn->setVisible(!compact);
    if (compact) {
        setFixedSize(72, 72);
        setCursor(Qt::PointingHandCursor);
        setToolTip(QStringLiteral("Orientation Triad — click X/Y/Z axis to snap view, or center for 26-View Cube [Space]"));
    } else {
        setFixedSize(152, 192);
        setCursor(Qt::ArrowCursor);
        setToolTip(QString());
    }
    rebuildHitRegions();
    update();
}

void ViewCubeOverlayWidget::setNormalFlipSign(int flipSign)
{
    m_flipSign = (flipSign < 0) ? -1 : 1;
    if (m_flipSign < 0) {
        m_normalBtn->setText(QStringLiteral("⌖ Normal To · -N 180°"));
        m_normalBtn->setStyleSheet(QStringLiteral(
            "QPushButton { background:#0f3a5d; color:#fde047; border:1.5px solid #f59e0b; border-radius:7px; font-size:11px; font-weight:800; } QPushButton:hover { background:#1e4e79; }"));
    } else {
        m_normalBtn->setText(QStringLiteral("⌖ Normal To (Ctrl+8)"));
        m_normalBtn->setStyleSheet(QStringLiteral(
            "QPushButton { background:#0f3a5d; color:#ffffff; border:1.5px solid #38bdf8; border-radius:7px; font-size:11px; font-weight:700; } QPushButton:hover { background:#0284c7; }"));
    }
}

void ViewCubeOverlayWidget::setCameraOrientation(
    const Geometry::Vector3& eyeDir, const Geometry::Vector3& viewUp)
{
    if (eyeDir.length() > 1e-6) m_eyeDir = eyeDir.normalized();
    if (viewUp.length() > 1e-6) m_viewUp = viewUp.normalized();
    rebuildHitRegions();
    update();
}

void ViewCubeOverlayWidget::rebuildHitRegions()
{
    m_regions.clear();
    const Geometry::Vector3 fwd = m_eyeDir.normalized(); // camera eye direction (+Z screen out)
    Geometry::Vector3 up = m_viewUp - fwd * m_viewUp.dot(fwd);
    if (up.length() < 1e-6) up = Geometry::Vector3::unitY();
    up = up.normalized();
    const Geometry::Vector3 right = up.cross(fwd).normalized();

    auto proj = [&](double wx, double wy, double wz) -> QPointF {
        const Geometry::Vector3 p(wx, wy, wz);
        const double sx = p.dot(right);
        const double sy = p.dot(up);
        return QPointF(76.0 + sx * 32.0, 90.0 - sy * 32.0);
    };

    struct FaceDef {
        const char* id;
        const char* name;
        Geometry::Vector3 n;
        double v[4][3];
    };
    static const FaceDef kFaces[6] = {
        {"front",  "FRONT",  {0,0,1},  {{-1,-1,1},  {1,-1,1},  {1,1,1},   {-1,1,1}}},
        {"back",   "BACK",   {0,0,-1}, {{1,-1,-1},  {-1,-1,-1},{-1,1,-1}, {1,1,-1}}},
        {"right",  "RIGHT",  {1,0,0},  {{1,-1,1},   {1,-1,-1}, {1,1,-1},  {1,1,1}}},
        {"left",   "LEFT",   {-1,0,0}, {{-1,-1,-1}, {-1,-1,1}, {-1,1,1},  {-1,1,-1}}},
        {"top",    "TOP",    {0,1,0},  {{-1,1,1},   {1,1,1},   {1,1,-1},  {-1,1,-1}}},
        {"bottom", "BOTTOM", {0,-1,0}, {{-1,-1,-1}, {1,-1,-1}, {1,-1,1},  {-1,-1,1}}},
    };

    for (const auto& f : kFaces) {
        const double vis = f.n.dot(fwd);
        if (vis <= 0.03) continue;
        QPolygonF poly;
        for (int i = 0; i < 4; ++i) poly << proj(f.v[i][0], f.v[i][1], f.v[i][2]);
        m_regions.push_back({QString::fromLatin1(f.id), QString::fromLatin1(f.name), poly, vis, 0});
    }

    // Add clickable 45-deg edge bevel hotspots on visible edges (12 edges total)
    for (int sx = -1; sx <= 1; ++sx) {
        for (int sy = -1; sy <= 1; ++sy) {
            for (int sz = -1; sz <= 1; ++sz) {
                const int nz = (sx != 0 ? 1 : 0) + (sy != 0 ? 1 : 0) + (sz != 0 ? 1 : 0);
                if (nz != 2) continue;
                const Geometry::Vector3 ev(sx, sy, sz);
                if (ev.normalized().dot(fwd) <= 0.25) continue;
                const QPointF ec = proj(sx, sy, sz);
                QPolygonF bevel;
                bevel << QPointF(ec.x() - 5.5, ec.y() - 5.5) << QPointF(ec.x() + 5.5, ec.y() - 5.5)
                      << QPointF(ec.x() + 5.5, ec.y() + 5.5) << QPointF(ec.x() - 5.5, ec.y() + 5.5);
                const QString eid = QStringLiteral("edge_%1_%2_%3").arg(sx).arg(sy).arg(sz);
                m_regions.push_back({eid, QStringLiteral("EDGE"), bevel, 1.5, 1});
            }
        }
    }

    // Add clickable isometric corner hotspots on visible vertices
    for (int sx : {1, -1}) {
        for (int sy : {1, -1}) {
            for (int sz : {1, -1}) {
                const Geometry::Vector3 cv(sx, sy, sz);
                if (cv.normalized().dot(fwd) <= 0.35) continue;
                const QPointF c = proj(sx, sy, sz);
                QPolygonF diamond;
                diamond << QPointF(c.x(), c.y() - 7) << QPointF(c.x() + 7, c.y())
                        << QPointF(c.x(), c.y() + 7) << QPointF(c.x() - 7, c.y());
                const QString cid = (sx == 1 && sy == 1 && sz == 1)
                    ? QStringLiteral("iso")
                    : QStringLiteral("corner_%1_%2_%3").arg(sx).arg(sy).arg(sz);
                m_regions.push_back({cid, QStringLiteral("ISO"), diamond, 2.0, 2});
            }
        }
    }
}

void ViewCubeOverlayWidget::paintCompactTriad(QPainter& p)
{
    const QRectF bg(2.0, 2.0, width() - 4.0, height() - 4.0);
    if (m_triadHovered) {
        p.setPen(QPen(m_dark ? QColor("#334155") : QColor("#CBD5E1"), 1.0));
        p.setBrush(m_dark ? QColor(15, 23, 42, 224) : QColor(255, 255, 255, 232));
        p.drawRoundedRect(bg, 10.0, 10.0);
    } else {
        p.setPen(QPen(m_dark ? QColor(51, 65, 85, 110) : QColor(203, 213, 225, 140), 1.0));
        p.setBrush(m_dark ? QColor(15, 23, 42, 130) : QColor(255, 255, 255, 150));
        p.drawRoundedRect(bg, 10.0, 10.0);
    }

    const Geometry::Vector3 fwd = m_eyeDir.normalized();
    Geometry::Vector3 up = m_viewUp - fwd * m_viewUp.dot(fwd);
    if (up.length() < 1e-6) up = Geometry::Vector3::unitY();
    up = up.normalized();
    const Geometry::Vector3 right = up.cross(fwd).normalized();

    const QPointF origin(width() * 0.5, height() * 0.45);
    constexpr double kAxisLen = 20.0;
    struct AxisInfo { const char* lbl; Geometry::Vector3 v; QColor col; };
    const AxisInfo axes[3] = {
        {"X", {1, 0, 0}, QColor("#EF4444")},
        {"Y", {0, 1, 0}, QColor("#22C55E")},
        {"Z", {0, 0, 1}, QColor("#3B82F6")}
    };

    QFont f = font();
    f.setPixelSize(10);
    f.setBold(true);
    p.setFont(f);
    for (const auto& a : axes) {
        const QPointF tip(origin.x() + a.v.dot(right) * kAxisLen,
                          origin.y() - a.v.dot(up) * kAxisLen);
        p.setPen(QPen(a.col, 2.0, Qt::SolidLine, Qt::RoundCap));
        p.drawLine(origin, tip);
        const QPointF lblPos = origin + (tip - origin) * 1.32;
        p.setPen(a.col);
        p.drawText(QRectF(lblPos.x() - 7, lblPos.y() - 7, 14, 14), Qt::AlignCenter, QString::fromLatin1(a.lbl));
    }

    p.setPen(Qt::NoPen);
    p.setBrush(m_dark ? QColor("#E2E8F0") : QColor("#334155"));
    p.drawEllipse(origin, 2.8, 2.8);

    QFont sf = font();
    sf.setPixelSize(8);
    sf.setBold(true);
    p.setFont(sf);
    p.setPen(m_dark ? QColor("#94A3B8") : QColor("#64748B"));
    p.drawText(QRectF(2, height() - 15, width() - 4, 13), Qt::AlignCenter,
               m_triadHovered ? QStringLiteral("26-View [Spc]") : QStringLiteral("*Iso"));
}

void ViewCubeOverlayWidget::paintEvent(QPaintEvent*)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);
    if (m_compactTriad) {
        paintCompactTriad(p);
        return;
    }

    // Card background (0..154)
    const QRectF cardRect(2.0, 1.0, 148.0, 154.0);
    p.setPen(QPen(m_dark ? QColor("#334155") : QColor("#cbd5e1"), 1.0));
    p.setBrush(m_dark ? QColor(20, 28, 38, 232) : QColor(255, 255, 255, 234));
    p.drawRoundedRect(cardRect, 10.0, 10.0);

    // Draw visible faces back-to-front
    for (size_t i = 0; i < m_regions.size(); ++i) {
        const auto& r = m_regions[i];
        if (r.kind != 0) continue;
        const bool hovered = (static_cast<int>(i) == m_hoverIdx);
        QColor fill = hovered
            ? QColor("#38bdf8")
            : (m_dark ? QColor(30, 58, 95, 225) : QColor(219, 234, 254, 235));
        if (!hovered) fill = fill.darker(static_cast<int>(125.0 - 25.0 * r.depth));
        p.setPen(QPen(QColor("#0284c7"), hovered ? 2.2 : 1.5));
        p.setBrush(fill);
        p.drawPolygon(r.poly);

        QPointF center(0, 0);
        for (const QPointF& pt : r.poly) center += pt;
        center /= std::max<qsizetype>(1, r.poly.size());
        p.setPen(hovered ? QColor("#0f172a") : (m_dark ? QColor("#e0f2fe") : QColor("#0c4a6e")));
        QFont f = font();
        f.setPointSizeF(7.8);
        f.setBold(true);
        p.setFont(f);
        p.drawText(QRectF(center.x() - 28, center.y() - 9, 56, 18), Qt::AlignCenter, r.label);
    }

    // Draw edge bevel hotspots when hovered
    for (size_t i = 0; i < m_regions.size(); ++i) {
        const auto& r = m_regions[i];
        if (r.kind != 1) continue;
        if (static_cast<int>(i) == m_hoverIdx) {
            p.setPen(QPen(Qt::white, 1.0));
            p.setBrush(QColor("#0ea5e9"));
            p.drawPolygon(r.poly);
        }
    }

    // Draw corner isometric hotspots on top
    for (size_t i = 0; i < m_regions.size(); ++i) {
        const auto& r = m_regions[i];
        if (r.kind != 2) continue;
        const bool hovered = (static_cast<int>(i) == m_hoverIdx);
        p.setPen(QPen(Qt::white, 1.0));
        p.setBrush(hovered ? QColor("#f97316") : QColor("#f59e0b"));
        p.drawPolygon(r.poly);
    }

    // Footer trigger for Spacebar 26-view selector
    p.setPen(m_dark ? QColor("#94a3b8") : QColor("#64748b"));
    QFont ff = font();
    ff.setPointSizeF(7.5);
    ff.setBold(true);
    p.setFont(ff);
    p.drawText(QRectF(4, 136, 144, 16), Qt::AlignCenter, QStringLiteral("26-View Cube · [Space]"));
}

void ViewCubeOverlayWidget::mouseMoveEvent(QMouseEvent* event)
{
    if (m_compactTriad) {
        if (!m_triadHovered) { m_triadHovered = true; update(); }
        return;
    }
    const QPointF pos = event->position();
    int hit = -1;
    for (int pass : {2, 1, 0}) {
        for (int i = static_cast<int>(m_regions.size()) - 1; i >= 0; --i) {
            if (m_regions[static_cast<size_t>(i)].kind == pass &&
                m_regions[static_cast<size_t>(i)].poly.containsPoint(pos, Qt::OddEvenFill)) { hit = i; break; }
        }
        if (hit >= 0) break;
    }
    if (hit != m_hoverIdx) { m_hoverIdx = hit; update(); }
}

void ViewCubeOverlayWidget::mousePressEvent(QMouseEvent* event)
{
    if (event->button() != Qt::LeftButton) return;
    if (m_compactTriad) {
        const QPointF pt = event->position();
        const QPointF origin(width() * 0.5, height() * 0.45);
        if (pt.y() >= height() - 17 || std::hypot(pt.x() - origin.x(), pt.y() - origin.y()) <= 9.0) {
            emit spacebarPaletteRequested();
            return;
        }
        const Geometry::Vector3 fwd = m_eyeDir.normalized();
        Geometry::Vector3 up = m_viewUp - fwd * m_viewUp.dot(fwd);
        if (up.length() < 1e-6) up = Geometry::Vector3::unitY();
        up = up.normalized();
        const Geometry::Vector3 right = up.cross(fwd).normalized();
        const std::pair<const char*, Geometry::Vector3> axes[3] = {
            {"right", {1, 0, 0}}, {"top", {0, 1, 0}}, {"front", {0, 0, 1}}
        };
        double bestDist = 18.0;
        QString bestView;
        for (const auto& a : axes) {
            const QPointF tip(origin.x() + a.second.dot(right) * 24.0,
                              origin.y() - a.second.dot(up) * 24.0);
            const double d = std::hypot(pt.x() - tip.x(), pt.y() - tip.y());
            if (d < bestDist) { bestDist = d; bestView = QString::fromLatin1(a.first); }
        }
        if (!bestView.isEmpty()) emit viewSelected(bestView);
        else emit spacebarPaletteRequested();
        return;
    }
    if (event->position().y() >= 134.0 && event->position().y() <= 155.0) { emit spacebarPaletteRequested(); return; }
    mouseMoveEvent(event);
    if (m_hoverIdx >= 0 && m_hoverIdx < static_cast<int>(m_regions.size())) emit viewSelected(m_regions[static_cast<size_t>(m_hoverIdx)].viewId);
}

void ViewCubeOverlayWidget::leaveEvent(QEvent*)
{
    if (m_hoverIdx != -1 || m_triadHovered) {
        m_hoverIdx = -1;
        m_triadHovered = false;
        update();
    }
}

// =============================================================================
// SelectionBreadcrumbBar
// =============================================================================
SelectionBreadcrumbBar::SelectionBreadcrumbBar(QWidget* parent)
    : QFrame(parent)
{
    setObjectName(QStringLiteral("SelectionBreadcrumbBar"));
    setAttribute(Qt::WA_StyledBackground, true);
    setStyleSheet(QStringLiteral(
        "QFrame#SelectionBreadcrumbBar { background:rgba(15,23,42,238); border:1px solid #38bdf8; border-radius:7px; }"
        "QFrame#SelectionBreadcrumbBar QPushButton { background:rgba(56,189,248,42); color:#bae6fd; border:none; border-radius:4px; padding:3px 7px; font-size:11px; font-weight:700; }"
        "QFrame#SelectionBreadcrumbBar QPushButton:hover { background:#0284c7; color:white; }"
        "QFrame#SelectionBreadcrumbBar QLabel { background:transparent; border:none; color:#94a3b8; font-size:11px; }"));
    m_layout = new QHBoxLayout(this);
    m_layout->setContentsMargins(8, 3, 8, 3);
    m_layout->setSpacing(5);
    setDarkTheme(false);
    hide();
}

void SelectionBreadcrumbBar::setDarkTheme(bool dark)
{
    m_dark = dark;
    if (dark) {
        setStyleSheet(QStringLiteral(
            "QFrame#SelectionBreadcrumbBar { background:rgba(15,23,42,238); border:1px solid #334155; border-radius:7px; }"
            "QFrame#SelectionBreadcrumbBar QPushButton { background:rgba(56,189,248,38); color:#bae6fd; border:none; border-radius:4px; padding:3px 7px; font-size:11px; font-weight:700; }"
            "QFrame#SelectionBreadcrumbBar QPushButton:hover { background:#2563EB; color:white; }"
            "QFrame#SelectionBreadcrumbBar QLabel { background:transparent; border:none; color:#94a3b8; font-size:11px; }"));
    } else {
        setStyleSheet(QStringLiteral(
            "QFrame#SelectionBreadcrumbBar { background:rgba(255,255,255,244); border:1px solid #CBD5E1; border-radius:7px; }"
            "QFrame#SelectionBreadcrumbBar QPushButton { background:#EFF6FF; color:#1D4ED8; border:none; border-radius:4px; padding:3px 7px; font-size:11px; font-weight:700; }"
            "QFrame#SelectionBreadcrumbBar QPushButton:hover { background:#2563EB; color:white; }"
            "QFrame#SelectionBreadcrumbBar QLabel { background:transparent; border:none; color:#64748B; font-size:11px; }"));
    }
}

void SelectionBreadcrumbBar::setChain(const std::vector<BreadcrumbNodeItem>& nodes)
{
    m_nodes = nodes;
    hide();
    while (QLayoutItem* item = m_layout->takeAt(0)) {
        if (QWidget* w = item->widget()) delete w;
        delete item;
    }
    if (m_nodes.empty()) {
        return;
    }
    for (size_t i = 0; i < m_nodes.size(); ++i) {
        if (i > 0) {
            auto* sep = new QLabel(QStringLiteral("▸"), this);
            sep->show();
            m_layout->addWidget(sep);
        }
        const auto& n = m_nodes[i];
        auto* btn = new QPushButton(n.label, this);
        if (n.active) {
            btn->setStyleSheet(QStringLiteral("background:#0284c7; color:white; border-radius:4px; padding:3px 7px; font-weight:800;"));
        }
        connect(btn, &QPushButton::clicked, this, [this, k = n.kind, id = n.id]() {
            emit breadcrumbActivated(k, id);
        });
        btn->show();
        m_layout->addWidget(btn);
    }
    auto* keyHint = new QLabel(QStringLiteral("D → Cursor"), this);
    keyHint->setStyleSheet(QStringLiteral("background:transparent; color:#94a3b8; font-size:9.5px; border:1px solid #475569; border-radius:3px; padding:1px 4px; margin-left:4px;"));
    keyHint->show();
    m_layout->addWidget(keyHint);
    m_layout->activate();
    resize(m_layout->totalSizeHint());
    dockAtTopLeft();
    show();
    raise();
}

void SelectionBreadcrumbBar::dockAtTopLeft()
{
    int x = 172;
    const int y = 58;
    if (QWidget* p = parentWidget()) {
        for (QObject* ch : p->children()) {
            auto* w = qobject_cast<QWidget*>(ch);
            if (!w || w == this || !w->isVisibleTo(p)) continue;
            const QString nm = w->objectName();
            if (nm == QLatin1String("SurfacePanelSplitCard") ||
                nm == QLatin1String("SurfaceDiagnosticThickenCard") ||
                nm == QLatin1String("SurfaceWorkflowCard") ||
                nm == QLatin1String("SurfaceModelingCard") ||
                nm == QLatin1String("FloatingCommandCard")) {
                if (w->geometry().right() + 10 > x) {
                    x = w->geometry().right() + 10;
                }
            }
        }
        if (x + width() > p->width() - 12) {
            x = std::max(12, p->width() - width() - 12);
        }
    }
    move(x, y);
}

void SelectionBreadcrumbBar::moveNearPointClamped(const QPoint& pt, const QRect& bounds)
{
    m_layout->activate();
    resize(m_layout->totalSizeHint());
    const int x = std::clamp(pt.x() + 12, 8, std::max(8, bounds.width() - width() - 8));
    const int y = std::clamp(pt.y() - height() - 8, 8, std::max(8, bounds.height() - height() - 8));
    move(x, y);
    show();
    raise();
}

} // namespace TubeCAD::UI
