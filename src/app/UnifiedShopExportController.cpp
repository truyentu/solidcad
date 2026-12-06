// src/app/UnifiedShopExportController.cpp
#include "UnifiedShopExportController.h"

#include "CutListBomDialog.h"
#include "FusionShellController.h"
#include "MainWindow.h"
#include "ProjectPersistenceController.h"
#include "SolidWorksPayloadController.h"
#include "TubeFrameController.h"
#include "TubePanelController.h"
#include "viewer/VTKViewerWidget.h"

#include <QApplication>
#include <QCheckBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QPushButton>
#include <QSaveFile>
#include <QVBoxLayout>

#if defined(TUBECAD_NEW_MODEL) && defined(TUBECAD_HAS_FUSION_SHELL)
#include <TubeCAD/Model/Documents/PartDocument.h>
#include <TubeCAD/Model/Persistence/FlatPlateDxfExporter.h>
#include <TubeCAD/Model/Persistence/StepPartExporter.h>
#include <TubeCAD/TubeCore/CutListGenerator.h>
#include <TubeCAD/TubeCore/ShopPackExporter.h>
#include <TubeCAD/UI/Shell/DualZoneSidebarPanel.h>
#include <TubeCAD/UI/Shell/SceneBrowserPanel.h>
#include <tube/TubeToolSession.h>
#endif

namespace TubeCAD::AppShell {

namespace {

struct ScopedWaitCursor {
    ScopedWaitCursor() { QApplication::setOverrideCursor(Qt::WaitCursor); }
    ~ScopedWaitCursor() { QApplication::restoreOverrideCursor(); }
    ScopedWaitCursor(const ScopedWaitCursor&) = delete;
    ScopedWaitCursor& operator=(const ScopedWaitCursor&) = delete;
};

bool writeUtf8Atomically(const QString& path, const QString& text, QString& errOut)
{
    QSaveFile f(path);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        errOut = f.errorString();
        return false;
    }
    const QByteArray bytes = text.toUtf8();
    if (f.write(bytes) != bytes.size()) {
        f.cancelWriting();
        errOut = QStringLiteral("Incomplete file write.");
        return false;
    }
    if (!f.commit()) {
        errOut = f.errorString();
        return false;
    }
    return true;
}

} // namespace

UnifiedShopExportController::UnifiedShopExportController(Deps deps, QObject* parent)
    : QObject(parent), m_deps(std::move(deps))
{}

QString UnifiedShopExportController::resolveExportStem() const
{
#ifdef TUBECAD_NEW_MODEL
    QString stem = m_deps.partDocument ? m_deps.partDocument->name().trimmed() : QString();
    if (stem.isEmpty() || stem == QLatin1String("Untitled")) {
        if (m_deps.persistenceController && !m_deps.persistenceController->currentProjectPath().isEmpty()) {
            stem = QFileInfo(m_deps.persistenceController->currentProjectPath()).baseName();
        }
    }
    return TubeCAD::TubeCore::ShopPackExporter::sanitizeFileStem(stem, QStringLiteral("TubeCAD_Assembly"));
#else
    return QStringLiteral("TubeCAD_Assembly");
#endif
}

void UnifiedShopExportController::emitStatus(const QString& msg) const
{
    if (m_deps.statusCallback && !msg.isEmpty()) m_deps.statusCallback(msg);
}

