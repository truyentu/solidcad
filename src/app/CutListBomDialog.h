// src/app/CutListBomDialog.h
// Live Weldment Cut-List & Flat Plate DXF BOM inspection and export dialog (Stage B-4 B4-01).
#pragma once

#include <QDialog>
#include <QPointer>
#include <QString>

#ifdef TUBECAD_NEW_MODEL
#include <TubeCAD/TubeCore/CutListGenerator.h>
#endif

class QComboBox;
class QLabel;
class QPushButton;
class QTabWidget;
class QTableWidget;

namespace TubeCAD::Model {
class PartDocument;
}

namespace TubeCAD::TubeCore {
class TubeFrameAssembly;
}

namespace TubeCAD::AppShell {

class CutListBomDialog : public QDialog {
    Q_OBJECT

public:
    explicit CutListBomDialog(
        const TubeCAD::Model::PartDocument* partDocument,
        const TubeCAD::TubeCore::TubeFrameAssembly* tubeAssembly,
        QWidget* parent = nullptr);
    ~CutListBomDialog() override = default;

    void refreshData();
    double selectedDensityGCm3() const;

signals:
    void tubeMemberClicked(int memberId);
    void solidBodyClicked(int bodyId);
    void exportCsvRequested(double densityGCm3);
    void exportShopPackRequested(double densityGCm3);

private:
    void buildUi();
    void populateTables();

    const TubeCAD::Model::PartDocument* m_doc = nullptr;
    const TubeCAD::TubeCore::TubeFrameAssembly* m_assembly = nullptr;
#ifdef TUBECAD_NEW_MODEL
    TubeCAD::TubeCore::CutListReport m_report;
#endif
    QComboBox* m_materialCombo = nullptr;
    QLabel* m_summaryBanner = nullptr;
    QTabWidget* m_tabs = nullptr;
    QTableWidget* m_tubesTable = nullptr;
    QTableWidget* m_platesTable = nullptr;
    QTableWidget* m_otherTable = nullptr;
    QLabel* m_summaryTotalsLabel = nullptr;
    QPushButton* m_exportCsvBtn = nullptr;
    QPushButton* m_exportPackBtn = nullptr;
};

} // namespace TubeCAD::AppShell
