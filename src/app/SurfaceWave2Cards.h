// src/app/SurfaceWave2Cards.h
// Dedicated compact floating cards for Surface / Sub-D Wave 2 (0 lines into FloatingCommandCard.cpp == 543):
//  - SurfaceDeformCard    (SF-22: Bend / Twist / Taper / Hinge / Curve Deform RMF / Quadize + Live Preview)
//  - SurfaceAlignGeomCard (SF-10: Collinear / Parallel / Perpendicular / Equal Length + Target mm)
//  - SurfaceDimensionCard (SF-31: Dimension-Driven Sub-D list, Add/Remove, <= 0.01 mm / Conflict badge)
#pragma once

#include <TubeCAD/SubDCore/SubDDimensionSolver.h>

#include <QFrame>
#include <QObject>
#include <QPointer>
#include <QString>

#include <vector>

class QCheckBox;
class QComboBox;
class QDoubleSpinBox;
class QLabel;
class QListWidget;
class QPushButton;
class QSpinBox;
class QWidget;

namespace TubeCAD::AppShell {

struct SurfaceDeformCardParams {
    int modeIdx = 0; // 0=Bend, 1=Twist, 2=Taper, 3=Hinge, 4=CurveDeform, 5=Quadize
    int axisIdx = 0; // 0=X, 1=Y, 2=Z
    double angleDeg = 45.0;
    double startScale = 1.0;
    double endScale = 0.6;
    int hingeSteps = 3;
    bool rotateOnly = false;
    double curveAmplitudeMm = 25.0;
    bool respectPinned = true;
    bool livePreview = true;
};

class SurfaceWave2Cards final : public QObject {
    Q_OBJECT

public:
    explicit SurfaceWave2Cards(QWidget* viewportHost, QObject* parent = nullptr);
    ~SurfaceWave2Cards() override = default;

    void showDeformCard(int initialModeIdx = 0);
    void showAlignGeomCard(int initialModeIdx = 0);
    void showDimensionCard(const std::vector<SubDCore::SubDDimensionConstraint>& constraints,
                           const std::vector<int>& conflictingIds = {});

    void setDeformStatus(const QString& text, bool isWarning = false);
    void setAlignStatus(const QString& text, bool isWarning = false);
    void setDimensionRows(const std::vector<SubDCore::SubDDimensionConstraint>& constraints,
                          const std::vector<int>& conflictingIds = {});
    void setDimensionStatus(const QString& text, bool isWarning = false);

    SurfaceDeformCardParams currentDeformParams() const;

    void hideAllCards();
    bool hasVisibleCard() const noexcept;
    void repositionInHost();
    void applyTheme(bool darkSky);

    QFrame* deformCard() const noexcept { return m_deformCard; }
    QFrame* alignGeomCard() const noexcept { return m_alignCard; }
    QFrame* dimensionCard() const noexcept { return m_dimCard; }

signals:
    void deformPreviewRequested(const TubeCAD::AppShell::SurfaceDeformCardParams& params);
    void deformApplyRequested(const TubeCAD::AppShell::SurfaceDeformCardParams& params);
    void deformResetRequested();

    void alignGeomApplyRequested(int modeIdx, bool useEndpointsLine, bool uniformSpacing,
                                 int equalModeIdx, double targetLengthMm, bool respectPinned);

    void dimensionAddRequested(int kindIdx, double targetValue);
    void dimensionRemoveRequested(int constraintId);
    void dimensionSolveRequested();
    void dimensionClearRequested();
    void cardClosed();

private:
    void ensureDeformCard();
    void ensureAlignCard();
    void ensureDimensionCard();
    void updateDeformRowVisibility();
    void updateAlignRowVisibility();
    void styleCard(QFrame* card);
    void emitPreviewIfEnabled();

    QPointer<QWidget> m_host;
    bool m_darkSky = false;

    // 1. SurfaceDeformCard
    QPointer<QFrame> m_deformCard;
    QPointer<QComboBox> m_defModeCombo;
    QPointer<QComboBox> m_defAxisCombo;
    QPointer<QWidget> m_defAngleRow;
    QPointer<QDoubleSpinBox> m_defAngleSpin;
    QPointer<QWidget> m_defScaleRow;
    QPointer<QDoubleSpinBox> m_defStartScaleSpin;
    QPointer<QDoubleSpinBox> m_defEndScaleSpin;
    QPointer<QWidget> m_defHingeRow;
    QPointer<QSpinBox> m_defStepsSpin;
    QPointer<QCheckBox> m_defRotateOnlyChk;
    QPointer<QWidget> m_defCurveRow;
    QPointer<QDoubleSpinBox> m_defCurveAmpSpin;
    QPointer<QCheckBox> m_defPinChk;
    QPointer<QCheckBox> m_defLivePrevChk;
    QPointer<QLabel> m_defStatusLbl;

    // 2. SurfaceAlignGeomCard
    QPointer<QFrame> m_alignCard;
    QPointer<QComboBox> m_alignModeCombo;
    QPointer<QCheckBox> m_alignEndpointsChk;
    QPointer<QCheckBox> m_alignUniformChk;
    QPointer<QWidget> m_alignEqRow;
    QPointer<QComboBox> m_alignEqModeCombo;
    QPointer<QDoubleSpinBox> m_alignTargetLenSpin;
    QPointer<QCheckBox> m_alignPinChk;
    QPointer<QLabel> m_alignStatusLbl;

    // 3. SurfaceDimensionCard
    QPointer<QFrame> m_dimCard;
    QPointer<QListWidget> m_dimList;
    QPointer<QComboBox> m_dimKindCombo;
    QPointer<QDoubleSpinBox> m_dimTargetSpin;
    QPointer<QLabel> m_dimStatusLbl;
};

} // namespace TubeCAD::AppShell
