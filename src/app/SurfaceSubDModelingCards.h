// src/app/SurfaceSubDModelingCards.h
// Dedicated compact modeling cards for INS-SF-01/F05 (Smart Scan ROI 4-mode),
// INS-SF-02/F08 (3-Tab Flatten / Pin / CAD Match) & Sub-D RMB context menu (0 lines into FloatingCommandCard.cpp).
#pragma once

#include <QFrame>
#include <QPoint>
#include <QPointer>
#include <QString>

class QCheckBox;
class QComboBox;
class QDoubleSpinBox;
class QLabel;
class QPushButton;
class QTabWidget;
class QWidget;

namespace TubeCAD::AppShell {

class SurfaceSubDModelingCards : public QObject {
    Q_OBJECT
public:
    explicit SurfaceSubDModelingCards(QWidget* viewportHost, QObject* parent = nullptr);
    ~SurfaceSubDModelingCards() override = default;

    void showSmartRoiCard(int scanTriangleCount = 0);
    void showFlattenPinMatchCard(int pinCount = 0, int freePullCount = 0, double lastFlatnessMm = 0.0);
    void showCadMatchTab(bool selectG2 = true, int pinCount = 0, int freePullCount = 0);
    void setCadMatchStatus(const QString& text, bool isWarning = false);
    bool isCadG2Checked() const noexcept;
    void showSubDContextMenu(const QPoint& globalPos, bool hasSelection, bool hasSymmetry);
    void hideAllCards();
    bool hasVisibleCard() const noexcept;
    void repositionInHost();
    void applyTheme(bool darkSky);

    QFrame* smartRoiCard() const noexcept { return m_roiCard; }
    QFrame* flattenPinCard() const noexcept { return m_flatPinCard; }
    QTabWidget* flattenPinTabs() const noexcept;

signals:
    void smartRoiApplyRequested(int modeIdx, double dihedralDeg, bool antiBleed, bool fillPinholes, bool keepHoles, bool chainAutoQuad);
    void flattenApplyRequested(int planeModeIdx, bool tagFlatPad);
    void zoneBrushModeRequested(int zoneMode); // 0=Pin, 1=FreePull, 2=Clear
    void cadMatchApplyRequested(bool g1Continuous, bool deleteAndKnit);
    void cadMatchG2ApplyRequested(bool deleteAndKnit);
    void wave2ToolRequested(const QString& cmdId);
    void rmbActionTriggered(const QString& actionKey);
    void cardClosed();

private:
    void ensureSmartRoiCard();
    void ensureFlattenPinCard();
    void styleCard(QFrame* card);

    QPointer<QWidget> m_host;
    bool m_darkSky = false;

    QPointer<QFrame> m_roiCard;
    QPointer<QComboBox> m_roiModeCombo;
    QPointer<QDoubleSpinBox> m_roiDihedralSpin;
    QPointer<QCheckBox> m_roiAntiBleedChk;
    QPointer<QCheckBox> m_roiFillPinholesChk;
    QPointer<QCheckBox> m_roiKeepHolesChk;
    QPointer<QLabel> m_roiSummaryLabel;

    QPointer<QFrame> m_flatPinCard;
    QPointer<QTabWidget> m_flatPinTabs;
    QPointer<QComboBox> m_flatPlaneCombo;
    QPointer<QCheckBox> m_flatTagChk;
    QPointer<QLabel> m_flatStatusLabel;
    QPointer<QLabel> m_pinSummaryLabel;
    QPointer<QCheckBox> m_cadG1Chk;
    QPointer<QCheckBox> m_cadG2Chk;
    QPointer<QCheckBox> m_cadKnitChk;
    QPointer<QLabel> m_cadStatusLabel;
};

} // namespace TubeCAD::AppShell
