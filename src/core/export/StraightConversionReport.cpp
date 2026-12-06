#include "StraightConversionReport.h"

#include "StraightTubeStepWriter.h"
#include <core/import/step/StepUnitNormalizer.h>

#include <BRepAdaptor_Surface.hxx>
#include <BRepCheck_Analyzer.hxx>
#include <QJsonArray>
#include <QJsonObject>
#include <TopExp_Explorer.hxx>
#include <TopoDS.hxx>

#include <cmath>
#include <limits>

namespace TubeCAD::Export {
namespace {

double largestCylinderRadius(const TopoDS_Shape& shape) {
    double radius = 0.0;
    for (TopExp_Explorer explorer(shape, TopAbs_FACE);
         explorer.More(); explorer.Next()) {
        BRepAdaptor_Surface surface(TopoDS::Face(explorer.Current()));
        if (surface.GetType() == GeomAbs_Cylinder) {
            radius = std::max(radius, surface.Cylinder().Radius());
        }
    }
    return radius;
}

} // namespace

ReImportCheck StraightConversionReport::writeAndVerify(
    const StraightSurfaceOutput& output,
    const QString& stepPath,
    const StepWriteSettings& settings,
    const TubeCAD::Tube::ToleranceProfile& tol) const {
    ReImportCheck check;
    if (!output.laserExportEligible) {
        check.warnings << QStringLiteral(
            "STEP output was not written because laserExportEligible=false.");
        return check;
    }
    check.attempted = true;
    QStringList writeWarnings;
    if (!StraightTubeStepWriter().writeStep(
            output.shape, {}, stepPath, false, settings, writeWarnings)) {
        check.warnings.append(writeWarnings);
        check.warnings << QStringLiteral("Straight STEP write failed.");
        return check;
    }
    check.warnings.append(writeWarnings);

    const TubeCAD::Import::StepLoadResult loaded =
        TubeCAD::Import::StepUnitNormalizer().load(stepPath);
    if (!loaded.success) {
        check.warnings << loaded.errorMessage;
        return check;
    }
    const double importedRadius = largestCylinderRadius(loaded.shape);
    check.radiusDeviationMm = std::abs(importedRadius - output.radiusMm);
    if (check.radiusDeviationMm > tol.boundaryDeviationMm) {
        check.warnings << QStringLiteral("Re-imported OD radius exceeds tolerance.");
        return check;
    }
    check.succeeded = BRepCheck_Analyzer(loaded.shape).IsValid();
    if (!check.succeeded) {
        check.warnings << QStringLiteral("Re-imported STEP shape is not valid.");
    }
    return check;
}

QJsonObject StraightConversionReport::buildReport(
    const StraightSurfaceOutput& output,
    const ReImportCheck& check,
    const StepWriteSettings& settings,
    const TubeCAD::Tube::ToleranceProfile& tol) const {
    QJsonObject shape;
    shape.insert(QStringLiteral("present"), !output.shape.IsNull());
    shape.insert(QStringLiteral("valid"), output.valid);
    shape.insert(QStringLiteral("analytic"), output.analytic);
    shape.insert(QStringLiteral("complete"), output.complete);

    QJsonObject validation;
    validation.insert(QStringLiteral("attempted"), check.attempted);
    validation.insert(QStringLiteral("succeeded"), check.succeeded);
    validation.insert(QStringLiteral("radiusDeviationMm"), check.radiusDeviationMm);
    validation.insert(QStringLiteral("maxBoundaryDeviationMm"), check.maxBoundaryDeviationMm);

    QJsonObject report;
    report.insert(QStringLiteral("outputShape"), shape);
    report.insert(QStringLiteral("laserExportEligible"), output.laserExportEligible);
    report.insert(QStringLiteral("validation"), validation);
    report.insert(QStringLiteral("toleranceProfile"), tol.toJson());
    report.insert(QStringLiteral("stepWriteSettings"), settings.toJson());
    report.insert(QStringLiteral("nominalOnly"), true);
    report.insert(QStringLiteral("compensationApplied"), false);
    report.insert(QStringLiteral("warnings"),
                  QJsonArray::fromStringList(output.warnings + check.warnings));
    return report;
}

} // namespace TubeCAD::Export
