// src/app/SurfaceWorkflowCards.h
// Dedicated compact floating cards for INS-SF-03 & INS-SF-04 (0 lines into FloatingCommandCard.cpp == 543):
//  - Keep-Out & 4 Wheel Arch Envelopes (Q4) + Auto Push-Out card
//  - Shrink Wrap (L0/L1, Smooth<->Fit, Pin/Free-Pull, Clear to L0) card
//  - Overbuild & Trim card (analytic 2.1x + L4 Worker progress/Cancel)
//  - Hero #17 Up-to-Fairing Boss card (t_local, embed +0.4 mm, ✓ OuterSkin Safe / ERR_BOSS_BREACHED_OUTER_SKIN)
#pragma once

#include <TubeCAD/SubDCore/WheelArchEnvelopeBuilder.h>

#include <QFrame>
#include <QObject>
#include <QPointer>
#include <QString>
#include <QStringList>

class QCheckBox;
class QComboBox;
class QDoubleSpinBox;
class QLabel;
class QProgressBar;
class QPushButton;
class QSlider;
class QWidget;

namespace TubeCAD::AppShell {

class SurfaceWorkflowCards final : public QObject {
    Q_OBJECT

public:
    explicit SurfaceWorkflowCards(QWidget* viewportHost, QObject* parent = nullptr);
    ~SurfaceWorkflowCards() override = default;

    void showKeepOutCard(const QStringList& activeKeepOutIds, double minClearanceMm,
                         int violatingVerts, double actualMinClrMm, bool glowActive,
                         const SubDCore::WheelArchParams& wheelParams, bool wheelArchOn);
    void showShrinkWrapCard(bool isL1, double smoothFitRatio, double rmsMm, double p95Mm,
                            double maxMm, bool hasPreL0);
    void showOverbuildTrimCard(int targetFaceCount, bool isSolid);
    void showFairingBossCard(double tLocalMm, double embedMm, double draftDeg,
                             bool outerSafe, const QString& diagnosticMsg = QString());

    void setTrimWorkerProgress(bool active, const QString& text = QString(), int pct = 0);
    void updateKeepOutStatus(const QStringList& activeKeepOutIds, double actualMinClrMm,
                             int violatingVerts, const QString& warningMsg = QString());
    void setKeepOutGlowChecked(bool enabled);
    void updateShrinkWrapMetrics(double rmsMm, double p95Mm, double maxMm, const QString& summary);
    void setShrinkWrapClearEnabled(bool enabled);
    void setShrinkWrapLevel(int level); // 0=L0, 1=L1, 2=L2 Local-Frame LOD
    int shrinkWrapLevel() const noexcept { return m_swLevel; }
    void updateFairingBossStatus(bool outerSafe, const QString& msg);

    void hideAllCards();
    bool hasVisibleCard() const noexcept;
    void repositionInHost();
    void applyTheme(bool darkSky);

    QFrame* keepOutCard() const noexcept { return m_keepOutCard; }
    QFrame* shrinkWrapCard() const noexcept { return m_shrinkWrapCard; }
    QFrame* overbuildTrimCard() const noexcept { return m_trimCard; }
    QFrame* fairingBossCard() const noexcept { return m_bossCard; }

signals:
    void keepOutGenerateWheelArchesRequested(const TubeCAD::SubDCore::WheelArchParams& params, double minClrMm, bool includeThick);
    void keepOutAutoPushOutRequested(double minClrMm, bool includeThick);
    void keepOutGlowToggled(bool enabled);

    void shrinkWrapRunRequested(bool isL1, double smoothFitRatio, double maxSearchMm,
                                bool respectPinFreePull, bool excludeHoles, bool respectSymmetry);
    void shrinkWrapL2LodRequested(double smoothFitRatio, double maxSearchMm,
                                  bool respectPinFreePull, bool respectSymmetry);
    void shrinkWrapClearToL0Requested();

    void overbuildTrimApplyRequested(int projModeIdx, int trimActionIdx);
    void overbuildTrimCancelWorkerRequested();

    void fairingBossApplyRequested(double embedMm, double draftDeg);
    void cardClosed();

private:
    void ensureKeepOutCard();
    void ensureShrinkWrapCard();
    void ensureTrimCard();
    void ensureBossCard();
    void styleCard(QFrame* card);
    void styleBossBadge(bool safe);
    SubDCore::WheelArchParams readWheelParamsFromUi() const;

    QPointer<QWidget> m_host;
    bool m_darkSky = false;

    // Keep-Out & 4 Wheel Arch card
    QPointer<QFrame> m_keepOutCard;
    QPointer<QLabel> m_koChipsLabel;
    QPointer<QDoubleSpinBox> m_koMinClrSpin;
    QPointer<QCheckBox> m_koThickChk;
    QPointer<QCheckBox> m_koGlowChk;
    QPointer<QDoubleSpinBox> m_waOdSpin;
    QPointer<QDoubleSpinBox> m_waWidthSpin;
    QPointer<QDoubleSpinBox> m_waBumpSpin;
    QPointer<QDoubleSpinBox> m_waReboundSpin;
    QPointer<QDoubleSpinBox> m_waFrontSteerSpin;
    QPointer<QDoubleSpinBox> m_waRearSteerSpin;
    QPointer<QLabel> m_koStatusLabel;

    // Shrink Wrap card
    QPointer<QFrame> m_shrinkWrapCard;
    QPointer<QPushButton> m_swL0Btn;
    QPointer<QPushButton> m_swL1Btn;
    QPointer<QPushButton> m_swL2Btn;
    QPointer<QSlider> m_swSmoothSlider;
    QPointer<QLabel> m_swSmoothValueLbl;
    QPointer<QDoubleSpinBox> m_swSearchDistSpin;
    QPointer<QCheckBox> m_swPinChk;
    QPointer<QCheckBox> m_swHolesChk;
    QPointer<QCheckBox> m_swSymChk;
    QPointer<QLabel> m_swMetricLbl;
    QPointer<QPushButton> m_swClearBtn;
    int m_swLevel = 0;

    // Overbuild & Trim card
    QPointer<QFrame> m_trimCard;
    QPointer<QComboBox> m_trimProjCombo;
    QPointer<QComboBox> m_trimActionCombo;
    QPointer<QLabel> m_trimInfoLbl;
    QPointer<QProgressBar> m_trimProgressBar;
    QPointer<QPushButton> m_trimCancelBtn;

    // Fairing Boss (Hero #17) card
    QPointer<QFrame> m_bossCard;
    QPointer<QLabel> m_bossThicknessLbl;
    QPointer<QDoubleSpinBox> m_bossEmbedSpin;
    QPointer<QDoubleSpinBox> m_bossDraftSpin;
    QPointer<QLabel> m_bossSafeBadge;
    double m_bossTLocalMm = 2.50;
};

} // namespace TubeCAD::AppShell
