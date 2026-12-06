// libs/TubeCAD.UI/src/Widgets/SpacebarOrientationOverlay.cpp
#include <TubeCAD/UI/Widgets/SolidWorksHudWidgets.h>

#include <QGridLayout>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QLayoutItem>
#include <QMouseEvent>
#include <QPainter>
#include <QPushButton>
#include <QToolButton>
#include <QVBoxLayout>

#include <algorithm>

namespace TubeCAD::UI {

SpacebarOrientationOverlay::SpacebarOrientationOverlay(QWidget* parent)
    : QFrame(parent)
{
    setObjectName(QStringLiteral("SpacebarOrientationOverlay"));
    setAttribute(Qt::WA_TranslucentBackground, true);
    setFocusPolicy(Qt::StrongFocus);
    setMouseTracking(true);

    m_paletteCard = new QFrame(this);
    m_paletteCard->setObjectName(QStringLiteral("SpacebarPaletteCard"));
    m_paletteCard->setAttribute(Qt::WA_StyledBackground, true);
    m_paletteCard->setGeometry(172, 58, 336, 290);
    m_paletteCard->setStyleSheet(QStringLiteral(
        "QFrame#SpacebarPaletteCard { background:rgba(15,23,42,246); color:#f8fafc; border:1.5px solid #38bdf8; border-radius:10px; }"
        "QFrame#SpacebarPaletteCard QLabel { background:transparent; border:none; }"
        "QFrame#SpacebarPaletteCard QPushButton { background:#1e293b; color:#e2e8f0; border:1px solid #334155; border-radius:5px; padding:5px 6px; font-size:11px; font-weight:600; }"
        "QFrame#SpacebarPaletteCard QPushButton:hover { background:#0284c7; color:white; border-color:#7dd3fc; }"
        "QFrame#SpacebarPaletteCard QToolButton { background:#1e293b; color:#e2e8f0; border:1px solid #475569; border-radius:4px; padding:2px 6px; font-size:11px; font-weight:700; }"
        "QFrame#SpacebarPaletteCard QToolButton:hover { background:#0284c7; color:white; }"
        "QFrame#SpacebarPaletteCard QToolButton:checked { background:#0284c7; color:#fde047; border-color:#7dd3fc; }"));

    auto* vbox = new QVBoxLayout(m_paletteCard);
    vbox->setContentsMargins(10, 8, 10, 10);
    vbox->setSpacing(6);

    auto* hdr = new QHBoxLayout();
    auto* title = new QLabel(QStringLiteral("⊞ Orientation & View Selector [Space]"), m_paletteCard);
    title->setStyleSheet(QStringLiteral("border:none; background:transparent; color:#7dd3fc; font-weight:800; font-size:11px;"));
    hdr->addWidget(title, 1);

    m_pinBtn = new QToolButton(m_paletteCard);
    m_pinBtn->setText(QStringLiteral("📌"));
    m_pinBtn->setCheckable(true);
    m_pinBtn->setToolTip(QStringLiteral("Keep Orientation palette open"));
    connect(m_pinBtn, &QToolButton::toggled, this, [this](bool on) {
        m_pinned = on;
        m_hoverZone = -1;
        if (m_pinned && m_paletteCard) setMask(m_paletteCard->geometry().adjusted(-2, -2, 2, 2));
        else clearMask();
        update();
    });
    hdr->addWidget(m_pinBtn);

    auto* closeBtn = new QToolButton(m_paletteCard);
    closeBtn->setText(QStringLiteral("✕"));
    connect(closeBtn, &QToolButton::clicked, this, [this]() {
        if (m_pinBtn && m_pinBtn->isChecked()) m_pinBtn->setChecked(false);
        emit closeRequested();
    });
    hdr->addWidget(closeBtn);
    vbox->addLayout(hdr);

    auto* grid = new QGridLayout();
    grid->setSpacing(5);
    const struct { const char* id; const char* txt; } kSix[6] = {
        {"front", "Front (Ctrl+1)"}, {"back", "Back (Ctrl+2)"}, {"left", "Left (Ctrl+3)"},
        {"right", "Right (Ctrl+4)"}, {"top", "Top (Ctrl+5)"},   {"bottom", "Bottom (Ctrl+6)"}
    };
    for (int i = 0; i < 6; ++i) {
        auto* b = new QPushButton(QString::fromLatin1(kSix[i].txt), m_paletteCard);
        connect(b, &QPushButton::clicked, this, [this, vid = QString::fromLatin1(kSix[i].id)]() {
            emit standardViewPicked(vid);
        });
        grid->addWidget(b, i / 3, i % 3);
    }
    vbox->addLayout(grid);

    auto* axoRow = new QHBoxLayout();
    m_isoModeBtn = new QPushButton(QStringLiteral("Iso (Ctrl+7)"), m_paletteCard);
    m_dimModeBtn = new QPushButton(QStringLiteral("Dimetric"), m_paletteCard);
    m_triModeBtn = new QPushButton(QStringLiteral("Trimetric"), m_paletteCard);
    auto bindAxo = [this](QPushButton* btn, Model::AxonometricMode mode) {
        connect(btn, &QPushButton::clicked, this, [this, mode]() {
            setAxonometricMode(mode);
            emit axonometricModeChanged(m_axoMode);
            emit standardViewPicked(QStringLiteral("iso"));
        });
    };
    bindAxo(m_isoModeBtn, Model::AxonometricMode::Isometric);
    bindAxo(m_dimModeBtn, Model::AxonometricMode::Dimetric);
    bindAxo(m_triModeBtn, Model::AxonometricMode::Trimetric);
    axoRow->addWidget(m_isoModeBtn);
    axoRow->addWidget(m_dimModeBtn);
    axoRow->addWidget(m_triModeBtn);
    vbox->addLayout(axoRow);

    auto* normBtn = new QPushButton(QStringLiteral("⌖ Normal To / Flip 180° (Ctrl+8)"), m_paletteCard);
    normBtn->setStyleSheet(QStringLiteral("background:#0f3a5d; color:#f0f9ff; border:1px solid #38bdf8; font-weight:800; padding:6px;"));
    connect(normBtn, &QPushButton::clicked, this, &SpacebarOrientationOverlay::normalToClicked);
    vbox->addWidget(normBtn);

    auto* utilRow = new QHBoxLayout();
    auto* prevBtn = new QPushButton(QStringLiteral("↶ Prev View"), m_paletteCard);
    auto* saveBtn = new QPushButton(QStringLiteral("+ Save View"), m_paletteCard);
    connect(prevBtn, &QPushButton::clicked, this, &SpacebarOrientationOverlay::prevViewClicked);
    connect(saveBtn, &QPushButton::clicked, this, &SpacebarOrientationOverlay::saveNamedViewRequested);
    utilRow->addWidget(prevBtn);
    utilRow->addWidget(saveBtn);
    vbox->addLayout(utilRow);

    m_savedRow = new QHBoxLayout();
    vbox->addLayout(m_savedRow);

    updateModeButtons();
    buildSelectorZones();
    hide();
}

void SpacebarOrientationOverlay::setAxonometricMode(Model::AxonometricMode mode)
{
    m_axoMode = mode;
    updateModeButtons();
}

void SpacebarOrientationOverlay::updateModeButtons()
{
    const QString activeCss = QStringLiteral("background:#0284c7; color:white; border:1px solid #7dd3fc; font-weight:800;");
    m_isoModeBtn->setStyleSheet(m_axoMode == Model::AxonometricMode::Isometric ? activeCss : QString());
    m_dimModeBtn->setStyleSheet(m_axoMode == Model::AxonometricMode::Dimetric ? activeCss : QString());
    m_triModeBtn->setStyleSheet(m_axoMode == Model::AxonometricMode::Trimetric ? activeCss : QString());
}

void SpacebarOrientationOverlay::setSavedViewNames(const QStringList& names)
{
    while (QLayoutItem* it = m_savedRow->takeAt(0)) {
        if (QWidget* w = it->widget()) w->deleteLater();
        delete it;
    }
    const int n = std::min<int>(3, names.size());
    for (int i = 0; i < n; ++i) {
        auto* b = new QPushButton(names[i], m_paletteCard);
        b->setStyleSheet(QStringLiteral("font-size:10px; padding:3px 5px; background:#0c4a6e;"));
        connect(b, &QPushButton::clicked, this, [this, i]() { emit savedViewClicked(i); });
        m_savedRow->addWidget(b);
    }
}

void SpacebarOrientationOverlay::buildSelectorZones()
{
    m_zones.clear();
    const QPointF o(520.0, 84.0);
    auto trPoly = [&](std::initializer_list<QPointF> pts) {
        QPolygonF p;
        for (const QPointF& q : pts) p << (o + q);
        return p;
    };
    auto diamond = [&](double x, double y, double r) {
        return trPoly({{x, y - r}, {x + r, y}, {x, y + r}, {x - r, y}});
    };

    // 6 Principal Faces (3 exploded back paddles + 3 front-facing cube faces)
    m_zones.push_back({QStringLiteral("left"),   QStringLiteral("LEFT"),   trPoly({{4,42},{72,6},{86,80},{18,116}}), true, false});
    m_zones.push_back({QStringLiteral("back"),   QStringLiteral("BACK"),   trPoly({{308,6},{376,42},{362,116},{294,80}}), true, false});
    m_zones.push_back({QStringLiteral("bottom"), QStringLiteral("BOTTOM"), trPoly({{118,284},{190,320},{262,284},{190,250}}), true, false});
    m_zones.push_back({QStringLiteral("top"),    QStringLiteral("TOP"),    trPoly({{190,38},{280,82},{190,126},{100,82}}), false, false});
    m_zones.push_back({QStringLiteral("front"),  QStringLiteral("FRONT"),  trPoly({{100,82},{190,126},{190,236},{100,192}}), false, false});
    m_zones.push_back({QStringLiteral("right"),  QStringLiteral("RIGHT"),  trPoly({{190,126},{280,82},{280,192},{190,236}}), false, false});

    // 12 45-degree Edge Bevels (9 visible cube perimeter/inner edges + 3 back-paddle edges)
    m_zones.push_back({QStringLiteral("edge_0_1_1"),   QStringLiteral("Top-Front"),    diamond(145, 104, 9.5), false, true});
    m_zones.push_back({QStringLiteral("edge_1_1_0"),   QStringLiteral("Top-Right"),    diamond(235, 104, 9.5), false, true});
    m_zones.push_back({QStringLiteral("edge_1_0_1"),   QStringLiteral("Front-Right"),  diamond(190, 181, 9.5), false, true});
    m_zones.push_back({QStringLiteral("edge_-1_1_0"),  QStringLiteral("Top-Left"),     diamond(145, 60,  8.5), false, true});
    m_zones.push_back({QStringLiteral("edge_0_1_-1"),  QStringLiteral("Top-Back"),     diamond(235, 60,  8.5), false, true});
    m_zones.push_back({QStringLiteral("edge_-1_0_1"),  QStringLiteral("Front-Left"),   diamond(100, 137, 8.5), false, true});
    m_zones.push_back({QStringLiteral("edge_0_-1_1"),  QStringLiteral("Bottom-Front"), diamond(145, 214, 8.5), false, true});
    m_zones.push_back({QStringLiteral("edge_1_0_-1"),  QStringLiteral("Back-Right"),   diamond(280, 137, 8.5), false, true});
    m_zones.push_back({QStringLiteral("edge_1_-1_0"),  QStringLiteral("Bottom-Right"), diamond(235, 214, 8.5), false, true});
    m_zones.push_back({QStringLiteral("edge_-1_0_-1"), QStringLiteral("Back-Left"),    diamond(38,  24,  8.0), true,  true});
    m_zones.push_back({QStringLiteral("edge_-1_-1_0"), QStringLiteral("Bottom-Left"),  diamond(154, 266, 8.0), true,  true});
    m_zones.push_back({QStringLiteral("edge_0_-1_-1"), QStringLiteral("Bottom-Back"),  diamond(226, 266, 8.0), true,  true});

    // 8 Axonometric Corners (7 cube corners + back-bottom-left paddle corner = 26 total!)
    m_zones.push_back({QStringLiteral("iso"),             QStringLiteral("Isometric (+X+Y+Z)"), diamond(190, 126, 11.5), false, true});
    m_zones.push_back({QStringLiteral("corner_-1_1_1"),   QStringLiteral("Iso (-X+Y+Z)"),       diamond(100, 82,  10.0), false, true});
    m_zones.push_back({QStringLiteral("corner_1_1_-1"),   QStringLiteral("Iso (+X+Y-Z)"),       diamond(280, 82,  10.0), false, true});
    m_zones.push_back({QStringLiteral("corner_-1_1_-1"),  QStringLiteral("Iso (-X+Y-Z)"),       diamond(190, 38,  10.0), false, true});
    m_zones.push_back({QStringLiteral("corner_-1_-1_1"),  QStringLiteral("Iso (-X-Y+Z)"),       diamond(100, 192, 10.0), false, true});
    m_zones.push_back({QStringLiteral("corner_1_-1_1"),   QStringLiteral("Iso (+X-Y+Z)"),       diamond(190, 236, 10.0), false, true});
    m_zones.push_back({QStringLiteral("corner_1_-1_-1"),  QStringLiteral("Iso (+X-Y-Z)"),       diamond(280, 192, 10.0), false, true});
    m_zones.push_back({QStringLiteral("corner_-1_-1_-1"), QStringLiteral("Iso (-X-Y-Z)"),       diamond(190, 320, 9.5),  true,  true});
}

void SpacebarOrientationOverlay::paintEvent(QPaintEvent*)
{
    if (m_pinned) return;
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);

