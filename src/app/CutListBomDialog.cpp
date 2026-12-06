// src/app/CutListBomDialog.cpp
#include "CutListBomDialog.h"

#ifdef TUBECAD_NEW_MODEL
#include <TubeCAD/Model/Core/MassPropertiesCalculator.h>
#include <TubeCAD/Model/Documents/PartDocument.h>
#include <TubeCAD/TubeCore/TubeFrameModel.h>
#endif

#include <QAbstractItemView>
#include <QComboBox>
#include <QFrame>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QPushButton>
#include <QTabWidget>
#include <QTableWidget>
#include <QTableWidgetItem>
#include <QVBoxLayout>

namespace TubeCAD::AppShell {

namespace {

QTableWidgetItem* makeReadOnlyCell(const QString& text, Qt::Alignment align = Qt::AlignLeft | Qt::AlignVCenter)
{
    auto* item = new QTableWidgetItem(text);
    item->setFlags(item->flags() & ~Qt::ItemIsEditable);
    item->setTextAlignment(align);
    return item;
}

void styleTable(QTableWidget* table)
{
    table->setSelectionBehavior(QAbstractItemView::SelectRows);
    table->setSelectionMode(QAbstractItemView::SingleSelection);
    table->setAlternatingRowColors(true);
    table->verticalHeader()->setVisible(false);
    table->horizontalHeader()->setStretchLastSection(true);
    table->horizontalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
}

} // namespace

CutListBomDialog::CutListBomDialog(
    const TubeCAD::Model::PartDocument* partDocument,
    const TubeCAD::TubeCore::TubeFrameAssembly* tubeAssembly,
    QWidget* parent)
    : QDialog(parent), m_doc(partDocument), m_assembly(tubeAssembly)
{
    setObjectName(QStringLiteral("CutListBomDialog"));
    setWindowTitle(tr("Weldment Cut-List & Flat Plate BOM"));
    resize(880, 520);
    buildUi();
    refreshData();
}

void CutListBomDialog::buildUi()
{
    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(12, 10, 12, 10);
    root->setSpacing(8);

    // Top Material & Summary Bar
    auto* topBar = new QHBoxLayout();
    auto* matLabel = new QLabel(tr("Material Density:"), this);
    m_materialCombo = new QComboBox(this);
    m_materialCombo->setObjectName(QStringLiteral("CutListMaterialCombo"));
#ifdef TUBECAD_NEW_MODEL
    using Preset = TubeCAD::Model::ShopMaterialPreset;
    const Preset presets[] = {
        Preset::Steel_1020_SS400, Preset::Chromoly_4130,
        Preset::Stainless_304, Preset::Aluminum_6061_T6, Preset::Plastic_PETG_PLA
    };
    for (Preset p : presets) {
        const double rho = TubeCAD::Model::MassPropertiesCalculator::presetDensityGCm3(p);
        const QString name = TubeCAD::Model::MassPropertiesCalculator::presetDisplayName(p);
        m_materialCombo->addItem(QStringLiteral("%1 (%2 g/cm\u00B3)").arg(name).arg(rho, 0, 'f', 2), rho);
    }
#else
    m_materialCombo->addItem(QStringLiteral("Steel 1020 / SS400 (7.85 g/cm\u00B3)"), 7.85);
#endif
    connect(m_materialCombo, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, [this](int) { refreshData(); });

    m_summaryBanner = new QLabel(this);
    m_summaryBanner->setObjectName(QStringLiteral("CutListSummaryBanner"));
    m_summaryBanner->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    QFont bannerFont = m_summaryBanner->font();
    bannerFont.setBold(true);
    m_summaryBanner->setFont(bannerFont);

    topBar->addWidget(matLabel);
    topBar->addWidget(m_materialCombo);
    topBar->addStretch(1);
    topBar->addWidget(m_summaryBanner);
    root->addLayout(topBar);

    // 3-Tab Table Area
    m_tabs = new QTabWidget(this);
    m_tabs->setObjectName(QStringLiteral("CutListBomTabs"));

    m_tubesTable = new QTableWidget(0, 10, this);
    m_tubesTable->setObjectName(QStringLiteral("CutListTubesTable"));
    m_tubesTable->setHorizontalHeaderLabels({
        tr("Item"), tr("Qty"), tr("Members"), tr("Type"), tr("Profile"),
        tr("Cut / Dev (mm)"), tr("Bends"), tr("CLR"), tr("Notch"), tr("Total Mass (kg)")
    });
    styleTable(m_tubesTable);
    connect(m_tubesTable, &QTableWidget::cellClicked, this, [this](int row, int) {
        if (QTableWidgetItem* it = m_tubesTable->item(row, 0)) {
            const int mid = it->data(Qt::UserRole).toInt();
            if (mid > 0) emit tubeMemberClicked(mid);
        }
    });
    m_tabs->addTab(m_tubesTable, tr("Tubes (0)"));

    m_platesTable = new QTableWidget(0, 8, this);
    m_platesTable->setObjectName(QStringLiteral("CutListPlatesTable"));
    m_platesTable->setHorizontalHeaderLabels({
        tr("Item"), tr("Qty"), tr("Plates"), tr("Thickness (mm)"),
        tr("Blank W \u00D7 L (mm)"), tr("Holes"), tr("Area (mm\u00B2)"), tr("Total Mass (kg)")
    });
    styleTable(m_platesTable);
    connect(m_platesTable, &QTableWidget::cellClicked, this, [this](int row, int) {
        if (QTableWidgetItem* it = m_platesTable->item(row, 0)) {
            const int bid = it->data(Qt::UserRole).toInt();
            if (bid > 0) emit solidBodyClicked(bid);
        }
    });
    m_tabs->addTab(m_platesTable, tr("Flat Plates (0)"));

    auto* summaryPage = new QWidget(this);
    auto* sumLay = new QVBoxLayout(summaryPage);
    sumLay->setContentsMargins(8, 8, 8, 8);
    m_summaryTotalsLabel = new QLabel(summaryPage);
    m_summaryTotalsLabel->setWordWrap(true);
    sumLay->addWidget(m_summaryTotalsLabel);

    auto* otherHdr = new QLabel(tr("Non-Flat 3D / CNC Solids (exported in Frame_Assembly.step, excluded from 2D DXF):"), summaryPage);
    sumLay->addWidget(otherHdr);

    m_otherTable = new QTableWidget(0, 4, summaryPage);
    m_otherTable->setObjectName(QStringLiteral("CutListNonFlatTable"));
    m_otherTable->setHorizontalHeaderLabels({tr("Body"), tr("Volume (mm\u00B3)"), tr("Mass (kg)"), tr("DXF Exclusion Reason")});
    styleTable(m_otherTable);
    connect(m_otherTable, &QTableWidget::cellClicked, this, [this](int row, int) {
        if (QTableWidgetItem* it = m_otherTable->item(row, 0)) {
            const int bid = it->data(Qt::UserRole).toInt();
            if (bid > 0) emit solidBodyClicked(bid);
        }
    });
    sumLay->addWidget(m_otherTable, 1);
    m_tabs->addTab(summaryPage, tr("Summary"));
    root->addWidget(m_tabs, 1);

    // Bottom Action Buttons
    auto* btnRow = new QHBoxLayout();
    auto* tipLabel = new QLabel(tr("Tip: click any tube or plate row to highlight it in the 3D viewport."), this);
    m_exportCsvBtn = new QPushButton(tr("Export Cut-List CSV\u2026"), this);
    m_exportCsvBtn->setObjectName(QStringLiteral("CutListExportCsvBtn"));
    m_exportPackBtn = new QPushButton(tr("Export Fabrication Pack\u2026"), this);
    m_exportPackBtn->setObjectName(QStringLiteral("CutListExportPackBtn"));
    m_exportPackBtn->setDefault(true);
    auto* closeBtn = new QPushButton(tr("Close"), this);

    connect(m_exportCsvBtn, &QPushButton::clicked, this, [this]() {
        emit exportCsvRequested(selectedDensityGCm3());
    });
    connect(m_exportPackBtn, &QPushButton::clicked, this, [this]() {
        emit exportShopPackRequested(selectedDensityGCm3());
    });
    connect(closeBtn, &QPushButton::clicked, this, &QDialog::accept);

    btnRow->addWidget(tipLabel);
    btnRow->addStretch(1);
    btnRow->addWidget(m_exportCsvBtn);
    btnRow->addWidget(m_exportPackBtn);
    btnRow->addWidget(closeBtn);
    root->addLayout(btnRow);
}

double CutListBomDialog::selectedDensityGCm3() const
{
    if (!m_materialCombo) return 7.85;
    bool ok = false;
    const double rho = m_materialCombo->currentData().toDouble(&ok);
    return (ok && rho > 0.0) ? rho : 7.85;
}

void CutListBomDialog::refreshData()
{
#ifdef TUBECAD_NEW_MODEL
    m_report = TubeCAD::TubeCore::CutListGenerator::generate(m_doc, m_assembly, selectedDensityGCm3());
#endif
    populateTables();
}

void CutListBomDialog::populateTables()
{
#ifdef TUBECAD_NEW_MODEL
    // Tubes tab
    m_tubesTable->setRowCount(static_cast<int>(m_report.tubeRows.size()));
    for (int r = 0; r < static_cast<int>(m_report.tubeRows.size()); ++r) {
        const auto& row = m_report.tubeRows[static_cast<std::size_t>(r)];
        auto* itemCell = makeReadOnlyCell(QString::number(row.itemNo), Qt::AlignCenter);
        if (!row.memberIds.empty()) itemCell->setData(Qt::UserRole, row.memberIds.front());
        m_tubesTable->setItem(r, 0, itemCell);
        m_tubesTable->setItem(r, 1, makeReadOnlyCell(QString::number(row.qty), Qt::AlignCenter));
        m_tubesTable->setItem(r, 2, makeReadOnlyCell(row.memberNames));
        m_tubesTable->setItem(r, 3, makeReadOnlyCell(row.typeLabel));
        m_tubesTable->setItem(r, 4, makeReadOnlyCell(row.profileLabel));
        m_tubesTable->setItem(r, 5, makeReadOnlyCell(QString::number(row.cutOrDevLengthMm, 'f', 1), Qt::AlignRight | Qt::AlignVCenter));
        m_tubesTable->setItem(r, 6, makeReadOnlyCell(QString::number(row.bendCount), Qt::AlignCenter));
        const QString clrTxt = (row.kind == TubeCAD::TubeCore::TubeMemberKind::BentTube)
            ? QStringLiteral("R%1").arg(row.clrMm, 0, 'f', 1) : QStringLiteral("-");
        m_tubesTable->setItem(r, 7, makeReadOnlyCell(clrTxt, Qt::AlignCenter));
        m_tubesTable->setItem(r, 8, makeReadOnlyCell(row.notchSummary, Qt::AlignCenter));
        m_tubesTable->setItem(r, 9, makeReadOnlyCell(QString::number(row.totalMassKg, 'f', 3), Qt::AlignRight | Qt::AlignVCenter));
    }
    m_tabs->setTabText(0, tr("Tubes (%1)").arg(m_report.totalTubeCount));

    // Flat Plates tab
    m_platesTable->setRowCount(static_cast<int>(m_report.plateRows.size()));
    for (int r = 0; r < static_cast<int>(m_report.plateRows.size()); ++r) {
        const auto& p = m_report.plateRows[static_cast<std::size_t>(r)];
        auto* itemCell = makeReadOnlyCell(QString::number(p.itemNo), Qt::AlignCenter);
        if (!p.bodyIds.empty()) itemCell->setData(Qt::UserRole, p.bodyIds.front());
        m_platesTable->setItem(r, 0, itemCell);
        m_platesTable->setItem(r, 1, makeReadOnlyCell(QString::number(p.qty), Qt::AlignCenter));
        m_platesTable->setItem(r, 2, makeReadOnlyCell(p.bodyNames));
        m_platesTable->setItem(r, 3, makeReadOnlyCell(QString::number(p.thicknessMm, 'f', 2), Qt::AlignRight | Qt::AlignVCenter));
        m_platesTable->setItem(r, 4, makeReadOnlyCell(
            QStringLiteral("%1 \u00D7 %2").arg(p.blankWidthMm, 0, 'f', 1).arg(p.blankLengthMm, 0, 'f', 1),
            Qt::AlignRight | Qt::AlignVCenter));
        m_platesTable->setItem(r, 5, makeReadOnlyCell(QString::number(p.holeCount), Qt::AlignCenter));
        m_platesTable->setItem(r, 6, makeReadOnlyCell(QString::number(p.faceAreaMm2, 'f', 1), Qt::AlignRight | Qt::AlignVCenter));
        m_platesTable->setItem(r, 7, makeReadOnlyCell(QString::number(p.totalMassKg, 'f', 3), Qt::AlignRight | Qt::AlignVCenter));
    }
    m_tabs->setTabText(1, tr("Flat Plates (%1)").arg(m_report.totalPlateCount));

    // Non-Flat Solids & Summary tab
    m_otherTable->setRowCount(static_cast<int>(m_report.nonFlatRows.size()));
    for (int r = 0; r < static_cast<int>(m_report.nonFlatRows.size()); ++r) {
        const auto& nf = m_report.nonFlatRows[static_cast<std::size_t>(r)];
        auto* nameCell = makeReadOnlyCell(nf.name);
        nameCell->setData(Qt::UserRole, nf.bodyId);
        m_otherTable->setItem(r, 0, nameCell);
        m_otherTable->setItem(r, 1, makeReadOnlyCell(QString::number(nf.volumeMm3, 'f', 1), Qt::AlignRight | Qt::AlignVCenter));
        m_otherTable->setItem(r, 2, makeReadOnlyCell(QString::number(nf.massKg, 'f', 3), Qt::AlignRight | Qt::AlignVCenter));
        m_otherTable->setItem(r, 3, makeReadOnlyCell(nf.nonFlatReason));
    }
    m_tabs->setTabText(2, tr("Summary (%1)").arg(static_cast<int>(m_report.nonFlatRows.size())));

    m_summaryBanner->setText(tr("Total: %1 tubes (%2 m) | %3 flat plates | Mass %4 kg")
        .arg(m_report.totalTubeCount)
        .arg(m_report.totalTubeLengthMm / 1000.0, 0, 'f', 2)
        .arg(m_report.totalPlateCount)
        .arg(m_report.grandTotalMassKg, 0, 'f', 2));

    m_summaryTotalsLabel->setText(tr(
        "<b>Tube Stock:</b> %1 members (%2 grouped lines) \u2014 Total Length <b>%3 mm</b> (%4 m), Mass <b>%5 kg</b><br/>"
        "<b>Laser Flat Plates (DXF 1:1):</b> %6 plates (%7 grouped blanks) \u2014 Mass <b>%8 kg</b><br/>"
        "<b>Other CNC / Non-Flat Solids:</b> %9 bodies \u2014 Mass <b>%10 kg</b><br/>"
        "<b>Grand Total Assembly Mass (@ %11 g/cm\u00B3):</b> <b>%12 kg</b>")
        .arg(m_report.totalTubeCount)
        .arg(static_cast<int>(m_report.tubeRows.size()))
        .arg(m_report.totalTubeLengthMm, 0, 'f', 1)
        .arg(m_report.totalTubeLengthMm / 1000.0, 0, 'f', 2)
        .arg(m_report.totalTubeMassKg, 0, 'f', 3)
        .arg(m_report.totalPlateCount)
        .arg(static_cast<int>(m_report.plateRows.size()))
        .arg(m_report.totalPlateMassKg, 0, 'f', 3)
        .arg(static_cast<int>(m_report.nonFlatRows.size()))
        .arg(m_report.totalOtherSolidMassKg, 0, 'f', 3)
        .arg(m_report.densityGCm3, 0, 'f', 2)
        .arg(m_report.grandTotalMassKg, 0, 'f', 3));
#endif
}

} // namespace TubeCAD::AppShell
