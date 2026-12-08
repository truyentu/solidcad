// libs/TubeCAD.UI/include/TubeCAD/UI/Widgets/SurfacePanelSplitCard.h
// Layer 4 INS-SF-04/F04 & INS-SF-04/F01 dedicated cards (separated from FloatingCommandCard.cpp == 543):
//  1) SurfacePanelSplitCard: Dynamic panelUid table read from SplitPanelsResult::panels (2, 3, 4+ panels,
//     Vietnamese IME inline rename, distinct panel color swatch, 3D selection sync, Tier-4 Worker progress & Cancel).
//  2) SurfaceDiagnosticThickenCard: Wall thickness, Soft Bevel (2.5 default) / Rounded / Flat rim profile,
//     Mold Clearance Offset, clampedVertexIndices red list & [Locate Worst] zoom-to trigger.
#pragma once

#include <QColor>
#include <QFrame>
#include <QRect>
#include <QString>

#include <cstdint>
#include <vector>

class QCheckBox;
class QComboBox;
class QDoubleSpinBox;
class QLabel;
class QListWidget;
class QProgressBar;
class QPushButton;
class QScrollArea;
class QTableWidget;
class QTableWidgetItem;

namespace TubeCAD::UI {

struct SurfacePanelRowInfo {
    uint64_t panelUid = 0;
    QString name;
    int faceCount = 0;
    double surfaceAreaMm2 = 0.0;
    double measuredGapMm = 4.0;
};

class SurfacePanelSplitCard final : public QFrame {
    Q_OBJECT

public:
    explicit SurfacePanelSplitCard(QWidget* parent = nullptr);

    void setPanels(const std::vector<SurfacePanelRowInfo>& panels,
                   double measuredGapMinMm = 4.0,
                   double measuredGapMaxMm = 4.0);
    int panelRowCount() const;
    QTableWidget* panelTable() const noexcept { return m_table; }

    void setGapMm(double gapMm);
    double gapMm() const;
    int cornerJoinStyleIndex() const;

    void setWorkerProgress(bool active, const QString& stageText = QString(), int pct = 0);
    void setDiagnosticError(const QString& errorCode, const QString& message);
    void clearDiagnosticError();

    void setDarkTheme(bool dark);
    void repositionInParent(const QRect& parentRect);

    static QColor colorForPanelIndex(int index);

signals:
    void applySplitRequested(double gapMm, int cornerJoinStyleIdx);
    void panelSelected(uint64_t panelUid);
    void panelRenamed(uint64_t panelUid, const QString& newName);
    void cancelWorkerRequested();
    void exportPanelsStepRequested();
    void closeRequested();

private:
    void applyThemeStyle();
    void onTableItemChanged(QTableWidgetItem* item);

    QDoubleSpinBox* m_gapSpin = nullptr;
    QComboBox* m_joinCombo = nullptr;
    QLabel* m_countBadge = nullptr;
    QTableWidget* m_table = nullptr;
    QLabel* m_statusBanner = nullptr;
    QFrame* m_workerRow = nullptr;
    QProgressBar* m_workerBar = nullptr;
    QLabel* m_workerLabel = nullptr;
    QPushButton* m_cancelWorkerBtn = nullptr;
    QPushButton* m_applyBtn = nullptr;
    QPushButton* m_exportBtn = nullptr;

    bool m_darkTheme = false;
    bool m_populating = false;
    bool m_hasError = false;
};

struct SurfaceThickenDiagView {
    double thicknessMm = 2.50;
    double minThicknessMm = 2.50;
    double meanThicknessMm = 2.50;
    bool inward = true;
    int rimProfile = 0; // 0=SoftBevel(2.5), 1=Rounded, 2=Flat
    double moldClearanceOffsetMm = 0.0;
    bool warnClamped = false;
    std::vector<int> clampedVertexIndices;
    std::vector<double> perVertexThicknessMm;
};

class SurfaceDiagnosticThickenCard final : public QFrame {
    Q_OBJECT

public:
    explicit SurfaceDiagnosticThickenCard(QWidget* parent = nullptr);

    void setThickenDiagnostics(const SurfaceThickenDiagView& diag);

    double thicknessMm() const;
    bool isInward() const noexcept { return m_inward; }
    int selectedRimProfile() const noexcept { return m_rimProfile; }
    double moldClearanceOffsetMm() const;
    int worstClampedVertexIndex() const noexcept { return m_worstVertexIndex; }

    // Wave 2 Power Shell 5.0 collapsible section (SF-31)
    void setPowerShellExpanded(bool expanded);
    bool isPowerShellExpanded() const noexcept { return m_powerShellExpanded; }
    void setPowerShellSummary(const QString& text, bool isWarning = false);
    void setPowerShellConfig(bool enabled, bool useVarThick, double secondaryThickMm,
                             bool pierceFaces, bool enableAutoRelief, bool expandIfEnabled = true);

    void setDarkTheme(bool dark);
    void repositionInParent(const QRect& parentRect);

signals:
    void applyThickenRequested(double thicknessMm, bool inward, int rimProfile, double moldOffsetMm);
    void removeThickenRequested();
    void locateWorstClampedRequested(int vertexIndex);
    void applyPowerShellRequested(double baseThickMm, bool inward, int rimProfile, double moldOffsetMm,
                                  bool useVarThick, double secondaryThickMm,
                                  bool pierceSelectedFaces, bool enableAutoRelief);
    void openSubDDimensionsRequested();
    void closeRequested();

private:
    void updateDirectionButtons();
    void updateRimButtons();
    void applyThemeStyle();
    void syncCardHeight(const QRect& parentRect);
    void scrollPowerShellIntoView();

    QScrollArea* m_scrollArea = nullptr;
    QWidget* m_scrollBody = nullptr;
    QDoubleSpinBox* m_thicknessSpin = nullptr;
    QPushButton* m_inwardBtn = nullptr;
    QPushButton* m_outwardBtn = nullptr;
    QPushButton* m_rimSoftBtn = nullptr;
    QPushButton* m_rimRoundBtn = nullptr;
    QPushButton* m_rimFlatBtn = nullptr;
    QDoubleSpinBox* m_moldOffsetSpin = nullptr;
    QLabel* m_diagBanner = nullptr;
    QListWidget* m_clampedList = nullptr;
    QPushButton* m_locateWorstBtn = nullptr;
    QLabel* m_p5HintLabel = nullptr;

    QPushButton* m_psToggleBtn = nullptr;
    QWidget* m_psSection = nullptr;
    QCheckBox* m_psVarThickChk = nullptr;
    QDoubleSpinBox* m_psSecThickSpin = nullptr;
    QCheckBox* m_psPierceChk = nullptr;
    QCheckBox* m_psReliefChk = nullptr;
    QLabel* m_psStatusLbl = nullptr;

    bool m_inward = true;
    int m_rimProfile = 0; // Soft Bevel (2.5) default
    bool m_warnClamped = false;
    bool m_powerShellExpanded = false;
    bool m_psWarning = false;
    int m_worstVertexIndex = -1;
    bool m_darkTheme = false;
};

} // namespace TubeCAD::UI