    for (size_t i = 0; i < m_zones.size(); ++i) {
        const auto& z = m_zones[i];
        const bool hov = (static_cast<int>(i) == m_hoverZone);
        if (z.isCornerOrEdge) {
            p.setPen(QPen(Qt::white, 1.4));
            p.setBrush(hov ? QColor("#0284c7") : QColor(245, 158, 11, 220));
            p.drawPolygon(z.poly);
            continue;
        }
        const QColor fill = hov ? QColor(14, 165, 233, 155)
                                : (z.isPaddle ? QColor(148, 163, 184, 105) : QColor(226, 232, 240, 138));
        p.setPen(QPen(hov ? QColor("#0284c7") : QColor("#475569"), hov ? 2.6 : 1.7));
        p.setBrush(fill);
        p.drawPolygon(z.poly);

        QPointF c(0, 0);
        for (const QPointF& pt : z.poly) c += pt;
        c /= std::max<qsizetype>(1, z.poly.size());
        const QRectF badge(c.x() - 34, c.y() - 10, 68, 20);
        p.setPen(Qt::NoPen);
        p.setBrush(hov ? QColor(12, 74, 110, 225) : QColor(15, 23, 42, 195));
        p.drawRoundedRect(badge, 4.0, 4.0);
        p.setPen(hov ? QColor("#ffffff") : QColor("#e2e8f0"));
        QFont f = font(); f.setPointSizeF(9.0); f.setBold(true); p.setFont(f);
        p.drawText(badge, Qt::AlignCenter, z.title);
    }

