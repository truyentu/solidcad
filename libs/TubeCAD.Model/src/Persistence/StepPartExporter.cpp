// libs/TubeCAD.Model/src/Persistence/StepPartExporter.cpp
#include <TubeCAD/Model/Persistence/StepPartExporter.h>
#include <TubeCAD/Model/Documents/PartDocument.h>
#include "Core/StepStaticMutex.h"

#include <BRepCheck_Analyzer.hxx>
#include <BRepGProp.hxx>
#include <GProp_GProps.hxx>
#include <IFSelect_ReturnStatus.hxx>
#include <Interface_Static.hxx>
#include <STEPControl_Controller.hxx>
#include <STEPControl_StepModelType.hxx>
#include <STEPControl_Writer.hxx>
#include <Standard_Failure.hxx>
#include <TopAbs_ShapeEnum.hxx>
#include <TopExp_Explorer.hxx>

#include <QByteArray>
#include <QFile>
#include <QFileInfo>

#include <algorithm>
#include <cmath>
#include <exception>
#include <filesystem>
#include <sstream>

namespace TubeCAD::Model {

namespace {

struct NamedStepShape {
    TopoDS_Shape shape;
    QString name;
    BodyKind kind = BodyKind::Solid;
};

bool isSelectedBody(int bodyId, const std::vector<int>& selectedBodyIds)
{
    if (selectedBodyIds.empty()) return true;
    return std::find(selectedBodyIds.begin(), selectedBodyIds.end(), bodyId) != selectedBodyIds.end();
}

bool normalizeAndValidateStepUnit(const QString& unit, QByteArray& out)
{
    const QString trimmed = unit.trimmed().toUpper();
    if (trimmed.isEmpty()) {
        out = QByteArrayLiteral("MM");
        return true;
    }
    static constexpr const char* kAllowedUnits[] = {
        "MM", "M", "IN", "INCH", "CM", "FT", "MI", "UM"
    };
    for (const char* allowed : kAllowedUnits) {
        if (trimmed == QLatin1String(allowed)) {
            out = trimmed.toLatin1();
            return true;
        }
    }
    return false;
}

struct ScopedStepUnitGuard {
    QByteArray previous;
    bool valid = false;
    ScopedStepUnitGuard()
    {
        if (const char* cur = Interface_Static::CVal("write.step.unit"); cur && cur[0] != '\0') {
            previous = QByteArray(cur);
            valid = true;
        }
    }
    ~ScopedStepUnitGuard()
    {
        if (valid) {
            Interface_Static::SetCVal("write.step.unit", previous.constData());
        }
    }
    ScopedStepUnitGuard(const ScopedStepUnitGuard&) = delete;
    ScopedStepUnitGuard& operator=(const ScopedStepUnitGuard&) = delete;
    ScopedStepUnitGuard(ScopedStepUnitGuard&&) = delete;
    ScopedStepUnitGuard& operator=(ScopedStepUnitGuard&&) = delete;
};

bool replaceFileAtomically(const QString& tmpPath, const QString& destPath, QString& errOut)
{
    std::error_code ec;
#ifdef _WIN32
    const std::filesystem::path src(tmpPath.toStdWString());
    const std::filesystem::path dst(destPath.toStdWString());
#else
    const std::filesystem::path src(QFile::encodeName(tmpPath).constData());
    const std::filesystem::path dst(QFile::encodeName(destPath).constData());
#endif
    std::filesystem::rename(src, dst, ec);
    if (ec) {
        errOut = QString::fromLocal8Bit(ec.message().c_str());
        return false;
    }
    return true;
}

std::vector<NamedStepShape> collectDocumentShapes(const PartDocument& doc,
                                                  const StepExportOptions& opts,
                                                  int& outSkippedShellCount)
{
    outSkippedShellCount = 0;
    const std::vector<SolidBodyRecord> candidates = opts.activeBodiesOnly
        ? doc.bodyRegistry().activeBodies()
        : doc.bodyRegistry().allBodies();

    std::vector<NamedStepShape> out;
    out.reserve(candidates.size());
    for (const auto& body : candidates) {
        if (!isSelectedBody(body.bodyId, opts.selectedBodyIds)) continue;
        if (body.kind == BodyKind::SurfaceShell && !opts.allowSurfaceShells) {
            ++outSkippedShellCount;
            continue;
        }
        out.push_back({body.shape, body.name, body.kind});
    }
    return out;
}

bool transferShapesToWriter(STEPControl_Writer& writer,
                            const std::vector<NamedStepShape>& items,
                            const StepExportOptions& opts,
                            StepExportResult& result)
{
    for (const NamedStepShape& item : items) {
        if (item.shape.IsNull()) {
            if (opts.validateBRep) {
                result.errorMessage = QStringLiteral("Solid body '%1' has null geometry.").arg(item.name);
                return false;
            }
            continue;
        }

        TopExp_Explorer solidExp(item.shape, TopAbs_SOLID);
        const bool hasSolid = (solidExp.More() == Standard_True);
        TopExp_Explorer shellExp(item.shape, TopAbs_SHELL);
        const bool hasShell = (shellExp.More() == Standard_True);
        const bool isShellOnly = (item.kind == BodyKind::SurfaceShell) || (!hasSolid && hasShell);

        if (isShellOnly && !opts.allowSurfaceShells) {
            result.errorCode = QStringLiteral("ERR_STEP_SHELL_BLOCKED_SOLID_ONLY");
            result.errorMessage = QStringLiteral("ERR_STEP_SHELL_BLOCKED_SOLID_ONLY: Body '%1' is an open SurfaceShell.").arg(item.name);
            return false;
        }

        if (opts.validateBRep) {
            if (!hasSolid && !(opts.allowSurfaceShells && hasShell)) {
                result.errorMessage = QStringLiteral("Body '%1' contains no valid B-Rep solid or shell.").arg(item.name);
                return false;
            }
            if (!BRepCheck_Analyzer(item.shape).IsValid()) {
                result.errorMessage = QStringLiteral("Body '%1' failed B-Rep validity check.").arg(item.name);
                return false;
            }
        }

        double bodyVol = 0.0;
        if (!isShellOnly) {
            GProp_GProps props;
            const Standard_Real gkErr = BRepGProp::VolumePropertiesGK(
                item.shape, props, 1e-4, Standard_False, Standard_False, Standard_False, Standard_False);
            if (gkErr < 0.0 || !std::isfinite(props.Mass())) {
                props = GProp_GProps();
                BRepGProp::VolumeProperties(item.shape, props);
            }
            bodyVol = props.Mass();
            if (opts.validateBRep && (!std::isfinite(bodyVol) || bodyVol <= 1e-9)) {
                result.errorMessage = QStringLiteral("Body '%1' has non-positive or degenerate volume.").arg(item.name);
                return false;
            }
        }

        if (writer.Transfer(item.shape, STEPControl_AsIs) != IFSelect_RetDone) {
            result.errorMessage = QStringLiteral("OCCT STEP transfer failed for body '%1'.").arg(item.name);
            return false;
        }

        if (isShellOnly) {
            ++result.exportedShellCount;
        } else if (std::isfinite(bodyVol) && bodyVol > 0.0) {
            result.totalVolumeMm3 += bodyVol;
        }
        ++result.exportedBodyCount;
    }

    if (result.exportedBodyCount == 0) {
        result.errorMessage = QStringLiteral("No valid solid bodies were transferred to STEP.");
        return false;
    }
    if (result.exportedShellCount > 0) {
        result.warningCode = QStringLiteral("WARN_STEP_CONTAINS_SURFACE_SHELL");
    }
    return true;
}

StepExportResult exportNamedShapesToBytesImpl(const std::vector<NamedStepShape>& items,
                                              const StepExportOptions& opts,
                                              const QString& emptyErr,
                                              QByteArray* outStepBytes)
{
    StepExportResult result;
    if (outStepBytes) outStepBytes->clear();
    auto fail = [&](const QString& msg) -> StepExportResult {
        result.ok = false;
        result.exportedBodyCount = 0;
        result.exportedShellCount = 0;
        result.totalVolumeMm3 = 0.0;
        result.stepBytes.clear();
        result.warningCode.clear();
        result.errorMessage = msg;
        return result;
    };

    QByteArray stepUnit;
    if (!normalizeAndValidateStepUnit(opts.unit, stepUnit)) {
        return fail(QStringLiteral("Unsupported STEP unit '%1'.").arg(opts.unit.trimmed()));
    }
    if (items.empty()) {
        return fail(emptyErr);
    }

    try {
        std::lock_guard<std::mutex> stepStaticLock(occtStepInterfaceStaticMutex());
        STEPControl_Controller::Init();
        ScopedStepUnitGuard restoreUnit;
        if (!Interface_Static::SetCVal("write.step.unit", stepUnit.constData())) {
            return fail(QStringLiteral("Unsupported STEP unit '%1'.").arg(QString::fromLatin1(stepUnit)));
        }

        STEPControl_Writer writer;
        if (!transferShapesToWriter(writer, items, opts, result)) {
            return fail(result.errorMessage);
        }

        std::ostringstream oss(std::ios::out | std::ios::binary);
        if (writer.WriteStream(oss) != IFSelect_RetDone) {
            return fail(QStringLiteral("Failed to write STEP stream in memory."));
        }
        const std::string raw = oss.str();
        if (raw.empty()) {
            return fail(QStringLiteral("STEP in-memory stream produced 0 bytes."));
        }
        result.stepBytes = QByteArray(raw.data(), static_cast<qsizetype>(raw.size()));
        if (outStepBytes) *outStepBytes = result.stepBytes;
        result.ok = true;
        return result;
    } catch (const Standard_Failure& ex) {
        return fail(QStringLiteral("OCCT STEP export error: %1")
            .arg(QString::fromLatin1(ex.GetMessageString())));
    } catch (const std::exception& ex) {
        return fail(QStringLiteral("STEP export error: %1")
            .arg(QString::fromUtf8(ex.what())));
    }
}

StepExportResult exportNamedShapesToFileImpl(
    const std::vector<NamedStepShape>& items,
    const QString& path,
    const StepExportOptions& opts,
    const QString& emptyErr)
{
    StepExportResult result;
    auto fail = [&](const QString& msg) -> StepExportResult {
        result.ok = false;
        result.exportedBodyCount = 0;
        result.exportedShellCount = 0;
        result.totalVolumeMm3 = 0.0;
        result.warningCode.clear();
        result.errorMessage = msg;
        return result;
    };

    const QString trimmedPath = path.trimmed();
    if (trimmedPath.isEmpty()) {
        return fail(QStringLiteral("STEP output path is empty."));
    }
    if (QFileInfo(trimmedPath).isDir()) {
        return fail(QStringLiteral("STEP output path refers to a directory: '%1'.").arg(trimmedPath));
    }

    QByteArray stepUnit;
    if (!normalizeAndValidateStepUnit(opts.unit, stepUnit)) {
        return fail(QStringLiteral("Unsupported STEP unit '%1'.").arg(opts.unit.trimmed()));
    }
    if (items.empty()) {
        return fail(emptyErr);
    }

    const QString tmpPath = trimmedPath + QStringLiteral(".tmp");
    try {
        std::lock_guard<std::mutex> stepStaticLock(occtStepInterfaceStaticMutex());
        STEPControl_Controller::Init();
        ScopedStepUnitGuard restoreUnit;
        if (!Interface_Static::SetCVal("write.step.unit", stepUnit.constData())) {
            return fail(QStringLiteral("Unsupported STEP unit '%1'.").arg(QString::fromLatin1(stepUnit)));
        }

        STEPControl_Writer writer;
        if (!transferShapesToWriter(writer, items, opts, result)) {
            return fail(result.errorMessage);
        }

        if (QFile::exists(tmpPath)) {
            QFile::remove(tmpPath);
        }
        const QByteArray encodedTmp = QFile::encodeName(tmpPath);
        if (writer.Write(encodedTmp.constData()) != IFSelect_RetDone || !QFileInfo::exists(tmpPath)) {
            QFile::remove(tmpPath);
            return fail(QStringLiteral("Failed to write STEP file '%1'.").arg(trimmedPath));
        }

        QString renameErr;
        if (!replaceFileAtomically(tmpPath, trimmedPath, renameErr)) {
            QFile::remove(tmpPath);
            return fail(QStringLiteral("Failed to commit STEP file '%1': %2").arg(trimmedPath, renameErr));
        }

        result.ok = true;
        return result;
    } catch (const Standard_Failure& ex) {
        QFile::remove(tmpPath);
        return fail(QStringLiteral("OCCT STEP export error: %1")
            .arg(QString::fromLatin1(ex.GetMessageString())));
    } catch (const std::exception& ex) {
        QFile::remove(tmpPath);
        return fail(QStringLiteral("STEP export error: %1")
            .arg(QString::fromUtf8(ex.what())));
    }
}

} // namespace

StepExportResult StepPartExporter::exportDocument(
    const PartDocument& doc,
    const QString& path,
    const StepExportOptions& opts)
{
    int skippedShells = 0;
    const std::vector<NamedStepShape> selected = collectDocumentShapes(doc, opts, skippedShells);
    if (selected.empty() && skippedShells > 0 && !opts.allowSurfaceShells) {
        StepExportResult blocked;
        blocked.ok = false;
        blocked.errorCode = QStringLiteral("ERR_STEP_SHELL_BLOCKED_SOLID_ONLY");
        blocked.errorMessage = QStringLiteral("ERR_STEP_SHELL_BLOCKED_SOLID_ONLY: Only SurfaceShell bodies exist while Solid-only STEP export is active.");
        return blocked;
    }
    const QString emptyErr = opts.selectedBodyIds.empty()
        ? QStringLiteral("No active solid bodies available for STEP export.")
        : QStringLiteral("None of the requested solid body IDs are available for STEP export.");
    return exportNamedShapesToFileImpl(selected, path, opts, emptyErr);
}

StepExportResult StepPartExporter::exportShapes(
    const std::vector<TopoDS_Shape>& shapes,
    const QString& path,
    const StepExportOptions& opts)
{
    std::vector<NamedStepShape> items;
    items.reserve(shapes.size());
    for (std::size_t i = 0; i < shapes.size(); ++i) {
        items.push_back({shapes[i], QStringLiteral("Shape #%1").arg(static_cast<int>(i + 1)), BodyKind::Solid});
    }
    return exportNamedShapesToFileImpl(
        items, path, opts, QStringLiteral("No shapes available for STEP export."));
}

StepExportResult StepPartExporter::exportDocumentToBytes(
    const PartDocument& doc,
    const StepExportOptions& opts,
    QByteArray* outStepBytes)
{
    int skippedShells = 0;
    const std::vector<NamedStepShape> selected = collectDocumentShapes(doc, opts, skippedShells);
    if (selected.empty() && skippedShells > 0 && !opts.allowSurfaceShells) {
        if (outStepBytes) outStepBytes->clear();
        StepExportResult blocked;
        blocked.ok = false;
        blocked.errorCode = QStringLiteral("ERR_STEP_SHELL_BLOCKED_SOLID_ONLY");
        blocked.errorMessage = QStringLiteral("ERR_STEP_SHELL_BLOCKED_SOLID_ONLY: Only SurfaceShell bodies exist while Solid-only STEP export is active.");
        return blocked;
    }
    const QString emptyErr = opts.selectedBodyIds.empty()
        ? QStringLiteral("No active solid bodies available for STEP export.")
        : QStringLiteral("None of the requested solid body IDs are available for STEP export.");
    return exportNamedShapesToBytesImpl(selected, opts, emptyErr, outStepBytes);
}

StepExportResult StepPartExporter::exportShapesToBytes(
    const std::vector<TopoDS_Shape>& shapes,
    const StepExportOptions& opts,
    QByteArray* outStepBytes)
{
    std::vector<NamedStepShape> items;
    items.reserve(shapes.size());
    for (std::size_t i = 0; i < shapes.size(); ++i) {
        items.push_back({shapes[i], QStringLiteral("Shape #%1").arg(static_cast<int>(i + 1)), BodyKind::Solid});
    }
    return exportNamedShapesToBytesImpl(
        items, opts, QStringLiteral("No shapes available for STEP export."), outStepBytes);
}

} // namespace TubeCAD::Model