void UnifiedShopExportController::openCutListBomDialog()
{
#if defined(TUBECAD_NEW_MODEL) && defined(TUBECAD_HAS_FUSION_SHELL)
    const TubeCAD::TubeCore::TubeFrameAssembly* asmPtr =
        (m_deps.tubeFrameController && m_deps.tubeFrameController->session())
            ? &m_deps.tubeFrameController->session()->assembly
            : nullptr;

    auto* dlg = new CutListBomDialog(m_deps.partDocument.data(), asmPtr, m_deps.mainWindow.data());
    dlg->setAttribute(Qt::WA_DeleteOnClose, true);
    connect(dlg, &CutListBomDialog::tubeMemberClicked, this, [this](int memberId) {
        m_selectedTubeMemberId = memberId;
        const QString id = QStringLiteral("tubeframe_%1").arg(memberId);
        if (m_deps.fusionShell && m_deps.fusionShell->sceneBrowser()) {
            m_deps.fusionShell->sceneBrowser()->selectItemById(id);
        }
        if (m_deps.mainWindow) {
            if (auto* sb = m_deps.mainWindow->findChild<TubeCAD::UI::DualZoneSidebarPanel*>()) {
                sb->selectEntity(id);
            }
        }
        emitStatus(tr("Selected Tube #%1 from Cut-List BOM").arg(memberId));
    });
    connect(dlg, &CutListBomDialog::solidBodyClicked, this, [this](int bodyId) {
        const QString id = QStringLiteral("solidbody_%1").arg(bodyId);
        if (m_deps.fusionShell && m_deps.fusionShell->sceneBrowser()) {
            m_deps.fusionShell->sceneBrowser()->selectItemById(id);
        }
        if (m_deps.mainWindow) {
            if (auto* sb = m_deps.mainWindow->findChild<TubeCAD::UI::DualZoneSidebarPanel*>()) {
                sb->selectEntity(id);
            }
        }
        emitStatus(tr("Selected Solid Body #%1 from Cut-List BOM").arg(bodyId));
    });
    connect(dlg, &CutListBomDialog::exportCsvRequested, this, [this](double rho) { exportCutListCsv(rho); });
    connect(dlg, &CutListBomDialog::exportShopPackRequested, this, [this](double rho) { exportFabricationPack(rho); });
    dlg->show();
    dlg->raise();
    dlg->activateWindow();
#endif
}

bool UnifiedShopExportController::exportCutListCsv(double densityGCm3)
{
#if defined(TUBECAD_NEW_MODEL) && defined(TUBECAD_HAS_FUSION_SHELL)
    const TubeCAD::TubeCore::TubeFrameAssembly* asmPtr =
        (m_deps.tubeFrameController && m_deps.tubeFrameController->session())
            ? &m_deps.tubeFrameController->session()->assembly
            : nullptr;
    const auto report = TubeCAD::TubeCore::CutListGenerator::generate(m_deps.partDocument.data(), asmPtr, densityGCm3);
    if (report.tubeRows.empty() && report.plateRows.empty() && report.nonFlatRows.empty()) {
        QMessageBox::information(m_deps.mainWindow, tr("Export Cut-List CSV"), tr("No tubes or solid bodies to export."));
        return false;
    }
    QString path = QFileDialog::getSaveFileName(
        m_deps.mainWindow, tr("Export Cut-List & Plate BOM CSV"),
        resolveExportStem() + QStringLiteral("_CutList_BOM.csv"), tr("CSV Files (*.csv);;All Files (*)"));
    if (path.isEmpty()) return false;
    if (!path.endsWith(QStringLiteral(".csv"), Qt::CaseInsensitive)) path += QStringLiteral(".csv");

    QString err;
    if (!writeUtf8Atomically(path, TubeCAD::TubeCore::CutListGenerator::formatCutListCsv(report), err)) {
        QMessageBox::critical(m_deps.mainWindow, tr("Export Cut-List CSV Error"), err);
        return false;
    }
    emitStatus(tr("Exported Cut-List BOM CSV (%1 tubes, %2 flat plates) to %3")
        .arg(report.totalTubeCount).arg(report.totalPlateCount).arg(QFileInfo(path).fileName()));
    return true;
#else
    Q_UNUSED(densityGCm3);
    return false;
#endif
}

