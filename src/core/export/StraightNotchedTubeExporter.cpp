#include "StraightNotchedTubeExporter.h"

#include "CutNormalizer.h"
#include "CutterContourSectionBuilder.h"
#include "DevelopedCenterline.h"
#include "EndCopeCutNormalizer.h"
#include "NotchBoundaryClassifier.h"
#include "NotchLoopExtractor.h"
#include "OdFootprintCandidateResolver.h"
#include "OuterSurfaceAnalyticCylinderPreviewBuilder.h"
#include "OuterSurfaceCamSafeCylinderBuilder.h"
#include "OuterSurfaceCutTopology.h"
#include "OuterSurfaceLaserPathBuilder.h"
#include "OuterSurfaceTrimmedTubeBuilder.h"
#include "ParametricEndCopeBuilder.h"
#include "StraightTubeBuilder.h"
#include "StraightTubeStepWriter.h"
#include "TubeMaterialMapper.h"

#include <BRepAlgoAPI_Cut.hxx>
#include <BRepCheck_Analyzer.hxx>
#include <Bnd_Box.hxx>
#include <BRepBndLib.hxx>
#include <BRepBuilderAPI_MakePolygon.hxx>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QIODevice>
#include <QRegularExpression>

#include <algorithm>
#include <cmath>
#include <BRepAlgoAPI_Common.hxx>
#include <limits>
#include <QSet>
#include <TopAbs_ShapeEnum.hxx>
#include <TopExp_Explorer.hxx>
#include <TopoDS_Wire.hxx>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

