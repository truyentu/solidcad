// src/app/SurfaceWave2Cards.cpp
#include "SurfaceWave2Cards.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QListWidget>
#include <QPushButton>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QVBoxLayout>

#include <algorithm>
#include <functional>
#include <unordered_set>

namespace TubeCAD::AppShell {
namespace {

QVBoxLayout* createWave2CardShell(QWidget* host, int widthPx, const QString& titleText,
                                  const char* roleTag, QPointer<QFrame>& outCard,
                                  const std::function<void()>& onClose)
{
    outCard = new QFrame(host);
    // Use "SurfaceWorkflowCard" so SelectionBreadcrumbBar & CopilotCtrlKPalette auto-shift with 0 px^2 overlap!
    outCard->setObjectName(QStringLiteral("SurfaceWorkflowCard"));
    outCard->setProperty("wave2CardRole", QString::fromLatin1(roleTag));
    outCard->setAttribute(Qt::WA_StyledBackground, true);
    outCard->setFixedWidth(widthPx);
    auto* lay = new QVBoxLayout(outCard);
    lay->setContentsMargins(10, 8, 10, 10);
    lay->setSpacing(5);
    auto* hdr = new QHBoxLayout();
    auto* title = new QLabel(titleText, outCard);
    title->setObjectName(QStringLiteral("CardTitle"));
    auto* closeBtn = new QPushButton(QStringLiteral("\u00D7"), outCard);
    closeBtn->setFixedSize(22, 22);
    QObject::connect(closeBtn, &QPushButton::clicked, outCard, onClose);
    hdr->addWidget(title, 1);
    hdr->addWidget(closeBtn);
    lay->addLayout(hdr);
    return lay;
}

QDoubleSpinBox* makeSpin(QWidget* p, double minV, double maxV, double val, int dec, const QString& suf)
{
    auto* sp = new QDoubleSpinBox(p);
    sp->setButtonSymbols(QAbstractSpinBox::NoButtons);
    sp->setRange(minV, maxV);
    sp->setDecimals(dec);
    sp->setValue(val);
    sp->setSuffix(suf);
    return sp;
}

QString dimKindLabel(SubDCore::SubDDimConstraintKind k)
{
    switch (k) {
    case SubDCore::SubDDimConstraintKind::VertexDistanceMm: return QStringLiteral("Vertex Dist");
    case SubDCore::SubDDimConstraintKind::EdgeLengthMm:     return QStringLiteral("Edge Length");
    case SubDCore::SubDDimConstraintKind::PlaneOffsetMm:    return QStringLiteral("Plane Offset");
    case SubDCore::SubDDimConstraintKind::EdgeAngleDeg:     return QStringLiteral("Edge Angle");
    }
    return QStringLiteral("Constraint");
}

} // namespace

SurfaceWave2Cards::SurfaceWave2Cards(QWidget* viewportHost, QObject* parent)
    : QObject(parent), m_host(viewportHost) {}

void SurfaceWave2Cards::styleCard(QFrame* card)
{
    if (!card) return;
    if (m_darkSky) {
        card->setStyleSheet(QStringLiteral(
            "QFrame#SurfaceWorkflowCard { background: #1E242E; border: 1px solid #3B4657; border-radius: 9px; }"
            "QLabel { color: #E2E8F0; font-size: 8.1pt; background: transparent; }"
            "QLabel#CardTitle { color: #5EEAD4; font-weight: 700; font-size: 9.2pt; }"
            "QLabel#SubCaption { color: #94A3B8; font-size: 7.5pt; }"
            "QLabel#CardMetric { background: #134E4A; color: #99F6E4; border: 1px solid #14B8A6; border-radius: 5px; padding: 4px 6px; font-size: 7.8pt; font-weight: 600; }"
            "QLabel#WarnMetric { background: #450A0A; color: #FCA5A5; border: 1px solid #EF4444; border-radius: 5px; padding: 4px 6px; font-size: 7.8pt; font-weight: 700; }"
            "QDoubleSpinBox, QSpinBox, QComboBox { background: #11161D; color: #F8FAFC; border: 1px solid #475569; border-radius: 4px; padding: 2px 5px; }"
            "QComboBox::drop-down { border: none; width: 18px; background: transparent; }"
            "QComboBox::down-arrow { image: url(:/icons/fusion/chevron_down_dark.png); width: 10px; height: 10px; border: none; }"
            "QComboBox QAbstractItemView { background: #11161D; color: #F8FAFC; border: 1px solid #475569; selection-background-color: #0284C7; }"
            "QListWidget { background: #11161D; color: #E2E8F0; border: 1px solid #334155; border-radius: 4px; font-size: 7.9pt; }"
            "QListWidget::item:selected, QListWidget::item:selected:!active { background: #1D4ED8; color: #FFFFFF; }"
            "QCheckBox { color: #CBD5E1; font-size: 8pt; background: transparent; }"
            "QPushButton { background: #27303E; color: #E2E8F0; border: 1px solid #475569; border-radius: 5px; padding: 4px 8px; font-size: 8pt; font-weight: 600; }"
            "QPushButton#PrimaryBtn, QPushButton#ApplyDeformBtn, QPushButton#ApplyAlignBtn, QPushButton#SolveDimensionsBtn { background: #0D9488; color: #FFFFFF; border-color: #14B8A6; font-weight: 700; }"
            "QPushButton#DangerBtn { background: #7F1D1D; color: #FECACA; border-color: #EF4444; }"));
    } else {
        card->setStyleSheet(QStringLiteral(
            "QFrame#SurfaceWorkflowCard { background: #FFFFFF; border: 1px solid #CBD5E1; border-radius: 9px; }"
            "QLabel { color: #1E293B; font-size: 8.1pt; background: transparent; }"
            "QLabel#CardTitle { color: #0F766E; font-weight: 700; font-size: 9.2pt; }"
            "QLabel#SubCaption { color: #64748B; font-size: 7.5pt; }"
            "QLabel#CardMetric { background: #F0FDFA; color: #0F766E; border: 1px solid #5EEAD4; border-radius: 5px; padding: 4px 6px; font-size: 7.8pt; font-weight: 600; }"
            "QLabel#WarnMetric { background: #FEE2E2; color: #B91C1C; border: 1px solid #FCA5A5; border-radius: 5px; padding: 4px 6px; font-size: 7.8pt; font-weight: 700; }"
            "QDoubleSpinBox, QSpinBox, QComboBox { background: #FFFFFF; color: #0F172A; border: 1px solid #CBD5E1; border-radius: 4px; padding: 2px 5px; }"
            "QComboBox::drop-down { border: none; width: 18px; background: transparent; }"
            "QComboBox::down-arrow { image: url(:/icons/fusion/chevron_down_light.png); width: 10px; height: 10px; border: none; }"
            "QComboBox QAbstractItemView { background: #FFFFFF; color: #0F172A; border: 1px solid #CBD5E1; selection-background-color: #DBEAFE; selection-color: #0F172A; }"
            "QListWidget { background: #F8FAFC; color: #0F172A; border: 1px solid #CBD5E1; border-radius: 4px; font-size: 7.9pt; }"
            "QListWidget::item:selected, QListWidget::item:selected:!active { background: #DBEAFE; color: #0F172A; }"
            "QCheckBox { color: #334155; font-size: 8pt; background: transparent; }"
            "QPushButton { background: #F1F5F9; color: #1E293B; border: 1px solid #CBD5E1; border-radius: 5px; padding: 4px 8px; font-size: 8pt; font-weight: 600; }"
            "QPushButton#PrimaryBtn, QPushButton#ApplyDeformBtn, QPushButton#ApplyAlignBtn, QPushButton#SolveDimensionsBtn { background: #0D9488; color: #FFFFFF; border-color: #0F766E; font-weight: 700; }"
            "QPushButton#DangerBtn { background: #FEE2E2; color: #B91C1C; border-color: #FCA5A5; }"));
    }
}

void SurfaceWave2Cards::ensureDeformCard()
{
    if (m_deformCard || !m_host) return;
    auto* lay = createWave2CardShell(m_host, 282, QStringLiteral("Deformers & Quadize (SF-22)"),
                                     "deform", m_deformCard, [this]() {
                                         hideAllCards();
                                         emit deformResetRequested();
                                         emit cardClosed();
                                     });

    m_defModeCombo = new QComboBox(m_deformCard);
    m_defModeCombo->setObjectName(QStringLiteral("DeformModeCombo"));
    m_defModeCombo->addItems({
        QStringLiteral("Bend (Neutral Arc)"),
        QStringLiteral("Twist"),
        QStringLiteral("Taper"),
        QStringLiteral("Hinge (Quad Extrude)"),
        QStringLiteral("Curve Deform (Bishop RMF)"),
        QStringLiteral("Quadize (100% Quad)")
    });
    connect(m_defModeCombo, qOverload<int>(&QComboBox::currentIndexChanged), this, [this](int) {
        updateDeformRowVisibility();
        emitPreviewIfEnabled();
    });
    lay->addWidget(m_defModeCombo);

    auto* axisRow = new QHBoxLayout();
    axisRow->addWidget(new QLabel(QStringLiteral("Axis:"), m_deformCard));
    m_defAxisCombo = new QComboBox(m_deformCard);
    m_defAxisCombo->setObjectName(QStringLiteral("DeformAxisCombo"));
    m_defAxisCombo->addItems({QStringLiteral("X Axis"), QStringLiteral("Y Axis"), QStringLiteral("Z Axis")});
    connect(m_defAxisCombo, qOverload<int>(&QComboBox::currentIndexChanged), this, [this](int) { emitPreviewIfEnabled(); });
    axisRow->addWidget(m_defAxisCombo, 1);
    lay->addLayout(axisRow);

    m_defAngleRow = new QWidget(m_deformCard);
    auto* angLay = new QHBoxLayout(m_defAngleRow);
    angLay->setContentsMargins(0, 0, 0, 0);
    angLay->addWidget(new QLabel(QStringLiteral("Angle:"), m_defAngleRow));
    m_defAngleSpin = makeSpin(m_defAngleRow, -360.0, 360.0, 45.0, 1, QStringLiteral(" deg"));
    m_defAngleSpin->setObjectName(QStringLiteral("DeformAngleSpin"));
    connect(m_defAngleSpin, qOverload<double>(&QDoubleSpinBox::valueChanged), this, [this](double) { emitPreviewIfEnabled(); });
    angLay->addWidget(m_defAngleSpin, 1);
    lay->addWidget(m_defAngleRow);

    m_defScaleRow = new QWidget(m_deformCard);
    auto* scLay = new QHBoxLayout(m_defScaleRow);
    scLay->setContentsMargins(0, 0, 0, 0);
    scLay->addWidget(new QLabel(QStringLiteral("Scale:"), m_defScaleRow));
    m_defStartScaleSpin = makeSpin(m_defScaleRow, 0.01, 5.0, 1.0, 2, QString());
    m_defStartScaleSpin->setObjectName(QStringLiteral("DeformStartScaleSpin"));
    m_defEndScaleSpin = makeSpin(m_defScaleRow, 0.01, 5.0, 0.60, 2, QString());
    m_defEndScaleSpin->setObjectName(QStringLiteral("DeformEndScaleSpin"));
    connect(m_defStartScaleSpin, qOverload<double>(&QDoubleSpinBox::valueChanged), this, [this](double) { emitPreviewIfEnabled(); });
    connect(m_defEndScaleSpin, qOverload<double>(&QDoubleSpinBox::valueChanged), this, [this](double) { emitPreviewIfEnabled(); });
    scLay->addWidget(m_defStartScaleSpin, 1);
    scLay->addWidget(new QLabel(QStringLiteral("\u2192"), m_defScaleRow));
    scLay->addWidget(m_defEndScaleSpin, 1);
    lay->addWidget(m_defScaleRow);

    m_defHingeRow = new QWidget(m_deformCard);
    auto* hgLay = new QHBoxLayout(m_defHingeRow);
    hgLay->setContentsMargins(0, 0, 0, 0);
    hgLay->addWidget(new QLabel(QStringLiteral("Steps:"), m_defHingeRow));
    m_defStepsSpin = new QSpinBox(m_defHingeRow);
    m_defStepsSpin->setObjectName(QStringLiteral("DeformStepsSpin"));
    m_defStepsSpin->setRange(1, 16);
    m_defStepsSpin->setValue(3);
    m_defRotateOnlyChk = new QCheckBox(QStringLiteral("Rotate Only"), m_defHingeRow);
    connect(m_defStepsSpin, qOverload<int>(&QSpinBox::valueChanged), this, [this](int) { emitPreviewIfEnabled(); });
    connect(m_defRotateOnlyChk, &QCheckBox::toggled, this, [this](bool) { emitPreviewIfEnabled(); });
    hgLay->addWidget(m_defStepsSpin);
    hgLay->addWidget(m_defRotateOnlyChk, 1);
    lay->addWidget(m_defHingeRow);

    m_defCurveRow = new QWidget(m_deformCard);
    auto* cvLay = new QHBoxLayout(m_defCurveRow);
    cvLay->setContentsMargins(0, 0, 0, 0);
    cvLay->addWidget(new QLabel(QStringLiteral("Curve Amp:"), m_defCurveRow));
    m_defCurveAmpSpin = makeSpin(m_defCurveRow, -200.0, 200.0, 25.0, 1, QStringLiteral(" mm"));
    m_defCurveAmpSpin->setObjectName(QStringLiteral("DeformCurveAmpSpin"));
    connect(m_defCurveAmpSpin, qOverload<double>(&QDoubleSpinBox::valueChanged), this, [this](double) { emitPreviewIfEnabled(); });
    cvLay->addWidget(m_defCurveAmpSpin, 1);
    lay->addWidget(m_defCurveRow);

    m_defPinChk = new QCheckBox(QStringLiteral("Respect Pinned Vertices"), m_deformCard);
    m_defPinChk->setChecked(true);
    m_defLivePrevChk = new QCheckBox(QStringLiteral("Live Preview (non-destructive)"), m_deformCard);
    m_defLivePrevChk->setObjectName(QStringLiteral("DeformLivePreviewChk"));
    m_defLivePrevChk->setChecked(true);
    connect(m_defPinChk, &QCheckBox::toggled, this, [this](bool) { emitPreviewIfEnabled(); });
    connect(m_defLivePrevChk, &QCheckBox::toggled, this, [this](bool on) {
        if (on) emit deformPreviewRequested(currentDeformParams());
        else emit deformResetRequested();
    });
    lay->addWidget(m_defPinChk);
    lay->addWidget(m_defLivePrevChk);

    m_defStatusLbl = new QLabel(QStringLiteral("100% quad manifold · Bishop RMF"), m_deformCard);
    m_defStatusLbl->setObjectName(QStringLiteral("CardMetric"));
    m_defStatusLbl->setWordWrap(true);
    lay->addWidget(m_defStatusLbl);

    auto* btnRow = new QHBoxLayout();
    auto* applyBtn = new QPushButton(QStringLiteral("Apply Deform"), m_deformCard);
    applyBtn->setObjectName(QStringLiteral("ApplyDeformBtn"));
    auto* resetBtn = new QPushButton(QStringLiteral("Reset"), m_deformCard);
    resetBtn->setObjectName(QStringLiteral("ResetDeformBtn"));
    connect(applyBtn, &QPushButton::clicked, this, [this]() { emit deformApplyRequested(currentDeformParams()); });
    connect(resetBtn, &QPushButton::clicked, this, &SurfaceWave2Cards::deformResetRequested);
    btnRow->addWidget(applyBtn, 1);
    btnRow->addWidget(resetBtn);
    lay->addLayout(btnRow);

    updateDeformRowVisibility();
    styleCard(m_deformCard);
    m_deformCard->hide();
}

void SurfaceWave2Cards::ensureAlignCard()
{
    if (m_alignCard || !m_host) return;
    auto* lay = createWave2CardShell(m_host, 276, QStringLiteral("Align Geom (SF-10)"),
                                     "align_geom", m_alignCard, [this]() {
                                         hideAllCards();
                                         emit cardClosed();
                                     });

    m_alignModeCombo = new QComboBox(m_alignCard);
    m_alignModeCombo->setObjectName(QStringLiteral("AlignModeCombo"));
    m_alignModeCombo->addItems({
        QStringLiteral("Align Collinear (<= 1e-6 mm)"),
        QStringLiteral("Align Parallel (<= 0.01 deg)"),
        QStringLiteral("Align Perpendicular (90 +/- 0.01)"),
        QStringLiteral("Equal Length (<= 0.01 mm)")
    });
    connect(m_alignModeCombo, qOverload<int>(&QComboBox::currentIndexChanged), this, [this](int) { updateAlignRowVisibility(); });
    lay->addWidget(m_alignModeCombo);

    m_alignEndpointsChk = new QCheckBox(QStringLiteral("Endpoints Line (else PCA Fit)"), m_alignCard);
    m_alignEndpointsChk->setObjectName(QStringLiteral("AlignEndpointsChk"));
    m_alignUniformChk = new QCheckBox(QStringLiteral("Uniform Spacing Along Axis"), m_alignCard);
    m_alignUniformChk->setObjectName(QStringLiteral("AlignUniformChk"));
    lay->addWidget(m_alignEndpointsChk);
    lay->addWidget(m_alignUniformChk);

    m_alignEqRow = new QWidget(m_alignCard);
    auto* eqLay = new QVBoxLayout(m_alignEqRow);
    eqLay->setContentsMargins(0, 0, 0, 0);
    eqLay->setSpacing(4);
    m_alignEqModeCombo = new QComboBox(m_alignEqRow);
    m_alignEqModeCombo->setObjectName(QStringLiteral("AlignEqualModeCombo"));
    m_alignEqModeCombo->addItems({QStringLiteral("Target: Mean Length"), QStringLiteral("Target: Reference First"), QStringLiteral("Target: Explicit mm")});
    auto* lenRow = new QHBoxLayout();
    lenRow->addWidget(new QLabel(QStringLiteral("Target mm:"), m_alignEqRow));
    m_alignTargetLenSpin = makeSpin(m_alignEqRow, 0.1, 2000.0, 20.0, 2, QStringLiteral(" mm"));
    m_alignTargetLenSpin->setObjectName(QStringLiteral("AlignTargetLenSpin"));
    lenRow->addWidget(m_alignTargetLenSpin, 1);
    eqLay->addWidget(m_alignEqModeCombo);
    eqLay->addLayout(lenRow);
    lay->addWidget(m_alignEqRow);

    m_alignPinChk = new QCheckBox(QStringLiteral("Respect Pin && Live Symmetry"), m_alignCard);
    m_alignPinChk->setObjectName(QStringLiteral("AlignRespectPinChk"));
    m_alignPinChk->setChecked(true);
    lay->addWidget(m_alignPinChk);

    m_alignStatusLbl = new QLabel(QStringLiteral("Sparse LSQ · Pin vertices locked (0 mm)"), m_alignCard);
    m_alignStatusLbl->setObjectName(QStringLiteral("CardMetric"));
    m_alignStatusLbl->setWordWrap(true);
    lay->addWidget(m_alignStatusLbl);

    auto* applyBtn = new QPushButton(QStringLiteral("Apply Alignment"), m_alignCard);
    applyBtn->setObjectName(QStringLiteral("ApplyAlignBtn"));
    connect(applyBtn, &QPushButton::clicked, this, [this]() {
        emit alignGeomApplyRequested(
            m_alignModeCombo->currentIndex(),
            m_alignEndpointsChk->isChecked(),
            m_alignUniformChk->isChecked(),
            m_alignEqModeCombo->currentIndex(),
            m_alignTargetLenSpin->value(),
            m_alignPinChk->isChecked());
    });
    lay->addWidget(applyBtn);

    updateAlignRowVisibility();
    styleCard(m_alignCard);
    m_alignCard->hide();
}

void SurfaceWave2Cards::ensureDimensionCard()
{
    if (m_dimCard || !m_host) return;
    auto* lay = createWave2CardShell(m_host, 286, QStringLiteral("Sub-D Dimensions (SF-31)"),
                                     "dimension", m_dimCard, [this]() {
                                         hideAllCards();
                                         emit cardClosed();
                                     });

    m_dimList = new QListWidget(m_dimCard);
    m_dimList->setObjectName(QStringLiteral("DimConstraintList"));
    m_dimList->setMaximumHeight(88);
    lay->addWidget(m_dimList);

    auto* addRow = new QHBoxLayout();
    m_dimKindCombo = new QComboBox(m_dimCard);
    m_dimKindCombo->setObjectName(QStringLiteral("DimKindCombo"));
    m_dimKindCombo->addItems({
        QStringLiteral("Vertex Dist"),
        QStringLiteral("Edge Length"),
        QStringLiteral("Plane Offset"),
        QStringLiteral("Edge Angle")
    });
    m_dimKindCombo->setCurrentIndex(1);
    m_dimTargetSpin = makeSpin(m_dimCard, 0.1, 5000.0, 30.0, 2, QStringLiteral(" mm"));
    m_dimTargetSpin->setObjectName(QStringLiteral("DimTargetSpin"));
    connect(m_dimKindCombo, qOverload<int>(&QComboBox::currentIndexChanged), this, [this](int idx) {
        if (!m_dimTargetSpin) return;
        const bool isAng = (idx == 3);
        m_dimTargetSpin->setRange(isAng ? 1.0 : 0.1, isAng ? 179.0 : 5000.0);
        m_dimTargetSpin->setSuffix(isAng ? QStringLiteral(" deg") : QStringLiteral(" mm"));
        if (isAng && m_dimTargetSpin->value() > 179.0) m_dimTargetSpin->setValue(90.0);
    });
    addRow->addWidget(m_dimKindCombo, 1);
    addRow->addWidget(m_dimTargetSpin, 1);
    lay->addLayout(addRow);

    auto* editRow = new QHBoxLayout();
    auto* addBtn = new QPushButton(QStringLiteral("+ Add"), m_dimCard);
    addBtn->setObjectName(QStringLiteral("AddDimConstraintBtn"));
    auto* remBtn = new QPushButton(QStringLiteral("Remove"), m_dimCard);
    remBtn->setObjectName(QStringLiteral("RemoveDimConstraintBtn"));
    connect(addBtn, &QPushButton::clicked, this, [this]() {
        emit dimensionAddRequested(m_dimKindCombo->currentIndex(), m_dimTargetSpin->value());
    });
    connect(remBtn, &QPushButton::clicked, this, [this]() {
        if (auto* it = m_dimList->currentItem()) emit dimensionRemoveRequested(it->data(Qt::UserRole).toInt());
    });
    editRow->addWidget(addBtn, 1);
    editRow->addWidget(remBtn);
    lay->addLayout(editRow);

    m_dimStatusLbl = new QLabel(QStringLiteral("Target: <= 0.01 mm / 0.05 deg (Laplacian smooth)"), m_dimCard);
    m_dimStatusLbl->setObjectName(QStringLiteral("CardMetric"));
    m_dimStatusLbl->setWordWrap(true);
    lay->addWidget(m_dimStatusLbl);

    auto* actRow = new QHBoxLayout();
    auto* solveBtn = new QPushButton(QStringLiteral("Solve Dimensions"), m_dimCard);
    solveBtn->setObjectName(QStringLiteral("SolveDimensionsBtn"));
    auto* clrBtn = new QPushButton(QStringLiteral("Clear All"), m_dimCard);
    clrBtn->setObjectName(QStringLiteral("ClearDimensionsBtn"));
    connect(solveBtn, &QPushButton::clicked, this, &SurfaceWave2Cards::dimensionSolveRequested);
    connect(clrBtn, &QPushButton::clicked, this, &SurfaceWave2Cards::dimensionClearRequested);
    actRow->addWidget(solveBtn, 1);
    actRow->addWidget(clrBtn);
    lay->addLayout(actRow);

    styleCard(m_dimCard);
    m_dimCard->hide();
}

void SurfaceWave2Cards::updateDeformRowVisibility()
{
    if (!m_defModeCombo) return;
    const int m = m_defModeCombo->currentIndex();
    if (m_defAngleRow) m_defAngleRow->setVisible(m == 0 || m == 1 || m == 3);
    if (m_defScaleRow) m_defScaleRow->setVisible(m == 2);
    if (m_defHingeRow) m_defHingeRow->setVisible(m == 3);
    if (m_defCurveRow) m_defCurveRow->setVisible(m == 4);
    repositionInHost();
}

void SurfaceWave2Cards::updateAlignRowVisibility()
{
    if (!m_alignModeCombo) return;
    const int m = m_alignModeCombo->currentIndex();
    if (m_alignEndpointsChk) m_alignEndpointsChk->setVisible(m == 0);
    if (m_alignUniformChk) m_alignUniformChk->setVisible(m == 0);
    if (m_alignEqRow) m_alignEqRow->setVisible(m == 3);
    repositionInHost();
}

void SurfaceWave2Cards::emitPreviewIfEnabled()
{
    if (m_deformCard && m_deformCard->isVisible() && m_defLivePrevChk && m_defLivePrevChk->isChecked()) {
        emit deformPreviewRequested(currentDeformParams());
    }
}

SurfaceDeformCardParams SurfaceWave2Cards::currentDeformParams() const
{
    SurfaceDeformCardParams p;
    if (m_defModeCombo) p.modeIdx = m_defModeCombo->currentIndex();
    if (m_defAxisCombo) p.axisIdx = m_defAxisCombo->currentIndex();
    if (m_defAngleSpin) p.angleDeg = m_defAngleSpin->value();
    if (m_defStartScaleSpin) p.startScale = m_defStartScaleSpin->value();
    if (m_defEndScaleSpin) p.endScale = m_defEndScaleSpin->value();
    if (m_defStepsSpin) p.hingeSteps = m_defStepsSpin->value();
    if (m_defRotateOnlyChk) p.rotateOnly = m_defRotateOnlyChk->isChecked();
    if (m_defCurveAmpSpin) p.curveAmplitudeMm = m_defCurveAmpSpin->value();
    if (m_defPinChk) p.respectPinned = m_defPinChk->isChecked();
    if (m_defLivePrevChk) p.livePreview = m_defLivePrevChk->isChecked();
    return p;
}

void SurfaceWave2Cards::showDeformCard(int initialModeIdx)
{
    hideAllCards();
    ensureDeformCard();
    if (!m_deformCard) return;
    {
        const QSignalBlocker blk(m_defModeCombo);
        m_defModeCombo->setCurrentIndex(std::clamp(initialModeIdx, 0, 5));
    }
    updateDeformRowVisibility();
    repositionInHost();
    m_deformCard->show();
    m_deformCard->raise();
    emitPreviewIfEnabled();
}

void SurfaceWave2Cards::showAlignGeomCard(int initialModeIdx)
{
    hideAllCards();
    ensureAlignCard();
    if (!m_alignCard) return;
    {
        const QSignalBlocker blk(m_alignModeCombo);
        m_alignModeCombo->setCurrentIndex(std::clamp(initialModeIdx, 0, 3));
    }
    updateAlignRowVisibility();
    repositionInHost();
    m_alignCard->show();
    m_alignCard->raise();
}

void SurfaceWave2Cards::showDimensionCard(const std::vector<SubDCore::SubDDimensionConstraint>& constraints,
                                          const std::vector<int>& conflictingIds)
{
    hideAllCards();
    ensureDimensionCard();
    if (!m_dimCard) return;
    setDimensionRows(constraints, conflictingIds);
    repositionInHost();
    m_dimCard->show();
    m_dimCard->raise();
}

void SurfaceWave2Cards::setDeformStatus(const QString& text, bool isWarning)
{
    if (!m_defStatusLbl || !m_deformCard) return;
    m_defStatusLbl->setText(text);
    m_defStatusLbl->setObjectName(isWarning ? QStringLiteral("WarnMetric") : QStringLiteral("CardMetric"));
    styleCard(m_deformCard);
    repositionInHost();
}

void SurfaceWave2Cards::setAlignStatus(const QString& text, bool isWarning)
{
    if (!m_alignStatusLbl || !m_alignCard) return;
    m_alignStatusLbl->setText(text);
    m_alignStatusLbl->setObjectName(isWarning ? QStringLiteral("WarnMetric") : QStringLiteral("CardMetric"));
    styleCard(m_alignCard);
    repositionInHost();
}

void SurfaceWave2Cards::setDimensionRows(const std::vector<SubDCore::SubDDimensionConstraint>& constraints,
                                         const std::vector<int>& conflictingIds)
{
    if (!m_dimList) return;
    m_dimList->clear();
    const std::unordered_set<int> bad(conflictingIds.begin(), conflictingIds.end());
    for (const auto& c : constraints) {
        const QString unit = (c.kind == SubDCore::SubDDimConstraintKind::EdgeAngleDeg)
            ? QStringLiteral("deg") : QStringLiteral("mm");
        const QString tag = bad.count(c.id) ? QStringLiteral(" [CONFLICT]") : QString();
        auto* item = new QListWidgetItem(
            QStringLiteral("#%1 %2 = %3 %4%5").arg(c.id).arg(dimKindLabel(c.kind)).arg(c.targetValue, 0, 'f', 2).arg(unit, tag));
        item->setData(Qt::UserRole, c.id);
        m_dimList->addItem(item);
    }
}

void SurfaceWave2Cards::setDimensionStatus(const QString& text, bool isWarning)
{
    if (!m_dimStatusLbl || !m_dimCard) return;
    m_dimStatusLbl->setText(text);
    m_dimStatusLbl->setObjectName(isWarning ? QStringLiteral("WarnMetric") : QStringLiteral("CardMetric"));
    styleCard(m_dimCard);
    repositionInHost();
}

void SurfaceWave2Cards::hideAllCards()
{
    for (QFrame* c : {m_deformCard.data(), m_alignCard.data(), m_dimCard.data()}) {
        if (c) c->hide();
    }
}

bool SurfaceWave2Cards::hasVisibleCard() const noexcept
{
    return (m_deformCard && m_deformCard->isVisible()) ||
           (m_alignCard && m_alignCard->isVisible()) ||
           (m_dimCard && m_dimCard->isVisible());
}

void SurfaceWave2Cards::repositionInHost()
{
    if (!m_host) return;
    const int maxH = std::max(220, m_host->height() - 156);
    const QPoint topLeft(12, 52);
    for (QFrame* c : {m_deformCard.data(), m_alignCard.data(), m_dimCard.data()}) {
        if (!c) continue;
        c->setMaximumHeight(maxH);
        c->adjustSize();
        c->move(topLeft);
    }
}

void SurfaceWave2Cards::applyTheme(bool darkSky)
{
    m_darkSky = darkSky;
    for (QFrame* c : {m_deformCard.data(), m_alignCard.data(), m_dimCard.data()}) {
        styleCard(c);
    }
}

} // namespace TubeCAD::AppShell
