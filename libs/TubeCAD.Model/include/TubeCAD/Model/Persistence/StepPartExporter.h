// libs/TubeCAD.Model/include/TubeCAD/Model/Persistence/StepPartExporter.h
#pragma once

#include <QByteArray>
#include <QString>
#include <TopoDS_Shape.hxx>
#include <vector>

namespace TubeCAD::Model {

class PartDocument;

struct StepExportOptions {
    QString unit = QStringLiteral("MM");
    bool activeBodiesOnly = true;
    bool validateBRep = true;
    bool allowSurfaceShells = false; // Q3: false = Solid-only (blocks open SurfaceShell with ERR_STEP_SHELL_BLOCKED_SOLID_ONLY)
    std::vector<int> selectedBodyIds;
};

struct StepExportResult {
    bool ok = false;
    int exportedBodyCount = 0;
    int exportedShellCount = 0;
    double totalVolumeMm3 = 0.0;
    QString warningCode;
    QString errorCode;
    QString errorMessage;
    QByteArray stepBytes;
};

/**
 * @brief Layer-2 headless STEP exporter for PartDocument solid bodies and B-Rep shapes.
 *
 * Exports only active solid bodies by default (excluding consumed/suppressed history),
 * validates B-Rep integrity and positive volume when requested, and enforces explicit
 * STEP length units without double-scaling mm geometry. Supports zero-disk in-memory
 * stream export via STEPControl_Writer::WriteStream.
 */
class StepPartExporter {
public:
    static StepExportResult exportDocument(
        const PartDocument& doc,
        const QString& path,
        const StepExportOptions& opts = {});

    static StepExportResult exportShapes(
        const std::vector<TopoDS_Shape>& shapes,
        const QString& path,
        const StepExportOptions& opts = {});

    static StepExportResult exportDocumentToBytes(
        const PartDocument& doc,
        const StepExportOptions& opts = {},
        QByteArray* outStepBytes = nullptr);

    static StepExportResult exportShapesToBytes(
        const std::vector<TopoDS_Shape>& shapes,
        const StepExportOptions& opts = {},
        QByteArray* outStepBytes = nullptr);
};

} // namespace TubeCAD::Model
