// libs/TubeCAD.UI/src/Shell/EngineeringStatusBarV2.cpp
#include <TubeCAD/UI/Shell/EngineeringStatusBarV2.h>

#include <QButtonGroup>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QSignalBlocker>
#include <QStyle>
#include <QToolButton>

#include <algorithm>

namespace TubeCAD::UI {

namespace {

QFrame* makeStatusSep(QWidget* parent)
{
    auto* sep = new QFrame(parent);
    sep->setObjectName(QStringLiteral("StatusBarDivider"));
    sep->setFrameShape(QFrame::VLine);
    sep->setFixedWidth(1);
    sep->setFixedHeight(14);
    return sep;
}

} // namespace

EngineeringStatusBarV2::EngineeringStatusBarV2(QWidget* parent)
    : QFrame(parent)
{
    setObjectName(QStringLiteral("EngineeringStatusBarV2"));
    setAttribute(Qt::WA_StyledBackground, true);
    setFixedHeight(26);

    auto* row = new QHBoxLayout(this);
    row->setContentsMargins(10, 0, 10, 0);
    row->setSpacing(8);

    m_statusDot = new QLabel(this);
    m_statusDot->setObjectName(QStringLiteral("StatusBarDot"));
    m_statusDot->setFixedSize(7, 7);
    m_statusDot->setProperty("state", QStringLiteral("ready"));
    row->addWidget(m_statusDot);

    m_promptLabel = new QLabel(QStringLiteral("Ready"), this);
    m_promptLabel->setObjectName(QStringLiteral("StatusBarPrompt"));
    m_promptLabel->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    m_promptLabel->setMinimumWidth(110);
    row->addWidget(m_promptLabel, 1);

    m_instantMeasureBadge = new QLabel(this);
    m_instantMeasureBadge->setObjectName(QStringLiteral("StatusBarMeasureBadge"));
    m_instantMeasureBadge->hide();
    row->addWidget(m_instantMeasureBadge);

    row->addWidget(makeStatusSep(this));

    auto* filterLbl = new QLabel(QStringLiteral("Filter:"), this);
    filterLbl->setObjectName(QStringLiteral("StatusBarFilterLabel"));
    row->addWidget(filterLbl);

    m_filterGroup = new QButtonGroup(this);
    m_filterGroup->setExclusive(true);
    static const char* kFilterNames[4] = {"All", "Face", "Edge", "Body"};
    for (int i = 0; i < 4; ++i) {
        auto* btn = new QToolButton(this);
        btn->setObjectName(QStringLiteral("StatusFilter_%1").arg(QString::fromLatin1(kFilterNames[i])));
        btn->setText(QString::fromLatin1(kFilterNames[i]));
        btn->setProperty("statusFilterPill", true);
        btn->setCheckable(true);
        btn->setChecked(i == FilterAll);
        btn->setAutoRaise(true);
        btn->setCursor(Qt::PointingHandCursor);
        btn->setFixedHeight(20);
        m_filterGroup->addButton(btn, i);
        m_filterBtns[i] = btn;
        row->addWidget(btn);
    }
    connect(m_filterGroup, &QButtonGroup::idClicked, this, [this](int id) {
        m_filterMode = std::clamp(id, 0, 3);
        emit selectionFilterChanged(m_filterMode);
    });

    row->addWidget(makeStatusSep(this));

    m_coordsLabel = new QLabel(QStringLiteral("X 0.0  Y 0.0  Z 0.0"), this);
    m_coordsLabel->setObjectName(QStringLiteral("StatusBarCoords"));
    m_coordsLabel->setMinimumWidth(148);
    row->addWidget(m_coordsLabel);

    m_dofPill = new QLabel(this);
    m_dofPill->setObjectName(QStringLiteral("StatusBarDofPill"));
    m_dofPill->hide();
    row->addWidget(m_dofPill);

    row->addWidget(makeStatusSep(this));

    m_polygonLabel = new QLabel(QStringLiteral("0 tris"), this);
    m_polygonLabel->setObjectName(QStringLiteral("StatusBarPolygons"));
    row->addWidget(m_polygonLabel);

    row->addWidget(makeStatusSep(this));

    m_unitBtn = new QToolButton(this);
    m_unitBtn->setObjectName(QStringLiteral("StatusBarUnitBadge"));
    m_unitBtn->setText(QStringLiteral("MMGS"));
    m_unitBtn->setToolTip(QStringLiteral("Document Units: Millimeter, Gram, Second (mm)"));
    m_unitBtn->setAutoRaise(true);
    m_unitBtn->setCursor(Qt::PointingHandCursor);
    m_unitBtn->setFixedHeight(20);
    connect(m_unitBtn, &QToolButton::clicked, this, &EngineeringStatusBarV2::unitsClicked);
    row->addWidget(m_unitBtn);
}

void EngineeringStatusBarV2::setPromptText(const QString& text, bool accentActive)
{
    if (m_promptLabel) m_promptLabel->setText(text.isEmpty() ? QStringLiteral("Ready") : text);
    if (m_statusDot) {
        m_statusDot->setProperty("state", accentActive ? QStringLiteral("active") : QStringLiteral("ready"));
        m_statusDot->style()->unpolish(m_statusDot);
        m_statusDot->style()->polish(m_statusDot);
    }
}

QString EngineeringStatusBarV2::promptText() const
{
    return m_promptLabel ? m_promptLabel->text() : QString();
}

void EngineeringStatusBarV2::setInstantMeasureText(const QString& text)
{
    if (!m_instantMeasureBadge) return;
    const QString trimmed = text.trimmed();
    m_instantMeasureBadge->setText(trimmed);
    m_instantMeasureBadge->setVisible(!trimmed.isEmpty());
}

QString EngineeringStatusBarV2::instantMeasureText() const
{
    return m_instantMeasureBadge ? m_instantMeasureBadge->text() : QString();
}

void EngineeringStatusBarV2::setSelectionFilter(int filterMode)
{
    const int clamped = std::clamp(filterMode, 0, 3);
    m_filterMode = clamped;
    if (m_filterBtns[clamped]) {
        const QSignalBlocker blocker(m_filterGroup);
        m_filterBtns[clamped]->setChecked(true);
    }
}

void EngineeringStatusBarV2::setCursorCoords(double xMm, double yMm, double zMm, bool valid)
{
    if (!m_coordsLabel) return;
    if (!valid) {
        m_coordsLabel->setText(QStringLiteral("X --  Y --  Z --"));
        return;
    }
    m_coordsLabel->setText(QStringLiteral("X %1  Y %2  Z %3")
        .arg(xMm, 0, 'f', 1).arg(yMm, 0, 'f', 1).arg(zMm, 0, 'f', 1));
}

QString EngineeringStatusBarV2::cursorCoordsText() const
{
    return m_coordsLabel ? m_coordsLabel->text() : QString();
}

void EngineeringStatusBarV2::setSketchDofState(bool inSketch, int dof, bool hasConflict)
{
    if (!m_dofPill) return;
    if (!inSketch) {
        m_dofPill->hide();
        return;
    }
    if (hasConflict) {
        m_dofPill->setText(QStringLiteral("Over Defined"));
        m_dofPill->setProperty("dofState", QStringLiteral("over"));
    } else if (dof <= 0) {
        m_dofPill->setText(QStringLiteral("Fully Defined"));
        m_dofPill->setProperty("dofState", QStringLiteral("full"));
    } else {
        m_dofPill->setText(QStringLiteral("(-) Under Defined (%1 DOF)").arg(dof));
        m_dofPill->setProperty("dofState", QStringLiteral("under"));
    }
    m_dofPill->style()->unpolish(m_dofPill);
    m_dofPill->style()->polish(m_dofPill);
    m_dofPill->show();
}

QString EngineeringStatusBarV2::sketchDofText() const
{
    return (m_dofPill && !m_dofPill->isHidden()) ? m_dofPill->text() : QString();
}

void EngineeringStatusBarV2::setPolygonStatus(const QString& text)
{
    if (m_polygonLabel) m_polygonLabel->setText(text.isEmpty() ? QStringLiteral("0 tris") : text);
}

QString EngineeringStatusBarV2::polygonStatus() const
{
    return m_polygonLabel ? m_polygonLabel->text() : QString();
}

void EngineeringStatusBarV2::setUnitBadge(const QString& unitText)
{
    if (m_unitBtn && !unitText.isEmpty()) m_unitBtn->setText(unitText);
}

QString EngineeringStatusBarV2::unitBadge() const
{
    return m_unitBtn ? m_unitBtn->text() : QString();
}

} // namespace TubeCAD::UI