bool UnifiedShopExportController::exportFabricationPack(double densityGCm3)
{
#if defined(TUBECAD_NEW_MODEL) && defined(TUBECAD_HAS_FUSION_SHELL)
    const TubeCAD::TubeCore::TubeFrameAssembly* asmPtr =
        (m_deps.tubeFrameController && m_deps.tubeFrameController->session())
            ? &m_deps.tubeFrameController->session()->assembly
            : nullptr;
    const bool hasBodies = m_deps.partDocument && m_deps.partDocument->bodyRegistry().activeCount() > 0;
    const bool hasTubes = asmPtr && !asmPtr->members().empty();
    if (!hasBodies && !hasTubes) {
        QMessageBox::information(m_deps.mainWindow, tr("Export Fabrication Pack"),
            tr("Create at least one 3D solid body or tube member before exporting a Fabrication Pack."));
        return false;
    }

    QDialog dlg(m_deps.mainWindow);
    dlg.setObjectName(QStringLiteral("ExportFabricationPackDialog"));
    dlg.setWindowTitle(tr("Export Unified Fabrication Pack"));
    dlg.resize(520, 210);
    auto* lay = new QVBoxLayout(&dlg);
    lay->addWidget(new QLabel(tr("Exports Frame_Assembly.step, individual Tubes_STEP/*.step, YBC_Tables.csv (Bent tubes only), FlatPlates_1to1/*.dxf, CutList_BOM.csv & Pack_Manifest.json:"), &dlg));

    auto* dirRow = new QHBoxLayout();
    auto* dirEdit = new QLineEdit(QDir::homePath() + QLatin1Char('/') + resolveExportStem() + QStringLiteral("_ShopPack"), &dlg);
    dirEdit->setObjectName(QStringLiteral("ShopPackDirEdit"));
    auto* browseBtn = new QPushButton(tr("Browse\u2026"), &dlg);
    connect(browseBtn, &QPushButton::clicked, &dlg, [&]() {
        const QString picked = QFileDialog::getExistingDirectory(&dlg, tr("Select Fabrication Pack Output Folder"), dirEdit->text());
        if (!picked.isEmpty()) dirEdit->setText(picked);
    });
    dirRow->addWidget(dirEdit, 1);
    dirRow->addWidget(browseBtn);
    lay->addLayout(dirRow);

    auto* zipCheck = new QCheckBox(tr("Also create .zip archive (D1 — ready to send to fab shop)"), &dlg);
    zipCheck->setObjectName(QStringLiteral("ShopPackCreateZipCheck"));
    zipCheck->setChecked(true);
    lay->addWidget(zipCheck);

    auto* btns = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dlg);
    btns->button(QDialogButtonBox::Ok)->setText(tr("Export Pack"));
    connect(btns, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
    connect(btns, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
    lay->addWidget(btns);

    if (dlg.exec() != QDialog::Accepted) return false;
    const QString outDir = dirEdit->text().trimmed();
    if (outDir.isEmpty()) return false;

    TubeCAD::TubeCore::ShopPackExportOptions opts;
    opts.packName = resolveExportStem();
    opts.densityGCm3 = densityGCm3;
    opts.createZipArchive = zipCheck->isChecked();

    TubeCAD::TubeCore::ShopPackExportResult res;
    { ScopedWaitCursor wait; res = TubeCAD::TubeCore::ShopPackExporter::exportFabricationPack(m_deps.partDocument.data(), asmPtr, outDir, opts); }
    if (!res.ok) {
        QMessageBox::critical(m_deps.mainWindow, tr("Fabrication Pack Export Error"), res.errorMessage);
        return false;
    }

    const QString summary = tr(
        "Fabrication Pack exported successfully!\n\n"
        "Folder: %1\n%2"
        "Assembly Bodies: %3 | Tube STEPs: %4 | Flat Plate DXFs: %5 | Bent YBC Tubes: %6\n"
        "Total Mass: %7 kg (%8 files generated)")
        .arg(res.outputDir)
        .arg(res.zipFilePath.isEmpty() ? QString() : tr("ZIP Archive: %1\n").arg(res.zipFilePath))
        .arg(res.assemblyBodyCount).arg(res.tubeStepCount).arg(res.flatPlateDxfCount)
        .arg(res.bentTubeYbcCount).arg(res.cutList.grandTotalMassKg, 0, 'f', 2)
        .arg(res.generatedFiles.size());
    emitStatus(tr("Exported Fabrication Pack (%1 files) to %2").arg(res.generatedFiles.size()).arg(res.outputDir));
    QMessageBox::information(m_deps.mainWindow, tr("Export Fabrication Pack"), summary);
    return true;
#else
    Q_UNUSED(densityGCm3);
    return false;
#endif
}

bool UnifiedShopExportController::exportUnifiedPartStep()
{
#if defined(TUBECAD_NEW_MODEL) && defined(TUBECAD_HAS_FUSION_SHELL)
    std::vector<TopoDS_Shape> shapes;
    if (m_deps.partDocument) {
        for (const auto& b : m_deps.partDocument->bodyRegistry().activeBodies()) {
            if (!b.shape.IsNull()) shapes.push_back(b.shape);
        }
    }
    if (m_deps.tubeFrameController && m_deps.tubeFrameController->session()) {
        for (const auto& m : m_deps.tubeFrameController->session()->assembly.members()) {
            if (!m.activeShape().IsNull()) shapes.push_back(m.activeShape());
        }
    }
    if (shapes.empty()) {
        QMessageBox::information(m_deps.mainWindow, tr("Export Part / Assembly STEP"),
            tr("No active solid bodies or tube members available to export."));
        return false;
    }
    QString path = QFileDialog::getSaveFileName(
        m_deps.mainWindow, tr("Export Assembly STEP (Solid Bodies + Tubes)"),
        resolveExportStem() + QStringLiteral(".step"), tr("STEP Files (*.step *.stp);;All Files (*)"));
    if (path.isEmpty()) return false;
    if (!path.endsWith(QStringLiteral(".step"), Qt::CaseInsensitive) &&
        !path.endsWith(QStringLiteral(".stp"), Qt::CaseInsensitive)) path += QStringLiteral(".step");

    TubeCAD::Model::StepExportOptions opts;
    opts.unit = QStringLiteral("MM");
    opts.validateBRep = false;
    TubeCAD::Model::StepExportResult res;
    { ScopedWaitCursor wait; res = TubeCAD::Model::StepPartExporter::exportShapes(shapes, path, opts); }
    if (!res.ok) {
        QMessageBox::critical(m_deps.mainWindow, tr("Export STEP Error"), res.errorMessage);
        return false;
    }
    const QString msg = tr("Exported %1 bodies/tubes (%2 mm\u00B3) to %3")
        .arg(res.exportedBodyCount).arg(res.totalVolumeMm3, 0, 'f', 1).arg(QFileInfo(path).fileName());
    emitStatus(msg);
    QMessageBox::information(m_deps.mainWindow, tr("Export Part / Assembly STEP"), msg + QStringLiteral("\n\n") + path);
    return true;
#else
    return false;
#endif
}

bool UnifiedShopExportController::exportUnifiedFlatPlateDxf()
{
#if defined(TUBECAD_NEW_MODEL) && defined(TUBECAD_HAS_FUSION_SHELL)
    if (!m_deps.partDocument || m_deps.partDocument->bodyRegistry().activeCount() == 0) {
        QMessageBox::information(m_deps.mainWindow, tr("Export Flat Plate DXF (1:1)"),
            tr("No active 3D solid bodies in document."));
        return false;
    }
    struct PlateCandidate { int bodyId; QString name; TopoDS_Shape shape; TubeCAD::Model::FlatPlateMetrics metrics; };
    std::vector<PlateCandidate> plates;
    for (const auto& b : m_deps.partDocument->bodyRegistry().activeBodies()) {
        TubeCAD::Model::FlatPlateMetrics pm;
        if (TubeCAD::Model::FlatPlateDxfExporter::analyzeFlatPlateShape(b.shape, pm) && pm.isFlatPlate) {
            plates.push_back({b.bodyId, b.name, b.shape, pm});
        }
    }
    if (plates.empty()) {
        QMessageBox::warning(m_deps.mainWindow, tr("Export Flat Plate DXF (1:1)"),
            tr("None of the active solid bodies are uniform-thickness flat plates suitable for 1:1 2D laser DXF."));
        return false;
    }

    auto exportSingle = [&](const PlateCandidate& c) -> bool {
        const QString stem = TubeCAD::TubeCore::ShopPackExporter::sanitizeFileStem(c.name, QStringLiteral("plate"));
        QString path = QFileDialog::getSaveFileName(
            m_deps.mainWindow, tr("Export Flat Plate DXF (1:1)"),
            QStringLiteral("%1_t%2mm.dxf").arg(stem).arg(c.metrics.thicknessMm, 0, 'f', 1),
            tr("DXF R12 Files (*.dxf);;All Files (*)"));
        if (path.isEmpty()) return false;
        if (!path.endsWith(QStringLiteral(".dxf"), Qt::CaseInsensitive)) path += QStringLiteral(".dxf");
        const auto rep = TubeCAD::Model::FlatPlateDxfExporter::exportShapeToDxf(c.shape, path);
        if (!rep.success) {
            QMessageBox::warning(m_deps.mainWindow, tr("Export Flat Plate DXF"), rep.errorMessage);
            return false;
        }
        emitStatus(tr("Exported 1:1 DXF '%1' (t=%2 mm, %3\u00D7%4 mm, %5 holes)")
            .arg(QFileInfo(path).fileName()).arg(c.metrics.thicknessMm, 0, 'f', 2)
            .arg(c.metrics.blankWidthMm, 0, 'f', 1).arg(c.metrics.blankLengthMm, 0, 'f', 1).arg(c.metrics.holeLoopCount));
        return true;
    };

    if (plates.size() == 1) return exportSingle(plates.front());

    // Multi-plate picker dialog (1 single plate OR batch folder)
    QDialog dlg(m_deps.mainWindow);
    dlg.setWindowTitle(tr("Export Flat Plate DXF (1:1) \u2014 %1 Plates Found").arg(static_cast<int>(plates.size())));
    dlg.resize(460, 300);
    auto* lay = new QVBoxLayout(&dlg);
    lay->addWidget(new QLabel(tr("Select one flat plate to save as .dxf, or export all plates to a folder:"), &dlg));
    auto* list = new QListWidget(&dlg);
    for (const auto& c : plates) {
        list->addItem(QStringLiteral("%1  (t=%2 mm, %3\u00D7%4 mm, %5 holes)")
            .arg(c.name).arg(c.metrics.thicknessMm, 0, 'f', 1)
            .arg(c.metrics.blankWidthMm, 0, 'f', 1).arg(c.metrics.blankLengthMm, 0, 'f', 1).arg(c.metrics.holeLoopCount));
    }
    list->setCurrentRow(0);
    lay->addWidget(list, 1);

    auto* row = new QHBoxLayout();
    auto* oneBtn = new QPushButton(tr("Export Selected DXF\u2026"), &dlg);
    auto* allBtn = new QPushButton(tr("Export All %1 Plates to Folder\u2026").arg(static_cast<int>(plates.size())), &dlg);
    auto* cancelBtn = new QPushButton(tr("Cancel"), &dlg);
    int mode = 0;
    connect(oneBtn, &QPushButton::clicked, &dlg, [&]() { mode = 1; dlg.accept(); });
    connect(allBtn, &QPushButton::clicked, &dlg, [&]() { mode = 2; dlg.accept(); });
    connect(cancelBtn, &QPushButton::clicked, &dlg, &QDialog::reject);
    row->addWidget(oneBtn); row->addWidget(allBtn); row->addStretch(1); row->addWidget(cancelBtn);
    lay->addLayout(row);

    if (dlg.exec() != QDialog::Accepted) return false;
    if (mode == 1) {
        const int idx = std::max(0, list->currentRow());
        return exportSingle(plates[static_cast<std::size_t>(idx)]);
    }
    if (mode == 2) {
        const QString dirPath = QFileDialog::getExistingDirectory(m_deps.mainWindow, tr("Select Folder for Flat Plate DXFs"));
        if (dirPath.isEmpty()) return false;
        QDir dir(dirPath);
        int okCount = 0;
        for (const auto& c : plates) {
            const QString fn = QStringLiteral("%1_id%2_t%3mm.dxf")
                .arg(TubeCAD::TubeCore::ShopPackExporter::sanitizeFileStem(c.name, QStringLiteral("plate")))
                .arg(c.bodyId).arg(c.metrics.thicknessMm, 0, 'f', 1);
            if (TubeCAD::Model::FlatPlateDxfExporter::exportShapeToDxf(c.shape, dir.filePath(fn)).success) ++okCount;
        }
        emitStatus(tr("Batch exported %1 / %2 flat plate DXFs to %3").arg(okCount).arg(static_cast<int>(plates.size())).arg(dirPath));
        return okCount > 0;
    }
    return false;
#else
    return false;
#endif
}

bool UnifiedShopExportController::exportTubeStepUnified()
{
#if defined(TUBECAD_NEW_MODEL) && defined(TUBECAD_HAS_FUSION_SHELL)
    auto* sess = m_deps.tubeFrameController ? m_deps.tubeFrameController->session().get() : nullptr;
    if (sess && !sess->assembly.members().empty()) {
        std::vector<TopoDS_Shape> shapes;
        for (const auto& m : sess->assembly.members()) {
            if (!m.activeShape().IsNull()) shapes.push_back(m.activeShape());
        }
        QString path = QFileDialog::getSaveFileName(
            m_deps.mainWindow, tr("Export Tube Frame STEP"),
            resolveExportStem() + QStringLiteral("_Tubes.step"), tr("STEP Files (*.step *.stp);;All Files (*)"));
        if (path.isEmpty()) return false;
        if (!path.endsWith(QStringLiteral(".step"), Qt::CaseInsensitive)) path += QStringLiteral(".step");
        TubeCAD::Model::StepExportOptions opts;
        opts.validateBRep = false;
        const auto res = TubeCAD::Model::StepPartExporter::exportShapes(shapes, path, opts);
        if (!res.ok) {
            QMessageBox::critical(m_deps.mainWindow, tr("Export Tube STEP Error"), res.errorMessage);
            return false;
        }
        emitStatus(tr("Exported %1 tube members to %2").arg(res.exportedBodyCount).arg(QFileInfo(path).fileName()));
        return true;
    }
#endif
    if (m_deps.tubePanelController) { m_deps.tubePanelController->onExportSTEP(); return true; }
    return false;
}

bool UnifiedShopExportController::exportTubeLraUnified()
{
#if defined(TUBECAD_NEW_MODEL) && defined(TUBECAD_HAS_FUSION_SHELL)
    auto* sess = m_deps.tubeFrameController ? m_deps.tubeFrameController->session().get() : nullptr;
    if (sess && !sess->assembly.members().empty()) {
        int bentCount = 0;
        for (const auto& m : sess->assembly.members()) {
            if (m.kind == TubeCAD::TubeCore::TubeMemberKind::BentTube) ++bentCount;
        }
        if (bentCount == 0) {
            QMessageBox::information(m_deps.mainWindow, tr("Export Bend YBC / LRA Table"),
                tr("No CNC Bent Tube members in assembly (Cut-Weld members carry no YBC bend data per DEC-SC-004)."));
            return false;
        }
        QString path = QFileDialog::getSaveFileName(
            m_deps.mainWindow, tr("Export CNC Bend YBC / LRA CSV"),
            resolveExportStem() + QStringLiteral("_YBC_Tables.csv"), tr("CSV Files (*.csv);;All Files (*)"));
        if (path.isEmpty()) return false;
        if (!path.endsWith(QStringLiteral(".csv"), Qt::CaseInsensitive)) path += QStringLiteral(".csv");
        QString err;
        if (!writeUtf8Atomically(path, TubeCAD::TubeCore::CutListGenerator::formatYbcTablesCsv(sess->assembly), err)) {
            QMessageBox::critical(m_deps.mainWindow, tr("Export Bend YBC Error"), err);
            return false;
        }
        emitStatus(tr("Exported YBC bend table for %1 bent tubes to %2").arg(bentCount).arg(QFileInfo(path).fileName()));
        return true;
    }
#endif
    if (m_deps.tubePanelController) { m_deps.tubePanelController->onExportLRA(); return true; }
    return false;
}

bool UnifiedShopExportController::exportSelectedStraightTubeUnified()
{
#if defined(TUBECAD_NEW_MODEL) && defined(TUBECAD_HAS_FUSION_SHELL)
    auto* sess = m_deps.tubeFrameController ? m_deps.tubeFrameController->session().get() : nullptr;
    if (sess && !sess->assembly.members().empty()) {
        const TubeCAD::TubeCore::TubeFrameMember* target = sess->assembly.member(m_selectedTubeMemberId);
        if (!target) target = &sess->assembly.members().back();
        const QString stem = TubeCAD::TubeCore::ShopPackExporter::sanitizeFileStem(target->name(), QStringLiteral("Tube"));
        QString path = QFileDialog::getSaveFileName(
            m_deps.mainWindow, tr("Export Selected Tube STEP (%1)").arg(target->name()),
            stem + QStringLiteral(".step"), tr("STEP Files (*.step *.stp);;All Files (*)"));
        if (path.isEmpty()) return false;
        if (!path.endsWith(QStringLiteral(".step"), Qt::CaseInsensitive)) path += QStringLiteral(".step");
        TubeCAD::Model::StepExportOptions opts;
        opts.validateBRep = false;
        const auto res = TubeCAD::Model::StepPartExporter::exportShapes({target->activeShape()}, path, opts);
        if (!res.ok) {
            QMessageBox::critical(m_deps.mainWindow, tr("Export Selected Tube Error"), res.errorMessage);
            return false;
        }
        emitStatus(tr("Exported tube '%1' STEP to %2").arg(target->name(), QFileInfo(path).fileName()));
        return true;
    }
#endif
    if (m_deps.solidWorksController) { m_deps.solidWorksController->onExportSelectedStraightNotchedTube(); return true; }
    return false;
}

bool UnifiedShopExportController::exportAllStraightTubesUnified()
{
#if defined(TUBECAD_NEW_MODEL) && defined(TUBECAD_HAS_FUSION_SHELL)
    auto* sess = m_deps.tubeFrameController ? m_deps.tubeFrameController->session().get() : nullptr;
    if (sess && !sess->assembly.members().empty()) {
        const QString dirPath = QFileDialog::getExistingDirectory(m_deps.mainWindow, tr("Batch Export All Tube STEPs to Folder"));
        if (dirPath.isEmpty()) return false;
        QDir dir(dirPath);
        TubeCAD::Model::StepExportOptions opts;
        opts.validateBRep = false;
        int okCount = 0;
        for (const auto& m : sess->assembly.members()) {
            if (m.activeShape().IsNull()) continue;
            const QString fn = QStringLiteral("%1_id%2.step")
                .arg(TubeCAD::TubeCore::ShopPackExporter::sanitizeFileStem(m.name(), QStringLiteral("Tube")))
                .arg(m.id);
            if (TubeCAD::Model::StepPartExporter::exportShapes({m.activeShape()}, dir.filePath(fn), opts).ok) ++okCount;
        }
        emitStatus(tr("Batch exported %1 tube STEPs to %2").arg(okCount).arg(dirPath));
        return okCount > 0;
    }
#endif
    if (m_deps.solidWorksController) { m_deps.solidWorksController->onExportAllStraightNotchedTubes(); return true; }
    return false;
}

} // namespace TubeCAD::AppShell
