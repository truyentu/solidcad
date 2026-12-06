// libs/TubeCAD.UI/src/Shell/HeadsUpViewPillV2.cpp
#include <TubeCAD/UI/Shell/HeadsUpViewPillV2.h>
#include <TubeCAD/UI/Shell/ThemeManager.h>

#include <QAction>
#include <QActionGroup>
#include <QCheckBox>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QMenu>
#include <QSignalBlocker>
#include <QSlider>
#include <QStyle>
#include <QToolButton>
#include <QVBoxLayout>

#include <algorithm>
#include <cmath>

namespace TubeCAD::UI {

namespace {

QToolButton* makePillIconBtn(QWidget* parent, const QString& objName,
                             const QString& iconName, const QString& tooltip, bool checkable = false)
{
    auto* btn = new QToolButton(parent);
    btn->setObjectName(objName);
    btn->setIcon(ThemeManager::fusionIcon(iconName, 16));
    btn->setIconSize(QSize(16, 16));
    btn->setToolButtonStyle(Qt::ToolButtonIconOnly);
    btn->setToolTip(tooltip);
    btn->setCheckable(checkable);
    btn->setAutoRaise(true);
    btn->setCursor(Qt::PointingHandCursor);
    btn->setFixedHeight(26);
    btn->setMinimumWidth(28);
    return btn;
}

QFrame* makeVDivider(QWidget* parent)
{
    auto* sep = new QFrame(parent);
    sep->setObjectName(QStringLiteral("HeadsUpPillDivider"));
    sep->setFrameShape(QFrame::VLine);
    sep->setFixedWidth(1);
    sep->setFixedHeight(16);
    return sep;
}

} // namespace

// =============================================================================
// ScanLensPopover
// =============================================================================
ScanLensPopover::ScanLensPopover(QWidget* parent)
    : QFrame(parent)
{
    setObjectName(QStringLiteral("ScanLensPopover"));
    setAttribute(Qt::WA_StyledBackground, true);
    setFixedWidth(226);

    auto* vbox = new QVBoxLayout(this);
    vbox->setContentsMargins(10, 9, 10, 9);
    vbox->setSpacing(6);

    auto* hdr = new QHBoxLayout();
    hdr->setContentsMargins(0, 0, 0, 0);
    m_titleLabel = new QLabel(QStringLiteral("Scan Lens"), this);
    m_titleLabel->setObjectName(QStringLiteral("ScanLensTitle"));
    m_opacityValueLabel = new QLabel(QStringLiteral("65%"), this);
    m_opacityValueLabel->setObjectName(QStringLiteral("ScanLensOpacityValue"));
    hdr->addWidget(m_titleLabel, 1);
    hdr->addWidget(m_opacityValueLabel);
    vbox->addLayout(hdr);

    m_opacitySlider = new QSlider(Qt::Horizontal, this);
    m_opacitySlider->setObjectName(QStringLiteral("ScanLensOpacitySlider"));
    m_opacitySlider->setRange(5, 100);
    m_opacitySlider->setValue(65);
    connect(m_opacitySlider, &QSlider::valueChanged, this, [this](int pct) {
        m_opacityValueLabel->setText(QStringLiteral("%1%").arg(pct));
        emit stlOpacityChanged(static_cast<double>(pct) / 100.0);
    });
    vbox->addWidget(m_opacitySlider);

    m_lockCheck = new QCheckBox(QStringLiteral("Lock STL Scan (prevent picking)"), this);
    m_lockCheck->setObjectName(QStringLiteral("ScanLensLockCheck"));
    connect(m_lockCheck, &QCheckBox::toggled, this, &ScanLensPopover::stlLockToggled);
    vbox->addWidget(m_lockCheck);

    m_cropCheck = new QCheckBox(QStringLiteral("Crop Box Clipping"), this);
    m_cropCheck->setObjectName(QStringLiteral("ScanLensCropCheck"));
    connect(m_cropCheck, &QCheckBox::toggled, this, &ScanLensPopover::cropBoxToggled);
    vbox->addWidget(m_cropCheck);

    m_sliceCheck = new QCheckBox(QStringLiteral("Live Cross-Section Slice"), this);
    m_sliceCheck->setObjectName(QStringLiteral("ScanLensSliceCheck"));
    connect(m_sliceCheck, &QCheckBox::toggled, this, &ScanLensPopover::liveSliceToggled);
    vbox->addWidget(m_sliceCheck);

    m_autoClipCheck = new QCheckBox(QStringLiteral("Auto-Clip on Sketch Plane"), this);
    m_autoClipCheck->setObjectName(QStringLiteral("ScanLensAutoClipCheck"));
    connect(m_autoClipCheck, &QCheckBox::toggled, this, &ScanLensPopover::autoClipToggled);
    vbox->addWidget(m_autoClipCheck);

    setDarkTheme(false);
    adjustSize();
    hide();
}

void ScanLensPopover::setStlOpacity(double opacity01)
{
    const int pct = std::clamp(static_cast<int>(std::lround(opacity01 * 100.0)), 5, 100);
    const QSignalBlocker blocker(m_opacitySlider);
    m_opacitySlider->setValue(pct);
    m_opacityValueLabel->setText(QStringLiteral("%1%").arg(pct));
}

double ScanLensPopover::stlOpacity() const
{
    return m_opacitySlider ? static_cast<double>(m_opacitySlider->value()) / 100.0 : 0.65;
}

void ScanLensPopover::setStlLocked(bool locked)
{
    const QSignalBlocker blocker(m_lockCheck);
    m_lockCheck->setChecked(locked);
}

bool ScanLensPopover::isStlLocked() const
{
    return m_lockCheck && m_lockCheck->isChecked();
}

void ScanLensPopover::setCropBoxEnabled(bool enabled)
{
    const QSignalBlocker blocker(m_cropCheck);
    m_cropCheck->setChecked(enabled);
}

void ScanLensPopover::setLiveSliceEnabled(bool enabled)
{
    const QSignalBlocker blocker(m_sliceCheck);
    m_sliceCheck->setChecked(enabled);
}

void ScanLensPopover::setAutoClipEnabled(bool enabled)
{
    const QSignalBlocker blocker(m_autoClipCheck);
    m_autoClipCheck->setChecked(enabled);
}

void ScanLensPopover::setDarkTheme(bool dark)
{
    setProperty("darkTheme", dark);
    style()->unpolish(this);
    style()->polish(this);
    update();
}

void ScanLensPopover::openBelow(QWidget* anchor, const QRect& parentBounds)
{
    if (!anchor || !parentWidget()) return;
    adjustSize();
    const QPoint anchorBottomCenter = anchor->mapTo(parentWidget(), QPoint(anchor->width() / 2, anchor->height()));
    const int x = std::clamp(anchorBottomCenter.x() - width() / 2, 8,
                             std::max(8, parentBounds.width() - width() - 8));
    const int y = std::clamp(anchorBottomCenter.y() + 6, 8,
                             std::max(8, parentBounds.height() - height() - 8));
    move(x, y);
    show();
    raise();
}

// =============================================================================
// HeadsUpViewPillV2
// =============================================================================
HeadsUpViewPillV2::HeadsUpViewPillV2(QWidget* parent)
    : QFrame(parent)
{
    setObjectName(QStringLiteral("HeadsUpViewPillV2"));
    setAttribute(Qt::WA_StyledBackground, true);
    setFixedHeight(32);

    auto* row = new QHBoxLayout(this);
    row->setContentsMargins(6, 3, 6, 3);
    row->setSpacing(3);

    m_zoomFitBtn = makePillIconBtn(this, QStringLiteral("HeadsUpZoomFitBtn"),
                                   QStringLiteral("reset_view"), QStringLiteral("Zoom to Fit (F)"));
    connect(m_zoomFitBtn, &QToolButton::clicked, this, &HeadsUpViewPillV2::zoomFitRequested);
    row->addWidget(m_zoomFitBtn);

    m_sectionBtn = makePillIconBtn(this, QStringLiteral("HeadsUpSectionBtn"),
                                   QStringLiteral("section_3d"), QStringLiteral("Section View 3D"), true);
    connect(m_sectionBtn, &QToolButton::toggled, this, &HeadsUpViewPillV2::section3DToggled);
    row->addWidget(m_sectionBtn);

    row->addWidget(makeVDivider(this));

    m_scanLensBtn = new QToolButton(this);
    m_scanLensBtn->setObjectName(QStringLiteral("HeadsUpScanLensBtn"));
    m_scanLensBtn->setIcon(ThemeManager::fusionIcon(QStringLiteral("xray_view"), 15));
    m_scanLensBtn->setIconSize(QSize(15, 15));
    m_scanLensBtn->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    m_scanLensBtn->setCheckable(true);
    m_scanLensBtn->setAutoRaise(true);
    m_scanLensBtn->setCursor(Qt::PointingHandCursor);
    m_scanLensBtn->setFixedHeight(26);
    m_scanLensBtn->setToolTip(QStringLiteral("Scan Lens: STL Opacity, Lock, Crop Box & Live Slice"));
    connect(m_scanLensBtn, &QToolButton::clicked, this, &HeadsUpViewPillV2::toggleScanLensPopover);
    row->addWidget(m_scanLensBtn);

    row->addWidget(makeVDivider(this));

    m_orientBtn = makePillIconBtn(this, QStringLiteral("HeadsUpOrientBtn"),
                                  QStringLiteral("iso_view"), QStringLiteral("View Orientation 26-Cube (Space)"));
    connect(m_orientBtn, &QToolButton::clicked, this, &HeadsUpViewPillV2::orientPaletteRequested);
    row->addWidget(m_orientBtn);

    m_normalBtn = makePillIconBtn(this, QStringLiteral("HeadsUpNormalBtn"),
                                  QStringLiteral("view_front"), QStringLiteral("Normal To Plane / Face (Ctrl+8)"));
    connect(m_normalBtn, &QToolButton::clicked, this, &HeadsUpViewPillV2::normalToRequested);
    row->addWidget(m_normalBtn);

    m_displayStyleBtn = makePillIconBtn(this, QStringLiteral("HeadsUpDisplayStyleBtn"),
                                        QStringLiteral("display_style"), QStringLiteral("Display Style"));
    m_displayStyleBtn->setPopupMode(QToolButton::InstantPopup);
    m_displayStyleMenu = new QMenu(m_displayStyleBtn);
    auto* styleGroup = new QActionGroup(m_displayStyleMenu);
    styleGroup->setExclusive(true);
    const std::pair<const char*, DisplayStyleMode> kModes[] = {
        {"Shaded with Edges", DisplayStyleMode::ShadedWithEdges},
        {"Shaded (No Edges)", DisplayStyleMode::Shaded},
        {"Wireframe", DisplayStyleMode::Wireframe},
        {"X-Ray Translucent", DisplayStyleMode::XRay}
    };
    for (const auto& [label, mode] : kModes) {
        QAction* act = m_displayStyleMenu->addAction(QString::fromLatin1(label));
        act->setCheckable(true);
        act->setChecked(mode == m_displayStyle);
        styleGroup->addAction(act);
        connect(act, &QAction::triggered, this, [this, mode]() {
            m_displayStyle = mode;
            emit displayStyleChanged(mode);
        });
    }
    m_displayStyleBtn->setMenu(m_displayStyleMenu);
    row->addWidget(m_displayStyleBtn);

    m_scanPopover = new ScanLensPopover(parent ? parent : this);
    connect(m_scanPopover, &ScanLensPopover::stlOpacityChanged, this, [this](double v) {
        m_opacity01 = v;
        updateScanLensLabel();
        emit stlOpacityChanged(v);
    });
    connect(m_scanPopover, &ScanLensPopover::stlLockToggled, this, &HeadsUpViewPillV2::stlLockToggled);
    connect(m_scanPopover, &ScanLensPopover::cropBoxToggled, this, &HeadsUpViewPillV2::cropBoxToggled);
    connect(m_scanPopover, &ScanLensPopover::liveSliceToggled, this, &HeadsUpViewPillV2::liveSliceToggled);
    connect(m_scanPopover, &ScanLensPopover::autoClipToggled, this, &HeadsUpViewPillV2::autoClipToggled);

    updateScanLensLabel();
    adjustSize();
}

void HeadsUpViewPillV2::updateScanLensLabel()
{
    if (!m_scanLensBtn) return;
    const int pct = std::clamp(static_cast<int>(std::lround(m_opacity01 * 100.0)), 5, 100);
    m_scanLensBtn->setText(QStringLiteral("%1% \u25BE").arg(pct));
    adjustSize();
}

void HeadsUpViewPillV2::repositionInParent(const QRect& parentRect)
{
    if (!parentRect.isValid() || parentRect.width() <= 0) return;
    adjustSize();
    const int x = std::max(12, (parentRect.width() - width()) / 2);
    move(x, 10);
    raise();
    if (m_scanPopover && m_scanPopover->isVisible()) {
        m_scanPopover->openBelow(m_scanLensBtn, parentRect);
    }
}

void HeadsUpViewPillV2::setDarkTheme(bool dark)
{
    setProperty("darkTheme", dark);
    style()->unpolish(this);
    style()->polish(this);
    if (m_scanPopover) m_scanPopover->setDarkTheme(dark);
    update();
}

void HeadsUpViewPillV2::setSection3DActive(bool active)
{
    if (!m_sectionBtn) return;
    const QSignalBlocker blocker(m_sectionBtn);
    m_sectionBtn->setChecked(active);
}

bool HeadsUpViewPillV2::isSection3DActive() const
{
    return m_sectionBtn && m_sectionBtn->isChecked();
}

void HeadsUpViewPillV2::setDisplayStyle(DisplayStyleMode mode)
{
    m_displayStyle = mode;
    if (!m_displayStyleMenu) return;
    const auto acts = m_displayStyleMenu->actions();
    const int idx = static_cast<int>(mode);
    if (idx >= 0 && idx < acts.size()) {
        const QSignalBlocker blocker(acts[idx]);
        acts[idx]->setChecked(true);
    }
}

void HeadsUpViewPillV2::setStlOpacity(double opacity01)
{
    m_opacity01 = std::clamp(opacity01, 0.05, 1.0);
    if (m_scanPopover) m_scanPopover->setStlOpacity(m_opacity01);
    updateScanLensLabel();
}

double HeadsUpViewPillV2::stlOpacity() const { return m_opacity01; }

void HeadsUpViewPillV2::setStlLocked(bool locked)
{
    if (m_scanPopover) m_scanPopover->setStlLocked(locked);
}

bool HeadsUpViewPillV2::isStlLocked() const
{
    return m_scanPopover && m_scanPopover->isStlLocked();
}

void HeadsUpViewPillV2::setCropBoxEnabled(bool enabled)
{
    if (m_scanPopover) m_scanPopover->setCropBoxEnabled(enabled);
}

void HeadsUpViewPillV2::setLiveSliceEnabled(bool enabled)
{
    if (m_scanPopover) m_scanPopover->setLiveSliceEnabled(enabled);
}

void HeadsUpViewPillV2::setAutoClipEnabled(bool enabled)
{
    if (m_scanPopover) m_scanPopover->setAutoClipEnabled(enabled);
}

void HeadsUpViewPillV2::toggleScanLensPopover()
{
    if (!m_scanPopover) return;
    if (m_scanPopover->isVisible()) {
        hideScanLensPopover();
        return;
    }
    const QRect bounds = parentWidget() ? parentWidget()->rect() : QRect(0, 0, 800, 600);
    m_scanPopover->openBelow(m_scanLensBtn, bounds);
    if (m_scanLensBtn) m_scanLensBtn->setChecked(true);
}

void HeadsUpViewPillV2::hideScanLensPopover()
{
    if (m_scanPopover) m_scanPopover->hide();
    if (m_scanLensBtn) {
        const QSignalBlocker blocker(m_scanLensBtn);
        m_scanLensBtn->setChecked(false);
    }
}

} // namespace TubeCAD::UI