namespace TubeCAD::Export {

namespace {

constexpr double kBadLoopMappingFailureRatio = 0.10;
constexpr double kPoisonLoopSegmentLengthMm = 25.0;
constexpr int kSparseSketchFallbackSegmentLimit = 8;
constexpr int kDenseGeometryLoopPointThreshold = 32;

QString normalizedBasePath(const QString& outputBasePath) {
    QFileInfo info(outputBasePath);
    const QString suffix = info.suffix().toLower();
    if (suffix == QStringLiteral("step") || suffix == QStringLiteral("stp") ||
        suffix == QStringLiteral("stl") || suffix == QStringLiteral("json")) {
        return info.path() + QLatin1Char('/') + info.completeBaseName();
    }
    return outputBasePath;
}

void appendWarnings(QStringList& target, const QStringList& source) {
    for (const QString& warning : source) {
        target << warning;
    }
}

void appendNotchWarning(MappedNotchLoop& notch, StraightExportResult& result, const QString& warning) {
    notch.warnings << warning;
    result.warnings << warning;
}

bool validTubeDimensions(const TubeMember& tube) {
    return std::isfinite(tube.outerDiameter) &&
           std::isfinite(tube.wallThickness) &&
           tube.outerDiameter > 0.0 &&
           tube.wallThickness > 0.0 &&
           tube.wallThickness < tube.outerDiameter * 0.5;
}

QJsonObject resultToJson(const StraightExportResult& result, int tubeId) {
    QJsonObject object;
    object.insert(QStringLiteral("tubeId"), tubeId);
    object.insert(QStringLiteral("success"), result.success);
    object.insert(QStringLiteral("errorMessage"), result.errorMessage);

    QJsonArray warnings;
    for (const QString& warning : result.warnings) {
        warnings.append(warning);
    }
    object.insert(QStringLiteral("warnings"), warnings);

    QJsonArray files;
    for (const QString& file : result.outputFiles) {
        files.append(file);
    }
    object.insert(QStringLiteral("outputFiles"), files);
    return object;
}

void updateMaterialLoopBounds(MaterialNotchLoop& loop) {
    if (loop.materialPoints.empty()) {
        return;
    }

    loop.sMinMm = std::numeric_limits<double>::max();
    loop.sMaxMm = -std::numeric_limits<double>::max();
    loop.thetaMinRad = std::numeric_limits<double>::max();
    loop.thetaMaxRad = -std::numeric_limits<double>::max();
    for (const MaterialPoint& point : loop.materialPoints) {
        loop.sMinMm = std::min(loop.sMinMm, point.sMm);
        loop.sMaxMm = std::max(loop.sMaxMm, point.sMm);
        loop.thetaMinRad = std::min(loop.thetaMinRad, point.thetaRad);
        loop.thetaMaxRad = std::max(loop.thetaMaxRad, point.thetaRad);
    }
    loop.thetaSpanRad = loop.thetaMaxRad - loop.thetaMinRad;
}

MaterialNotchLoop mapClassifiedLoop(const ClassifiedNotchLoop& loop, const TubeMaterialMapper& mapper) {
    MaterialNotchLoop out;
    out.id = loop.id;
    out.sourceFeature = loop.sourceFeature;
    out.role = loop.role;
    out.bentPoints = loop.bentPoints;
    out.radiusAverageMm = loop.averageRadiusMm;

    for (const gp_Pnt& point : loop.bentPoints) {
        auto materialPoint = mapper.bentPointToMaterial(point);
        if (materialPoint) {
            out.materialPoints.push_back(*materialPoint);
            out.straightPreviewPoints.push_back(mapper.materialToStraightPoint(*materialPoint));
        } else {
            ++out.mappingFailureCount;
        }
    }
    updateMaterialLoopBounds(out);
    return out;
}

bool isImportedOdLoop(const NotchLoop& loop) {
    return loop.id.contains(QStringLiteral("_od_loop"), Qt::CaseInsensitive) ||
           loop.id.contains(QStringLiteral("_body_od_loop"), Qt::CaseInsensitive);
}

bool shouldDropPoisonedOdLoop(const NotchLoop& loop, const MappedNotchLoop& mapped) {
    if (!isImportedOdLoop(loop) || loop.bentPoints.empty() || mapped.mappingFailureCount == 0) {
        return false;
    }

    const double failureRatio = static_cast<double>(mapped.mappingFailureCount) /
        static_cast<double>(loop.bentPoints.size());
    return failureRatio > kBadLoopMappingFailureRatio;
}

bool isLegacyFallbackLoopId(const QString& id) {
    return id.endsWith(QStringLiteral("__legacy"));
}

bool isSingleCircleCutterIntent(const TubeCutExtrudeIntent& intent) {
    if (intent.contours.empty()) {
        return false;
    }
    for (const TubeCutterContour& contour : intent.contours) {
        if (!contour.closed || contour.segments.size() != 1 ||
            contour.segments.front().type.compare(QStringLiteral("circle"), Qt::CaseInsensitive) != 0) {
            return false;
        }
    }
    return true;
}

int countCutterSegments(const TubeCutExtrudeIntent& intent) {
    int count = 0;
    for (const TubeCutterContour& contour : intent.contours) {
        count += static_cast<int>(contour.segments.size());
    }
    return count;
}

bool intentCameFromSketchFallback(const TubeCutExtrudeIntent& intent) {
    return intent.warning.contains(QStringLiteral("sketch fallback"), Qt::CaseInsensitive);
}

bool isSparseSketchFallbackIntent(const TubeCutExtrudeIntent& intent) {
    if (!intentCameFromSketchFallback(intent)) {
        return false;
    }
    const int segmentCount = countCutterSegments(intent);
    return segmentCount > 0 && segmentCount <= kSparseSketchFallbackSegmentLimit;
}

bool hasBoundaryLoopFallbackForFeature(const std::vector<NotchLoop>& loops, const QString& featureKey) {
    if (featureKey.isEmpty()) {
        return false;
    }
    for (const NotchLoop& loop : loops) {
        if (loop.id.compare(featureKey, Qt::CaseInsensitive) == 0 ||
            loop.id.startsWith(featureKey + QStringLiteral("_"), Qt::CaseInsensitive)) {
            return true;
        }
    }
    return false;
}

bool loopIdMatchesFeature(const NotchLoop& loop, const QString& featureKey) {
    return !featureKey.isEmpty() &&
        (loop.id.compare(featureKey, Qt::CaseInsensitive) == 0 ||
         loop.id.startsWith(featureKey + QStringLiteral("_"), Qt::CaseInsensitive));
}

bool hasDenseLegacyBoundaryLoopForFeature(const std::vector<NotchLoop>& loops,
                                          const QString& featureKey) {
    if (featureKey.isEmpty()) {
        return false;
    }
    for (const NotchLoop& loop : loops) {
        if (loopIdMatchesFeature(loop, featureKey) &&
            isLegacyFallbackLoopId(loop.id) &&
            static_cast<int>(loop.bentPoints.size()) >= kDenseGeometryLoopPointThreshold) {
            return true;
        }
    }
    return false;
}

bool hasLargeBentPointJump(const NotchLoop& loop) {
    for (size_t i = 1; i < loop.bentPoints.size(); ++i) {
        if (loop.bentPoints[i - 1].Distance(loop.bentPoints[i]) > kPoisonLoopSegmentLengthMm) {
            return true;
        }
    }
    return false;
}

bool loopTouchesTubeEnd(const NotchLoop& loop,
                        const DevelopedCenterline& centerline,
                        double endToleranceMm = 2.0) {
    if (loop.bentPoints.empty() || centerline.totalLengthMm() <= 0.0) {
        return false;
    }

    double sMin = std::numeric_limits<double>::max();
    double sMax = -std::numeric_limits<double>::max();
    int mappedCount = 0;
    for (const gp_Pnt& point : loop.bentPoints) {
        const std::optional<double> s = centerline.projectPointToS(point);
        if (!s) {
            continue;
        }
        sMin = std::min(sMin, *s);
        sMax = std::max(sMax, *s);
        ++mappedCount;
    }
    if (mappedCount == 0) {
        return false;
    }
    return sMin <= endToleranceMm ||
        centerline.totalLengthMm() - sMax <= endToleranceMm;
}

} // namespace

bool isEndTouchingLegacyBoundaryHint(const NotchLoop& loop,
                                     const DevelopedCenterline& centerline) {
    return isLegacyFallbackLoopId(loop.id) &&
        loopTouchesTubeEnd(loop, centerline);
}

namespace {

bool hasEndTouchingBoundaryLoopForFeature(const std::vector<NotchLoop>& loops,
                                          const QString& featureKey,
                                          const DevelopedCenterline& centerline) {
    for (const NotchLoop& loop : loops) {
        if (loopIdMatchesFeature(loop, featureKey) &&
            (isEndTouchingLegacyBoundaryHint(loop, centerline) || !hasLargeBentPointJump(loop)) &&
            loopTouchesTubeEnd(loop, centerline)) {
            return true;
        }
    }
    return false;
}

std::optional<EndCopeSide> classifyParametricEndCope(
    const MappedNotchLoop& loop,
    double developedLengthMm,
    double outerDiameterMm) {
    if (!loop.outerMaterialLoop || !loop.innerMaterialLoop) {
        return std::nullopt;
    }

    const MaterialNotchLoop& outerLoop = *loop.outerMaterialLoop;
    if (outerLoop.materialPoints.size() < 3 || outerLoop.thetaSpanRad < 4.5) {
        return std::nullopt;
    }

    if (outerLoop.sMinMm <= outerDiameterMm) {
        return EndCopeSide::Start;
    }

    if (developedLengthMm - outerLoop.sMaxMm <= outerDiameterMm) {
        return EndCopeSide::End;
    }

    return std::nullopt;
}

const ClassifiedNotchFeature* findClassifiedFeatureForLoop(
    const std::vector<ClassifiedNotchFeature>& features,
    const QString& loopId) {
    for (const ClassifiedNotchFeature& feature : features) {
        for (const ClassifiedNotchLoop& loop : feature.loops) {
            if (loop.id == loopId) {
                return &feature;
            }
        }
    }
    return nullptr;
}

ShapeDiagnosticStats shapeStats(const TopoDS_Shape& shape) {
    ShapeDiagnosticStats stats;
    if (shape.IsNull()) {
        return stats;
    }

    stats.present = true;
    for (TopExp_Explorer ex(shape, TopAbs_SOLID); ex.More(); ex.Next()) {
        ++stats.solidCount;
    }
    for (TopExp_Explorer ex(shape, TopAbs_FACE); ex.More(); ex.Next()) {
        ++stats.faceCount;
    }

    Bnd_Box box;
    BRepBndLib::Add(shape, box);
    if (!box.IsVoid()) {
        box.Get(stats.xMinMm, stats.yMinMm, stats.zMinMm, stats.xMaxMm, stats.yMaxMm, stats.zMaxMm);
    }
    return stats;
}

TopoDS_Wire makeLaserPathWire(const std::vector<gp_Pnt>& points, bool closed) {
    BRepBuilderAPI_MakePolygon polygon;
    for (const gp_Pnt& point : points) {
        polygon.Add(point);
    }
    if (closed) {
        polygon.Close();
    }
    return polygon.IsDone() ? polygon.Wire() : TopoDS_Wire();
}

ParametricEndCopeInput makeFlatParametricBaseInput(double developedLengthMm,
                                                   double outerRadiusMm,
                                                   double innerRadiusMm) {
    ParametricEndCopeInput input;
    input.id = QStringLiteral("flat_parametric_base");
    input.side = EndCopeSide::Start;
    input.developedLengthMm = developedLengthMm;
    input.outerRadiusMm = outerRadiusMm;
    input.innerRadiusMm = innerRadiusMm;
    input.thetaSampleCount = 64;
    input.axialSampleCount = 72;
    input.outerLoop.id = QStringLiteral("flat_start_outer");
    input.outerLoop.role = NotchLoopRole::Outer;
    input.innerLoop.id = QStringLiteral("flat_start_inner");
    input.innerLoop.role = NotchLoopRole::Inner;

    constexpr int circleSamples = 48;
    for (int i = 0; i < circleSamples; ++i) {
        const double theta = 2.0 * M_PI * static_cast<double>(i) / static_cast<double>(circleSamples);
        input.outerLoop.materialPoints.push_back({0.0, theta, outerRadiusMm});
        input.innerLoop.materialPoints.push_back({0.0, theta, innerRadiusMm});
    }
    updateMaterialLoopBounds(input.outerLoop);
    updateMaterialLoopBounds(input.innerLoop);
    return input;
}

} // namespace

StraightExportResult StraightNotchedTubeExporter::exportTube(
    const RollCageProject& project,
    int tubeId,
    const QString& outputBasePath,
    const StraightExportOptions& options) const {
    StraightExportResult result;

    const TubeMember* tube = project.getTube(tubeId);
    if (!tube) {
        result.errorMessage = QStringLiteral("Tube not found: %1").arg(tubeId);
        return result;
    }

    if (!tube->isBuilt) {
        result.errorMessage = QStringLiteral("Tube %1 must be built before straight export.").arg(tubeId);
        return result;
    }

    if (!validTubeDimensions(*tube)) {
        result.errorMessage = QStringLiteral("Tube %1 has invalid outer diameter or wall thickness.").arg(tubeId);
        return result;
    }

    DevelopedCenterline centerline;
    if (!centerline.buildFromTube(*tube)) {
        result.errorMessage = QStringLiteral("Tube %1 centerline could not be developed.").arg(tubeId);
        return result;
    }

    StraightTubeReport report;
    report.tubeId = tube->id;
    report.tubeName = tube->name;
    report.outerDiameterMm = tube->outerDiameter;
    report.wallThicknessMm = tube->wallThickness;
    report.developedLengthMm = centerline.totalLengthMm();
    report.cutNormalizationMode = cutNormalizationModeName(CutNormalizationMode::NormalToTubeSurface);
    report.bendCompensationMode = QStringLiteral("geometricOnly");
    report.bendZones = centerline.bendZones();

    StraightTubeBuilder builder;
    TopoDS_Shape straightShape = builder.buildHollowTube(
        centerline.totalLengthMm(),
        tube->outerDiameter,
        tube->wallThickness);
    if (straightShape.IsNull()) {
        result.errorMessage = QStringLiteral("Failed to build straight tube shape for tube %1.").arg(tubeId);
        return result;
    }

    const double outerRadiusMm = tube->outerDiameter * 0.5;
    const double innerRadiusMm = outerRadiusMm - tube->wallThickness;
    TubeMaterialMapper mapper(centerline);
    NotchLoopExtractor extractor;
    NotchBoundaryClassifier classifier;
    CutNormalizer normalizer;
    EndCopeCutNormalizer endCopeNormalizer;
    ParametricEndCopeBuilder parametricEndCopeBuilder;
    OuterSurfaceLaserPathBuilder outerSurfaceLaserPathBuilder;
    OuterSurfaceCutClassifier outerSurfaceCutClassifier;
    OuterSurfaceTrimmedTubeInput outerSurfaceTrimInput;
    outerSurfaceTrimInput.developedLengthMm = centerline.totalLengthMm();
    outerSurfaceTrimInput.outerRadiusMm = outerRadiusMm;
    outerSurfaceTrimInput.thetaSampleCount = 384;
    std::optional<ParametricEndCopeInput> activeParametricTubeInput;
    std::vector<TopoDS_Shape> laserPathMarkerShapes;
    const std::vector<ClassifiedNotchFeature> classifiedFeatures = classifier.classify(*tube);

    const std::vector<NotchLoop> loops = options.extractNotches
        ? extractor.extract(project, *tube, options.notchSampleToleranceMm)
        : std::vector<NotchLoop>{};
    if (!options.extractNotches) {
        result.warnings << QStringLiteral("Notch extraction skipped for this import.");
    }
    QSet<QString> acceptedPrimaryFeatures;
    QSet<QString> droppedPrimaryFeatures;
    QSet<QString> cutSectionFeatures;
    QSet<QString> circularCutFeatures;
    QSet<QString> boundaryPreferredFeatures;

    if (options.extractNotches &&
        options.notchReconstructionMode == StraightNotchReconstructionMode::OuterSurfaceLaserPath) {
        OdFootprintCandidateResolver odFootprintResolver;
        for (const TubeCutExtrudeIntent& intent : tube->explicitCutExtrudes) {
            const QString featureKey = intent.sourceFeature.isEmpty() ? intent.notchId : intent.sourceFeature;
            if (featureKey.isEmpty()) {
                continue;
            }

            if (isSingleCircleCutterIntent(intent) &&
                hasBoundaryLoopFallbackForFeature(loops, featureKey)) {
                circularCutFeatures.insert(featureKey);
                droppedPrimaryFeatures.insert(featureKey);
                result.warnings << QStringLiteral(
                    "Skipping circular cut-extrude contour %1; using SolidWorks boundary loops to preserve coping/circular OD topology.")
                    .arg(featureKey);
                continue;
            }

            OdFootprintResolverInput resolverInput;
            resolverInput.featureKey = featureKey;
            resolverInput.notchId = intent.notchId.isEmpty() ? featureKey : intent.notchId;
            resolverInput.cutExtrude = intent;
            resolverInput.loops = loops;
            resolverInput.centerline = centerline;
            resolverInput.outerRadiusMm = outerRadiusMm;
            resolverInput.innerRadiusMm = innerRadiusMm;
            resolverInput.developedLengthMm = centerline.totalLengthMm();
            resolverInput.sampleCount = 384;

            const OdFootprintResolverResult resolved = odFootprintResolver.resolve(resolverInput);
            appendWarnings(result.warnings, resolved.warnings);
            if (!resolved.success) {
                droppedPrimaryFeatures.insert(featureKey);
                result.warnings << QStringLiteral("Skipping cut-extrude notch %1: OD footprint resolver did not find a valid candidate.")
                    .arg(featureKey);
                continue;
            }

            const OdFootprintCandidate& selected = resolved.selected;
            const bool usedStraightCylinderFallback = std::any_of(
                selected.warnings.begin(),
                selected.warnings.end(),
                [](const QString& warning) {
                    return warning.contains(QStringLiteral("straight-cylinder cutter projection fallback"),
                                            Qt::CaseInsensitive);
                });
            if (selected.source == OdFootprintCandidateSource::CutExtrudeOdSection &&
                selected.cutTopology.stats.kind == OuterSurfaceCutKind::ClosedSideHole &&
                usedStraightCylinderFallback &&
                hasEndTouchingBoundaryLoopForFeature(loops, featureKey, centerline)) {
                boundaryPreferredFeatures.insert(featureKey);
                droppedPrimaryFeatures.insert(featureKey);
                result.warnings << QStringLiteral(
                    "Skipping closed cut-extrude contour %1; using end-touching SolidWorks boundary loop for open/end slot topology.")
                    .arg(featureKey);
                continue;
            }

            MappedNotchLoop mapped;
            mapped.id = selected.source == OdFootprintCandidateSource::CutExtrudeOdSection
                ? (intent.notchId.isEmpty() ? featureKey : intent.notchId)
                : selected.materialLoop.id;
            mapped.sourceFeature = featureKey;
            mapped.tubeId = tube->id;
            mapped.reconstructionMode = selected.source == OdFootprintCandidateSource::CutExtrudeOdSection
                ? QStringLiteral("cutExtrudeOdSection")
                : QStringLiteral("outerSurfaceLaserPath");
            mapped.outerMaterialLoop = selected.cutTopology.outerChain;
            mapped.bentPoints = selected.materialLoop.bentPoints;
            mapped.materialPoints = selected.materialLoop.materialPoints;
            mapped.straightPreviewPoints = selected.materialLoop.straightPreviewPoints;
            mapped.mappingFailureCount = selected.mappingFailureCount;
            mapped.outerSurfaceCut = selected.cutTopology.stats;
            mapped.warnings = resolved.warnings + selected.warnings;

            OuterSurfaceLaserPathInput laserInput;
            laserInput.id = featureKey;
            laserInput.outerLoop = selected.cutTopology.outerChain;
            laserInput.outerRadiusMm = outerRadiusMm;
            laserInput.developedLengthMm = centerline.totalLengthMm();
            laserInput.sampleCount = 384;
            laserInput.closed = selected.cutTopology.stats.kind != OuterSurfaceCutKind::StartOpenSlot &&
                                selected.cutTopology.stats.kind != OuterSurfaceCutKind::EndOpenSlot &&
                                selected.cutTopology.stats.kind != OuterSurfaceCutKind::ThroughSlot;
            const OuterSurfaceLaserPathResult laserResult = outerSurfaceLaserPathBuilder.build(laserInput);
            mapped.laserPath = laserResult.path;
            mapped.laserPath.ignoredInnerLoop = true;
            mapped.cutWarnings = laserResult.warnings;
            appendWarnings(result.warnings, laserResult.warnings);
            mapped.cutToolCreated = laserResult.warnings.isEmpty();
            mapped.booleanCutSucceeded = laserResult.warnings.isEmpty();
            mapped.shapeAfterStats = shapeStats(straightShape);

            if (selected.cutTopology.stats.kind == OuterSurfaceCutKind::StartOpenSlot) {
                mapped.reconstructionMode = selected.source == OdFootprintCandidateSource::CutExtrudeOdSection
                    ? mapped.reconstructionMode
                    : QStringLiteral("outerSurfaceOpenBoundarySlot");
                outerSurfaceTrimInput.startOpenSlots.push_back(mapped.laserPath);
            } else if (selected.cutTopology.stats.kind == OuterSurfaceCutKind::EndOpenSlot) {
                mapped.reconstructionMode = selected.source == OdFootprintCandidateSource::CutExtrudeOdSection
                    ? mapped.reconstructionMode
                    : QStringLiteral("outerSurfaceOpenBoundarySlot");
                outerSurfaceTrimInput.endOpenSlots.push_back(mapped.laserPath);
            } else if (selected.cutTopology.stats.kind == OuterSurfaceCutKind::ThroughSlot) {
                mapped.reconstructionMode = selected.source == OdFootprintCandidateSource::CutExtrudeOdSection
                    ? mapped.reconstructionMode
                    : QStringLiteral("outerSurfaceOpenBoundarySlot");
                outerSurfaceTrimInput.throughSlots.push_back(mapped.laserPath);
            } else if (selected.cutTopology.stats.kind == OuterSurfaceCutKind::FullWrapStartCope) {
                if (outerSurfaceTrimInput.startCope) {
                    mapped.warnings << QStringLiteral("Routing full-wrap notch %1 as side notch because the start end cope is already assigned.")
                        .arg(mapped.id);
                    outerSurfaceTrimInput.sideNotches.push_back(mapped.laserPath);
                } else {
                    outerSurfaceTrimInput.startCope = mapped.laserPath;
                }
            } else if (selected.cutTopology.stats.kind == OuterSurfaceCutKind::FullWrapEndCope) {
                if (outerSurfaceTrimInput.endCope) {
                    mapped.warnings << QStringLiteral("Routing full-wrap notch %1 as side notch because the end end cope is already assigned.")
                        .arg(mapped.id);
                    outerSurfaceTrimInput.sideNotches.push_back(mapped.laserPath);
                } else {
                    outerSurfaceTrimInput.endCope = mapped.laserPath;
                }
            } else {
                outerSurfaceTrimInput.sideNotches.push_back(mapped.laserPath);
            }

            const TopoDS_Wire wire = makeLaserPathWire(mapped.laserPath.straightPoints, mapped.laserPath.isClosed);
            if (!wire.IsNull()) {
                laserPathMarkerShapes.push_back(wire);
            }
            cutSectionFeatures.insert(featureKey);
            acceptedPrimaryFeatures.insert(featureKey);
            report.notches.push_back(mapped);
        }
    }

    for (const NotchLoop& loop : loops) {
        MappedNotchLoop mapped;
        mapped.id = loop.id;
        mapped.tubeId = loop.tubeId;
        mapped.relatedTubeId = loop.relatedTubeId;
        mapped.bentPoints = loop.bentPoints;
        if (const ClassifiedNotchFeature* feature = findClassifiedFeatureForLoop(classifiedFeatures, loop.id)) {
            mapped.sourceFeature = feature->sourceFeature;
            mapped.classifiedLoops = feature->loops;
            if (feature->outerLoop) {
                mapped.outerMaterialLoop = mapClassifiedLoop(*feature->outerLoop, mapper);
            }
            if (feature->innerLoop) {
                mapped.innerMaterialLoop = mapClassifiedLoop(*feature->innerLoop, mapper);
            }
        }
        const bool legacyFallbackLoop = isLegacyFallbackLoopId(loop.id);
        const QString featureKey = mapped.sourceFeature.isEmpty() ? mapped.id : mapped.sourceFeature;
        if (cutSectionFeatures.contains(featureKey)) {
            continue;
        }
        if (boundaryPreferredFeatures.contains(featureKey) && !legacyFallbackLoop) {
            continue;
        }
        if (circularCutFeatures.contains(featureKey) && isImportedOdLoop(loop)) {
            droppedPrimaryFeatures.insert(featureKey);
            continue;
        }
        if (legacyFallbackLoop && acceptedPrimaryFeatures.contains(featureKey)) {
            continue;
        }
        if (legacyFallbackLoop && !droppedPrimaryFeatures.contains(featureKey)) {
            continue;
        }
        QStringList mappingWarnings;

        for (const gp_Pnt& point : loop.bentPoints) {
            auto materialPoint = mapper.bentPointToMaterial(point);
            if (materialPoint) {
                mapped.materialPoints.push_back(*materialPoint);
                mapped.straightPreviewPoints.push_back(mapper.materialToStraightPoint(*materialPoint));
            } else {
                ++mapped.mappingFailureCount;
                mappingWarnings << QStringLiteral("Could not map notch %1 point to tube material coordinates.").arg(loop.id);
            }
        }

        mapper.annotateBendOverlap(mapped);
        mapped.warnings = mappingWarnings + mapped.warnings;

        if (shouldDropPoisonedOdLoop(loop, mapped)) {
            droppedPrimaryFeatures.insert(featureKey);
            appendNotchWarning(mapped,
                               result,
                               QStringLiteral("Dropping imported OD loop %1 because %2 of %3 points failed material mapping; legacy/fallback loops may be used for this feature.")
                                   .arg(loop.id)
                                   .arg(mapped.mappingFailureCount)
                                   .arg(loop.bentPoints.size()));
            report.notches.push_back(mapped);
            continue;
        }
        if (!legacyFallbackLoop) {
            acceptedPrimaryFeatures.insert(featureKey);
        }

        appendWarnings(result.warnings, mapped.warnings);

        if (mapped.materialPoints.size() < 3) {
            appendNotchWarning(mapped,
                               result,
                               QStringLiteral("Skipping notch %1: fewer than three mapped material points.").arg(loop.id));
            report.notches.push_back(mapped);
            continue;
        }

        MaterialNotchLoop sourceMaterialLoop;
        sourceMaterialLoop.id = mapped.id;
        sourceMaterialLoop.sourceFeature = mapped.sourceFeature;
        sourceMaterialLoop.role = NotchLoopRole::Unknown;
        sourceMaterialLoop.bentPoints = mapped.bentPoints;
        sourceMaterialLoop.materialPoints = mapped.materialPoints;
        sourceMaterialLoop.straightPreviewPoints = mapped.straightPreviewPoints;
        sourceMaterialLoop.mappingFailureCount = mapped.mappingFailureCount;
        updateMaterialLoopBounds(sourceMaterialLoop);

        const OuterSurfaceCutResult cutTopology = outerSurfaceCutClassifier.classify({
            mapped.sourceFeature.isEmpty() ? mapped.id : mapped.sourceFeature,
            sourceMaterialLoop,
            centerline.totalLengthMm(),
            outerRadiusMm,
            innerRadiusMm
        });
        mapped.outerSurfaceCut = cutTopology.stats;
        mapped.warnings += cutTopology.stats.warnings;
        appendWarnings(result.warnings, cutTopology.stats.warnings);
        if (cutTopology.stats.kind == OuterSurfaceCutKind::ClosedSideHole ||
            cutTopology.stats.kind == OuterSurfaceCutKind::StartOpenSlot ||
            cutTopology.stats.kind == OuterSurfaceCutKind::EndOpenSlot ||
            cutTopology.stats.kind == OuterSurfaceCutKind::ThroughSlot ||
            cutTopology.stats.kind == OuterSurfaceCutKind::FullWrapStartCope ||
            cutTopology.stats.kind == OuterSurfaceCutKind::FullWrapEndCope) {
            mapped.outerMaterialLoop = cutTopology.outerChain;
        }
        if (cutTopology.stats.kind == OuterSurfaceCutKind::StartOpenSlot ||
            cutTopology.stats.kind == OuterSurfaceCutKind::EndOpenSlot ||
            cutTopology.stats.kind == OuterSurfaceCutKind::ThroughSlot) {
            mapped.innerMaterialLoop.reset();
        }

        const bool openBoundaryCut =
            mapped.outerSurfaceCut.kind == OuterSurfaceCutKind::StartOpenSlot ||
            mapped.outerSurfaceCut.kind == OuterSurfaceCutKind::EndOpenSlot ||
            mapped.outerSurfaceCut.kind == OuterSurfaceCutKind::ThroughSlot;

        if (openBoundaryCut && mapped.outerMaterialLoop &&
            options.notchReconstructionMode == StraightNotchReconstructionMode::OuterSurfaceLaserPath) {
            OuterSurfaceLaserPathInput input;
            input.id = mapped.sourceFeature.isEmpty() ? mapped.id : mapped.sourceFeature;
            input.outerLoop = *mapped.outerMaterialLoop;
            input.outerRadiusMm = outerRadiusMm;
            input.developedLengthMm = centerline.totalLengthMm();
            input.sampleCount = 384;
            input.closed = false;
            const OuterSurfaceLaserPathResult laserResult = outerSurfaceLaserPathBuilder.build(input);

            mapped.reconstructionMode = QStringLiteral("outerSurfaceOpenBoundarySlot");
            mapped.laserPath = laserResult.path;
            mapped.laserPath.ignoredInnerLoop = true;
            mapped.cutWarnings = laserResult.warnings;
            appendWarnings(result.warnings, laserResult.warnings);
            mapped.cutToolCreated = laserResult.warnings.isEmpty();
            mapped.booleanCutSucceeded = laserResult.warnings.isEmpty();
            mapped.shapeAfterStats = shapeStats(straightShape);

            if (mapped.outerSurfaceCut.kind == OuterSurfaceCutKind::StartOpenSlot) {
                outerSurfaceTrimInput.startOpenSlots.push_back(mapped.laserPath);
            } else if (mapped.outerSurfaceCut.kind == OuterSurfaceCutKind::EndOpenSlot) {
                outerSurfaceTrimInput.endOpenSlots.push_back(mapped.laserPath);
            } else {
                outerSurfaceTrimInput.throughSlots.push_back(mapped.laserPath);
            }

            const TopoDS_Wire wire = makeLaserPathWire(mapped.laserPath.straightPoints, mapped.laserPath.isClosed);
            if (!wire.IsNull()) {
                laserPathMarkerShapes.push_back(wire);
            }
            report.notches.push_back(mapped);
            continue;
        }

        const std::optional<EndCopeSide> parametricEndCopeSide = classifyParametricEndCope(
            mapped,
            centerline.totalLengthMm(),
            tube->outerDiameter);
        bool routeAsParametricEndCope = parametricEndCopeSide.has_value();
        if (routeAsParametricEndCope &&
            options.notchReconstructionMode == StraightNotchReconstructionMode::OuterSurfaceLaserPath) {
            const bool targetEndAlreadyOccupied =
                (*parametricEndCopeSide == EndCopeSide::Start)
                    ? outerSurfaceTrimInput.startCope.has_value()
                    : outerSurfaceTrimInput.endCope.has_value();
            if (targetEndAlreadyOccupied) {
                routeAsParametricEndCope = false;
                const QString warning = QStringLiteral(
                    "Routing full-wrap notch %1 as side notch because the %2 end cope is already assigned.")
                    .arg(mapped.id,
                         *parametricEndCopeSide == EndCopeSide::Start
                             ? QStringLiteral("start")
                             : QStringLiteral("end"));
                mapped.warnings << warning;
                result.warnings << warning;
            }
        }
        if (routeAsParametricEndCope && mapped.outerMaterialLoop && mapped.innerMaterialLoop) {
            if (options.notchReconstructionMode == StraightNotchReconstructionMode::OuterSurfaceLaserPath) {
                OuterSurfaceLaserPathInput input;
                input.id = mapped.sourceFeature.isEmpty() ? mapped.id : mapped.sourceFeature;
                input.outerLoop = *mapped.outerMaterialLoop;
                input.outerRadiusMm = outerRadiusMm;
                input.developedLengthMm = centerline.totalLengthMm();
                input.sampleCount = 384;
                input.closed = true;
                const OuterSurfaceLaserPathResult laserResult = outerSurfaceLaserPathBuilder.build(input);
                mapped.reconstructionMode = QStringLiteral("outerSurfaceLaserPathEndCope");
                mapped.laserPath = laserResult.path;
                mapped.laserPath.ignoredInnerLoop = true;
                if (*parametricEndCopeSide == EndCopeSide::Start) {
                    outerSurfaceTrimInput.startCope = mapped.laserPath;
                } else {
                    outerSurfaceTrimInput.endCope = mapped.laserPath;
                }
                const TopoDS_Wire wire = makeLaserPathWire(mapped.laserPath.straightPoints, mapped.laserPath.isClosed);
                if (!wire.IsNull()) {
                    laserPathMarkerShapes.push_back(wire);
                }
                mapped.cutWarnings = laserResult.warnings;
                appendWarnings(result.warnings, laserResult.warnings);
                mapped.cutToolCreated = laserResult.warnings.isEmpty();
                mapped.booleanCutSucceeded = laserResult.warnings.isEmpty();
                mapped.shapeAfterStats = shapeStats(straightShape);
                report.notches.push_back(mapped);
                continue;
            }

            ParametricEndCopeInput input;
            input.id = mapped.sourceFeature.isEmpty() ? mapped.id : mapped.sourceFeature;
            input.side = *parametricEndCopeSide;
            input.outerLoop = *mapped.outerMaterialLoop;
            input.innerLoop = *mapped.innerMaterialLoop;
            if (activeParametricTubeInput) {
                input.sideHoles = activeParametricTubeInput->sideHoles;
            }
            input.developedLengthMm = centerline.totalLengthMm();
            input.outerRadiusMm = outerRadiusMm;
            input.innerRadiusMm = innerRadiusMm;
            input.thetaSampleCount = 96;
            input.axialSampleCount = 160;
            if (!input.sideHoles.empty()) {
                input.thetaSampleCount = 64;
                input.axialSampleCount = 72;
            }

            const ParametricEndCopeResult parametricResult = parametricEndCopeBuilder.build(input);
            mapped.reconstructionMode = QStringLiteral("parametricEndCope");
            mapped.parametricStats = parametricResult.stats;
            mapped.cutWarnings = parametricResult.warnings;
            appendWarnings(result.warnings, parametricResult.warnings);
            mapped.cutToolCreated = !parametricResult.shape.IsNull();
            if (parametricResult.shape.IsNull()) {
                appendNotchWarning(mapped,
                                   result,
                                   QStringLiteral("Skipping notch %1: parametric end-cope rebuild did not create a shape.").arg(loop.id));
                report.notches.push_back(mapped);
                continue;
            }

            mapped.booleanCutSucceeded = true;
            mapped.shapeAfterStats = shapeStats(parametricResult.shape);
            report.notches.push_back(mapped);
            straightShape = parametricResult.shape;
            activeParametricTubeInput = input;
            continue;
        }

        if (mapped.outerMaterialLoop && !routeAsParametricEndCope) {
            if (options.notchReconstructionMode == StraightNotchReconstructionMode::OuterSurfaceLaserPath) {
                OuterSurfaceLaserPathInput input;
                input.id = mapped.sourceFeature.isEmpty() ? mapped.id : mapped.sourceFeature;
                input.outerLoop = *mapped.outerMaterialLoop;
                input.outerRadiusMm = outerRadiusMm;
                input.developedLengthMm = centerline.totalLengthMm();
                input.sampleCount = 384;
                input.closed = true;
                const OuterSurfaceLaserPathResult laserResult = outerSurfaceLaserPathBuilder.build(input);
                mapped.reconstructionMode = QStringLiteral("outerSurfaceLaserPath");
                mapped.laserPath = laserResult.path;
                mapped.laserPath.ignoredInnerLoop = mapped.innerMaterialLoop.has_value();
                outerSurfaceTrimInput.sideNotches.push_back(mapped.laserPath);
                const TopoDS_Wire wire = makeLaserPathWire(mapped.laserPath.straightPoints, mapped.laserPath.isClosed);
                if (!wire.IsNull()) {
                    laserPathMarkerShapes.push_back(wire);
                }
                mapped.cutWarnings = laserResult.warnings;
                appendWarnings(result.warnings, laserResult.warnings);
                mapped.cutToolCreated = laserResult.warnings.isEmpty();
                mapped.booleanCutSucceeded = laserResult.warnings.isEmpty();
                mapped.shapeAfterStats = shapeStats(straightShape);
                report.notches.push_back(mapped);
                continue;
            }

            if (!mapped.innerMaterialLoop) {
                mapped.reconstructionMode = QStringLiteral("sideNotchLoggedOnlyMissingInnerLoop");
                mapped.warnings << QStringLiteral("Side notch %1 logged only; inner wall boundary loop is required for parametric side-notch trimming.").arg(mapped.id);
                result.warnings << mapped.warnings.back();
                mapped.shapeAfterStats = shapeStats(straightShape);
                report.notches.push_back(mapped);
                continue;
            }

            if (!activeParametricTubeInput) {
                activeParametricTubeInput = makeFlatParametricBaseInput(
                    centerline.totalLengthMm(),
                    outerRadiusMm,
                    innerRadiusMm);
            }

            ParametricEndCopeInput sideInput = *activeParametricTubeInput;
            ParametricEndCopeInput::SideHole sideHole;
            sideHole.id = mapped.sourceFeature.isEmpty() ? mapped.id : mapped.sourceFeature;
            sideHole.outerLoop = *mapped.outerMaterialLoop;
            sideHole.innerLoop = *mapped.innerMaterialLoop;
            sideInput.sideHoles.push_back(sideHole);
            sideInput.thetaSampleCount = 64;
            sideInput.axialSampleCount = 72;

            const ParametricEndCopeResult parametricResult = parametricEndCopeBuilder.build(sideInput);
            mapped.reconstructionMode = QStringLiteral("parametricSideNotch");
            mapped.parametricStats = parametricResult.stats;
            mapped.cutWarnings = parametricResult.warnings;
            appendWarnings(result.warnings, parametricResult.warnings);
            mapped.cutToolCreated = !parametricResult.shape.IsNull();
            if (parametricResult.shape.IsNull()) {
                appendNotchWarning(mapped,
                                   result,
                                   QStringLiteral("Skipping notch %1: parametric side-notch rebuild did not create a shape.").arg(loop.id));
                mapped.shapeAfterStats = shapeStats(straightShape);
                report.notches.push_back(mapped);
                continue;
            }

            mapped.booleanCutSucceeded = true;
            straightShape = parametricResult.shape;
            activeParametricTubeInput = sideInput;
            mapped.shapeAfterStats = shapeStats(straightShape);
            report.notches.push_back(mapped);
            continue;
        }

        const std::optional<EndCopeSide> endCopeSide = endCopeNormalizer.classify(
            mapped,
            centerline.totalLengthMm(),
            outerRadiusMm);
        NormalizedCut cut = endCopeSide
            ? endCopeNormalizer.buildCuttingTool(
                loop,
                mapped.materialPoints,
                outerRadiusMm,
                innerRadiusMm,
                centerline.totalLengthMm(),
                *endCopeSide,
                options.cutNormalizationMode)
            : normalizer.buildCuttingTool(
                loop,
                mapped.materialPoints,
                outerRadiusMm,
                innerRadiusMm,
                options.cutNormalizationMode);
        mapped.cutWarnings = cut.warnings;
        appendWarnings(result.warnings, cut.warnings);
        mapped.cutToolCreated = !cut.cuttingTool.IsNull();
        if (cut.cuttingTool.IsNull()) {
            appendNotchWarning(mapped,
                               result,
                               QStringLiteral("Skipping notch %1: cutting tool was not created.").arg(loop.id));
            report.notches.push_back(mapped);
            continue;
        }

        TopoDS_Shape booleanResult;
        bool booleanDone = false;
        if (endCopeSide) {
            BRepAlgoAPI_Common common(straightShape, cut.cuttingTool);
            common.Build();
            booleanDone = common.IsDone();
            booleanResult = common.Shape();
        } else {
            BRepAlgoAPI_Cut cutter(straightShape, cut.cuttingTool);
            cutter.Build();
            booleanDone = cutter.IsDone();
            booleanResult = cutter.Shape();
        }

        if (!booleanDone || booleanResult.IsNull() || !BRepCheck_Analyzer(booleanResult).IsValid()) {
            appendNotchWarning(mapped,
                               result,
                               QStringLiteral("Boolean cut failed for notch %1; straight tube kept without this cut.").arg(loop.id));
            report.notches.push_back(mapped);
            continue;
        }
        mapped.booleanCutSucceeded = true;
        mapped.shapeAfterStats = shapeStats(booleanResult);
        report.notches.push_back(mapped);
        straightShape = booleanResult;
    }

    if (options.notchReconstructionMode == StraightNotchReconstructionMode::OuterSurfaceLaserPath &&
        (outerSurfaceTrimInput.startCope || outerSurfaceTrimInput.endCope ||
         !outerSurfaceTrimInput.sideNotches.empty() ||
         !outerSurfaceTrimInput.startOpenSlots.empty() ||
         !outerSurfaceTrimInput.endOpenSlots.empty() ||
         !outerSurfaceTrimInput.throughSlots.empty())) {
        OuterSurfaceCamSafeCylinderInput camSafeInput;
        camSafeInput.developedLengthMm = outerSurfaceTrimInput.developedLengthMm;
        camSafeInput.outerRadiusMm = outerSurfaceTrimInput.outerRadiusMm;
        camSafeInput.startCope = outerSurfaceTrimInput.startCope;
        camSafeInput.endCope = outerSurfaceTrimInput.endCope;
        camSafeInput.sideNotches = outerSurfaceTrimInput.sideNotches;
        camSafeInput.startOpenSlots = outerSurfaceTrimInput.startOpenSlots;
        camSafeInput.endOpenSlots = outerSurfaceTrimInput.endOpenSlots;
        camSafeInput.throughSlots = outerSurfaceTrimInput.throughSlots;

        OuterSurfaceCamSafeCylinderBuilder camSafeBuilder;
        const OuterSurfaceCamSafeCylinderResult camSafeResult = camSafeBuilder.build(camSafeInput);
        report.camSafeStep = camSafeResult.camSafe;
        report.camSafeFaceCount = camSafeResult.faceCount;
        report.camSafeCylindricalSurfaceCount = camSafeResult.cylindricalSurfaceCount;
        report.camSafeWarnings = camSafeResult.warnings;
        appendWarnings(result.warnings, camSafeResult.warnings);

        if (camSafeResult.camSafe && !camSafeResult.shape.IsNull()) {
            report.previewGeometryMode = QStringLiteral("camSafeTrimmedCylinder");
            report.previewGeometryFallbackUsed = false;
            straightShape = camSafeResult.shape;
        } else {
            report.previewGeometryMode = straightPreviewGeometryModeName(options.previewGeometryMode);
            report.previewGeometryFallbackUsed = true;
        }

        const bool hasOpenBoundarySlots =
            !outerSurfaceTrimInput.startOpenSlots.empty() ||
            !outerSurfaceTrimInput.endOpenSlots.empty() ||
            !outerSurfaceTrimInput.throughSlots.empty();
        bool needFacetedFallback = options.previewGeometryMode == StraightPreviewGeometryMode::FacetedOuterSurface;
        if (report.previewGeometryFallbackUsed &&
            options.previewGeometryMode == StraightPreviewGeometryMode::AnalyticTrimmedCylinder &&
            !hasOpenBoundarySlots) {
            OuterSurfaceAnalyticCylinderPreviewInput analyticInput;
            analyticInput.developedLengthMm = outerSurfaceTrimInput.developedLengthMm;
            analyticInput.outerRadiusMm = outerSurfaceTrimInput.outerRadiusMm;
            analyticInput.startCope = outerSurfaceTrimInput.startCope;
            analyticInput.endCope = outerSurfaceTrimInput.endCope;
            analyticInput.sideNotches = outerSurfaceTrimInput.sideNotches;

            OuterSurfaceAnalyticCylinderPreviewBuilder analyticBuilder;
            const OuterSurfaceAnalyticCylinderPreviewResult analyticResult = analyticBuilder.build(analyticInput);
            report.previewGeometryWarnings = analyticResult.warnings;
            appendWarnings(result.warnings, analyticResult.warnings);
            if (!analyticResult.shape.IsNull()) {
                straightShape = analyticResult.shape;
            } else {
                needFacetedFallback = true;
            }
        } else if (report.previewGeometryFallbackUsed && hasOpenBoundarySlots) {
            const QString warning = QStringLiteral(
                "Analytic preview fallback skipped for open boundary slots; using faceted fallback so open notch trims remain visible.");
            report.previewGeometryWarnings << warning;
            result.warnings << warning;
            needFacetedFallback = true;
        }

        if (needFacetedFallback) {
            report.previewGeometryMode = QStringLiteral("facetedOuterSurface");
            OuterSurfaceTrimmedTubeBuilder outerSurfaceTrimmedTubeBuilder;
            const OuterSurfaceTrimmedTubeResult trimResult = outerSurfaceTrimmedTubeBuilder.build(outerSurfaceTrimInput);
            appendWarnings(result.warnings, trimResult.warnings);
            report.previewGeometryWarnings += trimResult.warnings;
            if (!trimResult.shape.IsNull()) {
                straightShape = trimResult.shape;
            }
        }
    }

    report.finalShapeStats = shapeStats(straightShape);

    std::vector<TopoDS_Shape> markerShapes = builder.buildBendMarkerRings(report.bendZones, outerRadiusMm);
    markerShapes.insert(markerShapes.end(), laserPathMarkerShapes.begin(), laserPathMarkerShapes.end());

    StraightTubeStepWriter writer;
    const QString basePath = normalizedBasePath(outputBasePath);

    if (options.writeStep) {
        const QString stepPath = basePath + QStringLiteral(".step");
        if (!writer.writeStep(straightShape, markerShapes, stepPath, options.includeStepAnnotations, result.warnings)) {
            result.errorMessage = QStringLiteral("Failed to write STEP output: %1").arg(stepPath);
            report.warnings = result.warnings;
            return result;
        }
        result.outputFiles << stepPath;
    }

    if (options.writeStl) {
        QString error;
        const QString stlPath = basePath + QStringLiteral(".stl");
        if (!writer.writeStl(straightShape, stlPath, error)) {
            result.errorMessage = error;
            report.warnings = result.warnings;
            return result;
        }
        result.outputFiles << stlPath;
    }

    if (options.writeReport) {
        QString error;
        const QString reportPath = basePath + QStringLiteral(".json");
        report.warnings = result.warnings;
        report.outputFiles = result.outputFiles;
        report.outputFiles << reportPath;
        if (!writer.writeReport(report, reportPath, error)) {
            result.errorMessage = error;
            return result;
        }
        result.outputFiles << reportPath;
    }

    result.success = true;
    return result;
}

StraightExportResult StraightNotchedTubeExporter::exportAll(
    const RollCageProject& project,
    const QString& outputFolder,
    const StraightExportOptions& options) const {
    StraightExportResult result;
    if (outputFolder.trimmed().isEmpty()) {
        result.errorMessage = QStringLiteral("Output folder is empty.");
        return result;
    }

    QDir dir(outputFolder);
    if (!dir.exists() && !dir.mkpath(QStringLiteral("."))) {
        result.errorMessage = QStringLiteral("Cannot create output folder: %1").arg(outputFolder);
        return result;
    }

    QJsonArray summaryItems;
    int attempted = 0;
    int succeeded = 0;
    for (const TubeMember& tube : project.tubes()) {
        if (!tube.isBuilt) {
            continue;
        }

        ++attempted;
        const QString safeName = tube.name.isEmpty()
            ? QStringLiteral("tube_%1").arg(tube.id)
            : tube.name;
        QString fileName = safeName;
        fileName.replace(QRegularExpression(QStringLiteral("[^A-Za-z0-9_.-]+")), QStringLiteral("_"));

        const QString basePath = dir.filePath(QStringLiteral("%1_straight").arg(fileName));
        StraightExportResult tubeResult = exportTube(project, tube.id, basePath, options);
        if (tubeResult.success) {
            ++succeeded;
        }
        appendWarnings(result.warnings, tubeResult.warnings);
        if (!tubeResult.errorMessage.isEmpty()) {
            result.warnings << tubeResult.errorMessage;
        }
        for (const QString& file : tubeResult.outputFiles) {
            result.outputFiles << file;
        }
        summaryItems.append(resultToJson(tubeResult, tube.id));
    }

    QJsonObject summary;
    summary.insert(QStringLiteral("attempted"), attempted);
    summary.insert(QStringLiteral("succeeded"), succeeded);
    summary.insert(QStringLiteral("results"), summaryItems);

    const QString summaryPath = dir.filePath(QStringLiteral("_straight_export_summary.json"));
    QFile summaryFile(summaryPath);
    if (!summaryFile.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        result.errorMessage = QStringLiteral("Cannot write straight export summary: %1").arg(summaryPath);
        return result;
    }
    const QByteArray payload = QJsonDocument(summary).toJson(QJsonDocument::Indented);
    if (summaryFile.write(payload) != payload.size()) {
        result.errorMessage = QStringLiteral("Failed to write complete straight export summary: %1").arg(summaryPath);
        return result;
    }

    result.outputFiles << summaryPath;
    result.success = attempted == 0 ? true : succeeded > 0;
    if (!result.success && result.errorMessage.isEmpty()) {
        result.errorMessage = QStringLiteral("No straight tube exports succeeded.");
    }
    return result;
}

} // namespace TubeCAD::Export
