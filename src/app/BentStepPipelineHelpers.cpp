/**
 * @file BentStepPipelineHelpers.cpp
 * @brief Implementation of bent-STEP analysis, conversion, and STEP-only debug helpers
 */

#include "BentStepPipelineHelpers.h"

#include "core/export/StraightSurfaceGate.h"
#include "core/import/step/OdBoundaryExtractor.h"
#include "core/import/step/StepBendRecognizer.h"
#include "core/import/step/StepTubeSegmentGraph.h"
#include "core/tube/TubeDatumResolver.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTextStream>

namespace TubeCAD::App::Detail {

namespace {

QJsonObject countStepEntities(const QString& stepPath)
{
    QJsonObject counts;
    QFile file(stepPath);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        return counts;
    }

    int cylindricalSurfaceCount = 0;
    int advancedFaceCount = 0;
    int bsplineCount = 0;
    int cartesianPointCount = 0;
    QTextStream stream(&file);
    while (!stream.atEnd()) {
        const QString line = stream.readLine();
        if (line.contains(QStringLiteral("CYLINDRICAL_SURFACE"))) ++cylindricalSurfaceCount;
        if (line.contains(QStringLiteral("ADVANCED_FACE"))) ++advancedFaceCount;
        if (line.contains(QStringLiteral("B_SPLINE"))) ++bsplineCount;
        if (line.contains(QStringLiteral("CARTESIAN_POINT"))) ++cartesianPointCount;
    }
    counts.insert(QStringLiteral("CYLINDRICAL_SURFACE"), cylindricalSurfaceCount);
    counts.insert(QStringLiteral("ADVANCED_FACE"), advancedFaceCount);
    counts.insert(QStringLiteral("B_SPLINE"), bsplineCount);
    counts.insert(QStringLiteral("CARTESIAN_POINT"), cartesianPointCount);
    return counts;
}

struct BentRecognitionChain {
    bool ok = false;
    ConversionStatus failureOutcome = ConversionStatus::Unsupported;
    QString message;
    QStringList warnings;
    TubeCAD::Import::TubeRecognitionResult recognition;
    TubeCAD::Import::SegmentChainResult chain;
    TubeCAD::Tube::DatumResult datumResult;
};

BentRecognitionChain recognizeBentTubeChain(const TopoDS_Shape& shape,
                                            const TubeCAD::Tube::ToleranceProfile& tol)
{
    BentRecognitionChain base;
    base.recognition = TubeCAD::Import::StepBendRecognizer().recognize(shape, tol);
    base.warnings += base.recognition.warnings;
    if (!base.recognition.success) {
        base.failureOutcome = ConversionStatus::Unsupported;
        base.message = base.recognition.errorMessage;
        return base;
    }

    base.chain = TubeCAD::Import::StepTubeSegmentGraph().build(base.recognition, tol);
    base.warnings += base.chain.warnings;
    if (!base.chain.success) {
        base.failureOutcome = base.chain.ambiguous ? ConversionStatus::Ambiguous
                                                   : ConversionStatus::Unsupported;
        base.message = base.chain.errorMessage;
        return base;
    }

    base.datumResult = TubeCAD::Tube::TubeDatumResolver().resolve(
        base.chain.orderedSegments, base.recognition.outerRadiusMm);
    base.warnings += base.datumResult.warnings;
    if (!base.datumResult.success) {
        base.failureOutcome = ConversionStatus::Unsupported;
        base.message = base.datumResult.errorMessage;
        return base;
    }

    base.ok = true;
    return base;
}

} // namespace

QDir findProjectRootForDebugOutput()
{
    const QStringList starts = {QDir::currentPath(), QCoreApplication::applicationDirPath()};
    for (const QString& start : starts) {
        QDir dir(start);
        for (int depth = 0; depth < 8; ++depth) {
            if (QFileInfo::exists(dir.filePath(QStringLiteral("CMakeLists.txt"))) &&
                QFileInfo::exists(dir.filePath(QStringLiteral("src")))) {
                return dir;
            }
            if (!dir.cdUp()) {
                break;
            }
        }
    }
    return QDir(QDir::currentPath());
}

