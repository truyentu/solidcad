// libs/TubeCAD.UI/src/Shell/ViewportHudOverlay.cpp
#include <TubeCAD/UI/Shell/ViewportHudOverlay.h>

#include <TubeCAD/UI/Shell/ThemeManager.h>
#include <TubeCAD/UI/Widgets/SolidWorksHudWidgets.h>

#include <QHBoxLayout>
#include <QLabel>
#include <QSignalBlocker>
#include <QSlider>
#include <QToolButton>

#include <algorithm>
#include <cmath>

namespace TubeCAD::UI {

namespace {
constexpr int kTopOffsetPx = 10;
constexpr int kLeftViewCubeReservePx = 166;
} // namespace

ViewportHudOverlay::ViewportHudOverlay(QWidget* parent)
    : QFrame(parent)
{
    setObjectName(QStringLiteral("ViewportHudOverlay"));
    setFrameShape(QFrame::StyledPanel);

    auto* layout = new QHBoxLayout(this);
    layout->setContentsMargins(6, 3, 6, 3);
    layout->setSpacing(3);

    auto* stlLabel = new QLabel(QStringLiteral("STL"), this);
    stlLabel->setToolTip(QStringLiteral("STL Mesh Opacity"));
    layout->addWidget(stlLabel);

    m_opacitySlider = new QSlider(Qt::Horizontal, this);
    m_opacitySlider->setObjectName(QStringLiteral("HudStlOpacitySlider"));
    m_opacitySlider->setRange(0, 100);
    m_opacitySlider->setValue(100);
    m_opacitySlider->setFixedWidth(56);
    m_opacitySlider->setToolTip(QStringLiteral("Adjust STL mesh transparency (0% - 100%)"));
    layout->addWidget(m_opacitySlider);

    m_opacityValueLabel = new QLabel(QStringLiteral("100%"), this);
    m_opacityValueLabel->setObjectName(QStringLiteral("HudStlOpacityLabel"));
    m_opacityValueLabel->setFixedWidth(32);
    m_opacityValueLabel->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    layout->addWidget(m_opacityValueLabel);

    connect(m_opacitySlider, &QSlider::valueChanged, this, [this](int percent) {
        const int clamped = std::clamp(percent, 0, 100);
        m_opacityValueLabel->setText(QStringLiteral("%1%").arg(clamped));
        emit stlOpacityChanged(static_cast<double>(clamped) / 100.0);
    });

    layout->addWidget(createDivider());

    m_lockStlButton = createHudButton(
        QStringLiteral("HudLockStlButton"), QStringLiteral("Lock STL"), QString(),
        QStringLiteral("Prevent accidental STL mesh picking"), true);
    connect(m_lockStlButton, &QToolButton::toggled, this, &ViewportHudOverlay::stlLockToggled);
    layout->addWidget(m_lockStlButton);

    m_cropBoxButton = createHudButton(
        QStringLiteral("HudCropBoxButton"), QStringLiteral("Crop"), QStringLiteral("crop_box"),
        QStringLiteral("Toggle STL Workzone Crop Box"), true);
    connect(m_cropBoxButton, &QToolButton::toggled, this, &ViewportHudOverlay::cropBoxToggled);
    layout->addWidget(m_cropBoxButton);

    m_liveSliceButton = createHudButton(
        QStringLiteral("HudLiveSliceButton"), QStringLiteral("Slice"), QStringLiteral("live_slice"),
        QStringLiteral("Toggle Live STL Cross-Section Slice"), true);
    connect(m_liveSliceButton, &QToolButton::toggled, this, &ViewportHudOverlay::liveSliceToggled);
    layout->addWidget(m_liveSliceButton);

    m_autoClipButton = createHudButton(
        QStringLiteral("HudAutoClipButton"), QStringLiteral("Auto-Clip"), QString(),
        QStringLiteral("Auto-clip STL geometry in front of active sketch plane"), true);
    connect(m_autoClipButton, &QToolButton::toggled, this, &ViewportHudOverlay::autoClipToggled);
    layout->addWidget(m_autoClipButton);

    layout->addWidget(createDivider());

    m_measureButton = createHudButton(
        QStringLiteral("HudMeasureButton"), QStringLiteral("Measure"), QStringLiteral("measure"),
        QStringLiteral("Quick 3D Distance / Angle Measurement"), false);
    connect(m_measureButton, &QToolButton::clicked, this, &ViewportHudOverlay::measureClicked);
    layout->addWidget(m_measureButton);

    m_section3DButton = createHudButton(
        QStringLiteral("HudSection3DButton"), QStringLiteral("Sec 3D"), QStringLiteral("section_3d"),
        QStringLiteral("Toggle Hardware 3D CAD Section View"), true);
    connect(m_section3DButton, &QToolButton::toggled, this, &ViewportHudOverlay::section3DToggled);
    layout->addWidget(m_section3DButton);

    m_massPropsButton = createHudButton(
        QStringLiteral("HudMassPropsButton"), QStringLiteral("Mass"), QStringLiteral("mass_props"),
        QStringLiteral("Evaluate Mass Properties & 3D Center of Mass (excludes STL)"), false);
    connect(m_massPropsButton, &QToolButton::clicked, this, &ViewportHudOverlay::massPropsClicked);
    layout->addWidget(m_massPropsButton);

    layout->addWidget(createDivider());

    m_orientButton = createHudButton(
        QStringLiteral("HudOrientButton"), QStringLiteral("Orient"), QStringLiteral("iso_view"),
        QStringLiteral("Open 26-View Orientation & View Selector Cube (Spacebar)"), false);
    connect(m_orientButton, &QToolButton::clicked, this, &ViewportHudOverlay::orientPaletteRequested);
    layout->addWidget(m_orientButton);

    m_normalToButton = createHudButton(
        QStringLiteral("HudNormalToButton"), QStringLiteral("Normal"), QString(),
        QStringLiteral("Align camera Normal To Plane / Face / Sketch (Ctrl+8; press again to flip 180°)"), false);
    connect(m_normalToButton, &QToolButton::clicked, this, &ViewportHudOverlay::normalToRequested);
    layout->addWidget(m_normalToButton);

    m_sketchDivider = createDivider();
    m_sketchDivider->hide();
    layout->addWidget(m_sketchDivider);

    m_sketchNumericButton = createHudButton(
        QStringLiteral("HudSketchNumericButton"), QStringLiteral("⌨ Numeric · Auto-Rel"), QString(),
        QStringLiteral("On-Screen Numeric Input & Auto-Relations while sketching"), true);
    m_sketchNumericButton->setChecked(true);
    m_sketchNumericButton->hide();
    connect(m_sketchNumericButton, &QToolButton::toggled, this, &ViewportHudOverlay::sketchNumericToggled);
    layout->addWidget(m_sketchNumericButton);

    adjustSize();
}

QFrame* ViewportHudOverlay::createDivider()
{
    auto* divider = new QFrame(this);
    divider->setProperty("hudDivider", true);
    divider->setFrameShape(QFrame::VLine);
    divider->setFixedHeight(18);
    return divider;
}

QToolButton* ViewportHudOverlay::createHudButton(
    const QString& objectName, const QString& label, const QString& iconName,
    const QString& tooltip, bool checkable)
{
    auto* btn = new QToolButton(this);
    btn->setObjectName(objectName);
    btn->setText(label);
    btn->setToolTip(tooltip);
    btn->setCheckable(checkable);
    if (!iconName.isEmpty()) {
        btn->setIcon(ThemeManager::fusionIcon(iconName, 16));
        btn->setIconSize(QSize(16, 16));
        btn->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    } else {
        btn->setToolButtonStyle(Qt::ToolButtonTextOnly);
    }
    return btn;
}

void ViewportHudOverlay::setStlOpacity(double opacity01)
{
    if (!std::isfinite(opacity01)) return;
    const int percent = static_cast<int>(std::lround(std::clamp(opacity01, 0.0, 1.0) * 100.0));
    const QSignalBlocker blocker(m_opacitySlider);
    m_opacitySlider->setValue(percent);
    m_opacityValueLabel->setText(QStringLiteral("%1%").arg(percent));
}

double ViewportHudOverlay::stlOpacity() const { return static_cast<double>(m_opacitySlider->value()) / 100.0; }
void ViewportHudOverlay::setStlLocked(bool locked) { const QSignalBlocker b(m_lockStlButton); m_lockStlButton->setChecked(locked); }
bool ViewportHudOverlay::isStlLocked() const { return m_lockStlButton->isChecked(); }
void ViewportHudOverlay::setCropBoxEnabled(bool enabled) { const QSignalBlocker b(m_cropBoxButton); m_cropBoxButton->setChecked(enabled); }
bool ViewportHudOverlay::isCropBoxEnabled() const { return m_cropBoxButton->isChecked(); }
void ViewportHudOverlay::setLiveSliceEnabled(bool enabled) { const QSignalBlocker b(m_liveSliceButton); m_liveSliceButton->setChecked(enabled); }
bool ViewportHudOverlay::isLiveSliceEnabled() const { return m_liveSliceButton->isChecked(); }
void ViewportHudOverlay::setAutoClipEnabled(bool enabled) { const QSignalBlocker b(m_autoClipButton); m_autoClipButton->setChecked(enabled); }
bool ViewportHudOverlay::isAutoClipEnabled() const { return m_autoClipButton->isChecked(); }

void ViewportHudOverlay::setSketchControlsVisible(bool visible)
{
    if (m_cropBoxButton) m_cropBoxButton->setVisible(!visible);
    if (m_measureButton) m_measureButton->setVisible(!visible);
    if (m_section3DButton) m_section3DButton->setVisible(!visible);
    if (m_massPropsButton) m_massPropsButton->setVisible(!visible);
    if (m_sketchDivider) m_sketchDivider->setVisible(visible);
    if (m_sketchNumericButton) m_sketchNumericButton->setVisible(visible);
    adjustSize();
    if (QWidget* p = parentWidget()) repositionInParent(p->rect());
}

void ViewportHudOverlay::setSketchNumericEnabled(bool enabled)
{
    if (!m_sketchNumericButton) return;
    const QSignalBlocker b(m_sketchNumericButton);
    m_sketchNumericButton->setChecked(enabled);
}

bool ViewportHudOverlay::isSketchNumericEnabled() const
{
    return m_sketchNumericButton && m_sketchNumericButton->isChecked();
}

void ViewportHudOverlay::setSection3DEnabled(bool enabled)
{
    if (!m_section3DButton) return;
    const QSignalBlocker b(m_section3DButton);
    m_section3DButton->setChecked(enabled);
}

bool ViewportHudOverlay::isSection3DEnabled() const
{
    return m_section3DButton && m_section3DButton->isChecked();
}

void ViewportHudOverlay::repositionInParent(const QRect& parentRect)
{
    if (layout() != nullptr) layout()->activate();
    const QSize naturalSize = sizeHint().expandedTo(minimumSizeHint());

    if (!parentRect.isValid() || parentRect.width() <= 0 || parentRect.height() <= 0) {
        resize(naturalSize);
        move(0, kTopOffsetPx);
        raise();
        return;
    }

    int rightLimit = parentRect.left() + parentRect.width() - 8;
    if (QWidget* p = parentWidget()) {
        for (QObject* ch : p->children()) {
            auto* cc = qobject_cast<ConfirmationCornerWidget*>(ch);
            if (cc && !cc->isHidden()) {
                const int ccW = std::max(cc->width(), cc->sizeHint().width());
                const int ccLeft = std::max(8, parentRect.width() - ccW - 12);
                rightLimit = std::min(rightLimit, ccLeft - 10);
            }
        }
    }

    const int minLeft = parentRect.left() + 8;
    const int availW = std::max(140, rightLimit - minLeft);
    const int finalW = std::min(naturalSize.width(), availW);
    resize(finalW, naturalSize.height());

    const int maxRight = std::max(minLeft, rightLimit - finalW);
    const int centeredX = parentRect.left() + (parentRect.width() - finalW) / 2;
    const int clampedX = std::clamp(centeredX, minLeft, maxRight);
    const int maxY = std::max(parentRect.top(), parentRect.top() + parentRect.height() - naturalSize.height());
    move(clampedX, std::clamp(parentRect.top() + kTopOffsetPx, parentRect.top(), maxY));
    raise();
}

} // namespace TubeCAD::UI
