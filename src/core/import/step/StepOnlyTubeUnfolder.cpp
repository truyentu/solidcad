#include "StepOnlyTubeUnfolder.h"

#include <core/export/OuterSurfaceCamSafeCylinderBuilder.h>
#include <core/export/StraightTubeStepWriter.h>

#include <BRepAdaptor_Curve.hxx>
#include <BRepAlgoAPI_Fuse.hxx>
#include <BRepBuilderAPI_MakeFace.hxx>
#include <BRepBuilderAPI_MakePolygon.hxx>
#include <BRepTools.hxx>
#include <TopAbs_ShapeEnum.hxx>
#include <TopExp_Explorer.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Edge.hxx>
#include <TopoDS_Face.hxx>
#include <TopoDS_Wire.hxx>
#include <gp_Pnt.hxx>

#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QPainterPath>
#include <QPointF>
#include <QPolygonF>

#include <algorithm>
#include <cmath>
#include <vector>

namespace TubeCAD::Import {
namespace {

QJsonArray stringListToJson(const QStringList& values) {
    QJsonArray array;
    for (const QString& value : values) {
        array.append(value);
    }
    return array;
}

TubeCAD::Export::OuterSurfaceLaserPathStats toLaserPath(const StepTrimLoopPath& trim,
                                                        double developedLengthMm) {
    TubeCAD::Export::OuterSurfaceLaserPathStats path;
    path.id = trim.id;
    path.sourcePointCount = static_cast<int>(trim.materialPoints.size());
    path.sampledPointCount = static_cast<int>(trim.materialPoints.size());
    path.usesOuterSurfaceOnly = true;
    path.isClosed = trim.closed;
    path.developedLengthMm = developedLengthMm;
    path.developedPoints = trim.materialPoints;
    if (!trim.materialPoints.empty()) {
        path.sMinMm = trim.materialPoints.front().sMm;
        path.sMaxMm = trim.materialPoints.front().sMm;
        path.thetaMinRad = trim.materialPoints.front().thetaRad;
        path.thetaMaxRad = trim.materialPoints.front().thetaRad;
        for (const TubeCAD::Export::MaterialPoint& point : trim.materialPoints) {
            path.sMinMm = std::min(path.sMinMm, point.sMm);
            path.sMaxMm = std::max(path.sMaxMm, point.sMm);
            path.thetaMinRad = std::min(path.thetaMinRad, point.thetaRad);
            path.thetaMaxRad = std::max(path.thetaMaxRad, point.thetaRad);
        }
    }
    return path;
}

TopoDS_Shape makeMaterialFace(const TubeCAD::Export::OuterSurfaceLaserPathStats& path,
                              double radiusMm) {
    if (path.developedPoints.size() < 4 || radiusMm <= 0.0) {
        return TopoDS_Shape();
    }

    BRepBuilderAPI_MakePolygon polygon;
    for (const TubeCAD::Export::MaterialPoint& point : path.developedPoints) {
        if (!std::isfinite(point.thetaRad) || !std::isfinite(point.sMm)) {
            continue;
        }
        const gp_Pnt p(point.thetaRad * radiusMm, point.sMm, 0.0);
        polygon.Add(p);
    }
    polygon.Close();
    if (!polygon.IsDone()) {
        return TopoDS_Shape();
    }

    BRepBuilderAPI_MakeFace faceMaker(polygon.Wire());
    return faceMaker.IsDone() ? TopoDS_Shape(faceMaker.Face()) : TopoDS_Shape();
}

std::vector<TubeCAD::Export::MaterialPoint> sampleMaterialWire(const TopoDS_Wire& wire,
                                                               double radiusMm) {
    std::vector<TubeCAD::Export::MaterialPoint> points;
    if (wire.IsNull() || radiusMm <= 0.0) {
        return points;
    }

    for (TopExp_Explorer edgeEx(wire, TopAbs_EDGE); edgeEx.More(); edgeEx.Next()) {
        const TopoDS_Edge edge = TopoDS::Edge(edgeEx.Current());
        BRepAdaptor_Curve curve(edge);
        const double first = curve.FirstParameter();
        const double last = curve.LastParameter();
        const int sampleCount = std::max(2, curve.GetType() == GeomAbs_Line ? 2 : 16);
        for (int i = 0; i < sampleCount; ++i) {
            if (!points.empty() && i == 0) {
                continue;
            }
            const double t = first + (last - first) * static_cast<double>(i) / static_cast<double>(sampleCount - 1);
            const gp_Pnt p = curve.Value(t);
            TubeCAD::Export::MaterialPoint material;
            material.thetaRad = p.X() / radiusMm;
            material.sMm = p.Y();
            material.radiusMm = radiusMm;
            if (!points.empty() &&
                std::abs(points.back().thetaRad - material.thetaRad) <= 1.0e-8 &&
                std::abs(points.back().sMm - material.sMm) <= 1.0e-8) {
                continue;
            }
            points.push_back(material);
        }
    }

    if (points.size() >= 2 &&
        (std::abs(points.front().thetaRad - points.back().thetaRad) > 1.0e-8 ||
         std::abs(points.front().sMm - points.back().sMm) > 1.0e-8)) {
        points.push_back(points.front());
    }
    return points;
}

TubeCAD::Export::OuterSurfaceLaserPathStats makeUnionLaserPath(
    const QString& id,
    const std::vector<TubeCAD::Export::MaterialPoint>& materialPoints,
    double developedLengthMm) {
    TubeCAD::Export::OuterSurfaceLaserPathStats path;
    path.id = id;
    path.sourcePointCount = static_cast<int>(materialPoints.size());
    path.sampledPointCount = static_cast<int>(materialPoints.size());
    path.usesOuterSurfaceOnly = true;
    path.isClosed = materialPoints.size() >= 4;
    path.developedLengthMm = developedLengthMm;
    path.developedPoints = materialPoints;
    if (!materialPoints.empty()) {
        path.sMinMm = materialPoints.front().sMm;
        path.sMaxMm = materialPoints.front().sMm;
        path.thetaMinRad = materialPoints.front().thetaRad;
        path.thetaMaxRad = materialPoints.front().thetaRad;
        for (const TubeCAD::Export::MaterialPoint& point : materialPoints) {
            path.sMinMm = std::min(path.sMinMm, point.sMm);
            path.sMaxMm = std::max(path.sMaxMm, point.sMm);
            path.thetaMinRad = std::min(path.thetaMinRad, point.thetaRad);
            path.thetaMaxRad = std::max(path.thetaMaxRad, point.thetaRad);
        }
    }
    return path;
}

std::vector<TubeCAD::Export::OuterSurfaceLaserPathStats> mergeSideNotchesInMaterialDomain(
    const std::vector<TubeCAD::Export::OuterSurfaceLaserPathStats>& sideNotches,
    double radiusMm,
    double developedLengthMm,
    QStringList& warnings) {
    if (sideNotches.size() < 2 || radiusMm <= 0.0) {
        return sideNotches;
    }

    QPainterPath unionPath;
    unionPath.setFillRule(Qt::WindingFill);
    int sourcePathCount = 0;
    for (const TubeCAD::Export::OuterSurfaceLaserPathStats& sideNotch : sideNotches) {
        if (sideNotch.developedPoints.size() < 4) {
            continue;
        }
        QPolygonF polygon;
        polygon.reserve(static_cast<int>(sideNotch.developedPoints.size()));
        for (const TubeCAD::Export::MaterialPoint& point : sideNotch.developedPoints) {
            if (!std::isfinite(point.thetaRad) || !std::isfinite(point.sMm)) {
                continue;
            }
            polygon << QPointF(point.thetaRad * radiusMm, point.sMm);
        }
        if (polygon.size() < 4) {
            continue;
        }
        QPainterPath path;
        path.setFillRule(Qt::WindingFill);
        path.addPolygon(polygon);
        path.closeSubpath();
        unionPath = sourcePathCount == 0 ? path : unionPath.united(path);
        ++sourcePathCount;
    }

    if (sourcePathCount < 2 || unionPath.isEmpty()) {
        return sideNotches;
    }

    const QPainterPath simplified = unionPath.simplified();
    const QList<QPolygonF> polygons = simplified.toSubpathPolygons();
    std::vector<TubeCAD::Export::OuterSurfaceLaserPathStats> merged;
    int unionIndex = 0;
    for (const QPolygonF& polygon : polygons) {
        std::vector<TubeCAD::Export::MaterialPoint> materialPoints;
        materialPoints.reserve(static_cast<size_t>(polygon.size() + 1));
        double signedArea = 0.0;
        for (int i = 0; i < polygon.size(); ++i) {
            const QPointF& a = polygon.at(i);
            const QPointF& b = polygon.at((i + 1) % polygon.size());
            signedArea += a.x() * b.y() - b.x() * a.y();
        }
        if (std::abs(signedArea) <= 1.0e-6) {
            continue;
        }
        for (const QPointF& point : polygon) {
            TubeCAD::Export::MaterialPoint material;
            material.thetaRad = point.x() / radiusMm;
            material.sMm = point.y();
            material.radiusMm = radiusMm;
            if (!materialPoints.empty() &&
                std::abs(materialPoints.back().thetaRad - material.thetaRad) <= 1.0e-8 &&
                std::abs(materialPoints.back().sMm - material.sMm) <= 1.0e-8) {
                continue;
            }
            materialPoints.push_back(material);
        }
        if (materialPoints.size() >= 2 &&
            (std::abs(materialPoints.front().thetaRad - materialPoints.back().thetaRad) > 1.0e-8 ||
             std::abs(materialPoints.front().sMm - materialPoints.back().sMm) > 1.0e-8)) {
            materialPoints.push_back(materialPoints.front());
        }
        if (materialPoints.size() < 4) {
            continue;
        }
        ++unionIndex;
        merged.push_back(makeUnionLaserPath(
            QStringLiteral("step_material_union_%1").arg(unionIndex),
            materialPoints,
            developedLengthMm));
    }

    if (merged.empty()) {
        warnings << QStringLiteral("STEP-only material-domain union produced no faces; using original side notch loops.");
        return sideNotches;
    }
    if (merged.size() != sideNotches.size()) {
        warnings << QStringLiteral("STEP-only material-domain union merged %1 trim loops into %2 non-overlapping side-hole loop(s).")
                        .arg(sideNotches.size())
                        .arg(merged.size());
    }
    return merged;
}

QJsonArray sideHoleDiagnosticsToJson(
    const std::vector<TubeCAD::Export::OuterSurfaceCamSafeHoleDiagnostic>& diagnostics) {
    QJsonArray array;
    for (const TubeCAD::Export::OuterSurfaceCamSafeHoleDiagnostic& diagnostic : diagnostics) {
        QJsonObject object;
        object.insert(QStringLiteral("id"), diagnostic.id);
        object.insert(QStringLiteral("pointCount"), diagnostic.pointCount);
        object.insert(QStringLiteral("seamCrossing"), diagnostic.seamCrossing);
        object.insert(QStringLiteral("accepted"), diagnostic.accepted);
        object.insert(QStringLiteral("reason"), diagnostic.reason);
        array.append(object);
    }
    return array;
}

} // namespace

QJsonObject StepOnlyUnfoldResult::toJson() const {
    QJsonObject object;
    object.insert(QStringLiteral("success"), success);
    object.insert(QStringLiteral("errorMessage"), errorMessage);
    object.insert(QStringLiteral("outputStepPath"), outputStepPath);
    object.insert(QStringLiteral("outputReportPath"), outputReportPath);
    object.insert(QStringLiteral("warnings"), stringListToJson(warnings));
    object.insert(QStringLiteral("import"), importReport.toJson());
    object.insert(QStringLiteral("analysis"), analysisReport.toJson());
    object.insert(QStringLiteral("camSafe"), camSafe);
    object.insert(QStringLiteral("camSafeFaceCount"), camSafeFaceCount);
    object.insert(QStringLiteral("camSafeCylindricalSurfaceCount"), camSafeCylindricalSurfaceCount);
    object.insert(QStringLiteral("camSafeSideHoleDiagnostics"), camSafeSideHoleDiagnostics);
    return object;
}

StepOnlyUnfoldResult StepOnlyTubeUnfolder::unfold(const QString& inputStepPath,
                                                  const QString& outputFolder,
                                                  const StepOnlyUnfoldOptions& options) const {
    StepOnlyUnfoldResult result;

    StepBRepImporter importer;
    const StepImportResult imported = importer.importFile(inputStepPath);
    result.importReport = imported.report;
    result.warnings += imported.report.warnings;
    if (!imported.report.success) {
        result.errorMessage = imported.report.errorMessage;
        return result;
    }

    StepTubeBRepAnalyzer analyzer;
    result.analysisReport = analyzer.analyze(imported.shape);
    result.warnings += result.analysisReport.warnings;
    if (!result.analysisReport.success) {
        result.errorMessage = result.analysisReport.errorMessage;
        return result;
    }

    TubeCAD::Export::OuterSurfaceCamSafeCylinderInput camInput;
    camInput.outerRadiusMm = result.analysisReport.outerRadiusMm;
    camInput.developedLengthMm = result.analysisReport.developedLengthMm;
    std::vector<TubeCAD::Export::OuterSurfaceLaserPathStats> closedSideNotches;
    for (const StepTrimLoopPath& trim : result.analysisReport.trimLoops) {
        if (trim.closed) {
            closedSideNotches.push_back(toLaserPath(trim, camInput.developedLengthMm));
        } else {
            result.warnings << QStringLiteral("Open STEP trim loop %1 is reported but not rebuilt in prototype.").arg(trim.id);
        }
    }
    camInput.sideNotches = mergeSideNotchesInMaterialDomain(
        closedSideNotches,
        camInput.outerRadiusMm,
        camInput.developedLengthMm,
        result.warnings);

    TubeCAD::Export::OuterSurfaceCamSafeCylinderBuilder builder;
    const TubeCAD::Export::OuterSurfaceCamSafeCylinderResult camResult = builder.build(camInput);
    result.camSafe = camResult.camSafe;
    result.camSafeFaceCount = camResult.faceCount;
    result.camSafeCylindricalSurfaceCount = camResult.cylindricalSurfaceCount;
    result.camSafeSideHoleDiagnostics = sideHoleDiagnosticsToJson(camResult.sideHoleDiagnostics);
    result.warnings += camResult.warnings;
    result.straightShape = camResult.shape;
    if (!camResult.camSafe || camResult.shape.IsNull()) {
        result.errorMessage = QStringLiteral("Failed to build analytic straight STEP-only cylinder.");
        return result;
    }

    QDir dir(outputFolder);
    if (!dir.exists() && !dir.mkpath(QStringLiteral("."))) {
        result.errorMessage = QStringLiteral("Failed to create output folder: %1").arg(outputFolder);
        return result;
    }

    if (options.writeStep) {
        result.outputStepPath = dir.filePath(QStringLiteral("straight.step"));
        TubeCAD::Export::StraightTubeStepWriter writer;
        QStringList writerWarnings;
        if (!writer.writeStep(camResult.shape, {}, result.outputStepPath, false, writerWarnings)) {
            result.warnings += writerWarnings;
            result.errorMessage = writerWarnings.isEmpty()
                ? QStringLiteral("Failed to write STEP file: %1").arg(result.outputStepPath)
                : writerWarnings.join(QStringLiteral("; "));
            return result;
        }
        result.warnings += writerWarnings;
    }

    result.success = true;

    if (options.writeReport) {
        result.outputReportPath = dir.filePath(QStringLiteral("step_only_report.json"));
        QFile file(result.outputReportPath);
        if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
            result.success = false;
            result.errorMessage = QStringLiteral("Failed to write report: %1").arg(result.outputReportPath);
            return result;
        }
        file.write(QJsonDocument(result.toJson()).toJson(QJsonDocument::Indented));
    }

    return result;
}

} // namespace TubeCAD::Import