void writeStepOnlyUiDebugFiles(const QString& debugFolder,
                               const QString& originalInputPath,
                               const QString& packageInputPath,
                               const TubeCAD::Import::StepOnlyUnfoldResult& result)
{
    QJsonObject summary = result.toJson();
    summary.insert(QStringLiteral("createdAt"), QDateTime::currentDateTime().toString(Qt::ISODate));
    summary.insert(QStringLiteral("debugFolder"), debugFolder);
    summary.insert(QStringLiteral("originalInputStepPath"), originalInputPath);
    summary.insert(QStringLiteral("packageInputStepPath"), packageInputPath);
    summary.insert(QStringLiteral("inputStepBytes"), QFileInfo(packageInputPath).size());
    summary.insert(QStringLiteral("outputStepBytes"), QFileInfo(result.outputStepPath).size());
    summary.insert(QStringLiteral("outputReportBytes"), QFileInfo(result.outputReportPath).size());
    summary.insert(QStringLiteral("outputStepEntityCounts"), countStepEntities(result.outputStepPath));

    QFile summaryFile(QDir(debugFolder).filePath(QStringLiteral("run_summary.json")));
    if (summaryFile.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        summaryFile.write(QJsonDocument(summary).toJson(QJsonDocument::Indented));
    }

    QFile logFile(QDir(debugFolder).filePath(QStringLiteral("run.log")));
    if (logFile.open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text)) {
        QTextStream log(&logFile);
        log << "TubeCAD STEP-only UI conversion\n"
            << "createdAt=" << summary.value(QStringLiteral("createdAt")).toString() << "\n"
            << "debugFolder=" << debugFolder << "\n"
            << "originalInputStepPath=" << originalInputPath << "\n"
            << "packageInputStepPath=" << packageInputPath << "\n"
            << "success=" << (result.success ? "true" : "false") << "\n"
            << "errorMessage=" << result.errorMessage << "\n"
            << "outputStepPath=" << result.outputStepPath << "\n"
            << "outputReportPath=" << result.outputReportPath << "\n"
            << "odFaceCount=" << result.analysisReport.odFaceCount << "\n"
            << "trimLoopCount=" << result.analysisReport.trimLoopCount << "\n"
            << "camSafe=" << (result.camSafe ? "true" : "false") << "\n"
            << "camSafeFaceCount=" << result.camSafeFaceCount << "\n"
            << "camSafeCylindricalSurfaceCount=" << result.camSafeCylindricalSurfaceCount << "\n";
        if (!result.warnings.isEmpty()) {
            log << "warnings:\n" << result.warnings.join(QStringLiteral("\n")) << "\n";
        }
    }
}

BentStepAnalysis analyzeBentStep(const TopoDS_Shape& shape,
                                 const TubeCAD::Tube::ToleranceProfile& tol)
{
    BentStepAnalysis analysis;
    const auto base = recognizeBentTubeChain(shape, tol);
    analysis.warnings = base.warnings;
    if (!base.ok) {
        analysis.outcome = base.failureOutcome;
        analysis.message = base.message;
        return analysis;
    }

    analysis.outcome = ConversionStatus::NeedsDatumConfirmation;
    analysis.outerRadiusMm = base.recognition.outerRadiusMm;
    analysis.totalLengthMm = base.chain.totalLengthMm;
    analysis.segments = base.chain.orderedSegments;
    analysis.datum = base.datumResult.datum;
    return analysis;
}

BentStepConversion convertBentStep(const TopoDS_Shape& shape,
                                   const TubeCAD::Tube::ToleranceProfile& tol,
                                   bool datumConfirmed)
{
    BentStepConversion conversion;
    const auto base = recognizeBentTubeChain(shape, tol);
    conversion.warnings = base.warnings;
    if (!base.ok) {
        conversion.outcome = base.failureOutcome;
        conversion.message = base.message;
        return conversion;
    }

    const auto boundaries = TubeCAD::Import::OdBoundaryExtractor().extract(
        base.recognition, base.chain.orderedSegments, tol);
    conversion.warnings += boundaries.warnings;
    if (!boundaries.success) {
        conversion.outcome = boundaries.ambiguous ? ConversionStatus::Ambiguous
                                                  : ConversionStatus::Incomplete;
        conversion.message = boundaries.errorMessage;
        return conversion;
    }

    conversion.segments = base.chain.orderedSegments;
    conversion.datum = base.datumResult.datum;
    conversion.ybc = TubeCAD::Tube::YbcCalculator().calculate(conversion.segments, conversion.datum);
    conversion.mapping = TubeCAD::Import::OdBoundaryMapper().map(
        boundaries, base.chain.orderedSegments, base.datumResult.datum,
        base.recognition.outerRadiusMm, tol);
    conversion.warnings += conversion.mapping.warnings;
    conversion.output = TubeCAD::Export::StraightSurfaceService().build(
        conversion.mapping, base.datumResult.datum, base.recognition.outerRadiusMm, tol);

    TubeCAD::Export::GateInput gateInput;
    gateInput.datumConfirmedByUser = datumConfirmed;
    gateInput.unresolvedEdgeCount = boundaries.unresolvedEdgeCount;
    gateInput.boundariesAmbiguous = boundaries.ambiguous;
    TubeCAD::Export::StraightSurfaceGate().apply(conversion.output, gateInput);
    conversion.warnings += conversion.output.warnings;
    conversion.outcome = conversion.output.laserExportEligible
        ? ConversionStatus::ConvertedComplete
        : (conversion.output.complete ? ConversionStatus::ConvertedWithWarnings
                                      : ConversionStatus::Incomplete);
    return conversion;
}

QString conversionStatusName(ConversionStatus status)
{
    switch (status) {
    case ConversionStatus::NeedsDatumConfirmation: return QStringLiteral("NeedsDatumConfirmation");
    case ConversionStatus::Unsupported: return QStringLiteral("Unsupported");
    case ConversionStatus::Ambiguous: return QStringLiteral("Ambiguous");
    case ConversionStatus::Failed: return QStringLiteral("Failed");
    default: return QStringLiteral("Other");
    }
}

} // namespace TubeCAD::App::Detail