    if (m_hoverZone >= 0 && m_hoverZone < static_cast<int>(m_zones.size())) {
        const QRectF tip(736, 336, 208, 36);
        p.setPen(QPen(QColor("#38bdf8"), 1.2));
        p.setBrush(QColor(15, 23, 42, 235));
        p.drawRoundedRect(tip, 6, 6);
        p.setPen(QColor("#7dd3fc"));
        p.drawText(tip, Qt::AlignCenter, QStringLiteral("Preview: %1").arg(m_zones[static_cast<size_t>(m_hoverZone)].title));
    }
}

void SpacebarOrientationOverlay::mouseMoveEvent(QMouseEvent* ev)
{
    const QPointF pos = ev->position();
    int hit = -1;
    for (int i = static_cast<int>(m_zones.size()) - 1; i >= 0; --i) {
        if (m_zones[static_cast<size_t>(i)].poly.containsPoint(pos, Qt::OddEvenFill)) {
            hit = i;
            break;
        }
    }
    if (hit != m_hoverZone) { m_hoverZone = hit; update(); }
}

void SpacebarOrientationOverlay::mousePressEvent(QMouseEvent* ev)
{
    if (m_paletteCard->geometry().contains(ev->position().toPoint())) return;
    if (m_pinned) { ev->ignore(); return; }
    mouseMoveEvent(ev);
    if (ev->button() == Qt::LeftButton && m_hoverZone >= 0) {
        emit standardViewPicked(m_zones[static_cast<size_t>(m_hoverZone)].viewId);
        return;
    }
    emit closeRequested();
}

void SpacebarOrientationOverlay::keyPressEvent(QKeyEvent* ev)
{
    if (ev->key() == Qt::Key_Escape || ev->key() == Qt::Key_Space) {
        emit closeRequested();
        return;
    }
    QFrame::keyPressEvent(ev);
}

} // namespace TubeCAD::UI
