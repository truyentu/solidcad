#pragma once
#include <QString>
#include <QStringList>
#include <QJsonObject>
#include <gp_Pnt.hxx>
#include <gp_Dir.hxx>
#include <TopoDS_Shape.hxx>
#include <optional>
#include <vector>

namespace TubeCAD::Export {
constexpr double kDistanceToleranceMm = 1.0e-6;

enum class DevelopedSegmentType { Line, Arc };
enum class CutNormalizationMode { NormalToTubeSurface, PreserveOriginalFaceAngle };

inline QString cutNormalizationModeName(CutNormalizationMode mode) {
    return mode == CutNormalizationMode::NormalToTubeSurface
        ? QStringLiteral("normalToTubeSurface")
        : QStringLiteral("preserveOriginalFaceAngle");
}

struct TubeFrame {
    gp_Pnt origin;
    gp_Dir tangent{1,0,0};
    gp_Dir normal{0,1,0};
    gp_Dir binormal{0,0,1};
};

struct BendZone {
    QString id;
    double sStartMm=0;
    double sEndMm=0;
    double bendAngleDeg=0;
    double radiusMm=0;
};

struct MaterialPoint {
    double sMm=0;
    double thetaRad=0;
    double radiusMm=0;
};

struct NotchLoop {
    QString id;
    int tubeId=-1;
    int relatedTubeId=-1;
    std::vector<gp_Pnt> bentPoints;
};

enum class NotchLoopRole { Outer, Inner, Unknown };

inline QString notchLoopRoleName(NotchLoopRole role) {
    switch (role) {
        case NotchLoopRole::Outer:
            return QStringLiteral("outer");
        case NotchLoopRole::Inner:
            return QStringLiteral("inner");
        case NotchLoopRole::Unknown:
            return QStringLiteral("unknown");
    }
    return QStringLiteral("unknown");
}

struct ClassifiedNotchLoop {
    QString id;
    QString sourceFeature;
    NotchLoopRole role=NotchLoopRole::Unknown;
    std::vector<gp_Pnt> bentPoints;
    double averageRadiusMm=0;
    double targetRadiusMm=0;
    double radiusErrorMm=0;
};

struct ClassifiedNotchFeature {
    QString sourceFeature;
    std::vector<ClassifiedNotchLoop> loops;
    std::optional<ClassifiedNotchLoop> outerLoop;
    std::optional<ClassifiedNotchLoop> innerLoop;
    QStringList warnings;
};

struct MaterialNotchLoop {
    QString id;
    QString sourceFeature;
    NotchLoopRole role=NotchLoopRole::Unknown;
    std::vector<gp_Pnt> bentPoints;
    std::vector<MaterialPoint> materialPoints;
    std::vector<gp_Pnt> straightPreviewPoints;
    int mappingFailureCount=0;
    double radiusAverageMm=0;
    double sMinMm=0;
    double sMaxMm=0;
    double thetaMinRad=0;
    double thetaMaxRad=0;
    double thetaSpanRad=0;
};

struct ParametricEndCopeStats {
    int thetaSampleCount=0;
    int axialSampleCount=0;
    int outerSampleCount=0;
    int innerSampleCount=0;
    int sideHoleCount=0;
    int sideHoleCellCount=0;
    int sideHoleBoundaryBandCount=0;
    int faceCount=0;
    double sMinMm=0;
    double sMaxMm=0;
};

struct ShapeDiagnosticStats {
    bool present=false;
    int solidCount=0;
    int faceCount=0;
    double xMinMm=0;
    double yMinMm=0;
    double zMinMm=0;
    double xMaxMm=0;
    double yMaxMm=0;
    double zMaxMm=0;
};

struct OuterSurfaceLaserPathStats {
    QString id;
    int sourcePointCount=0;
    int sampledPointCount=0;
    bool usesOuterSurfaceOnly=false;
    bool ignoredInnerLoop=false;
    bool isClosed=false;
    double maxSegmentLengthMm=0;
    double developedLengthMm=0;
    double sMinMm=0;
    double sMaxMm=0;
    double thetaMinRad=0;
    double thetaMaxRad=0;
    std::vector<MaterialPoint> developedPoints;
    std::vector<gp_Pnt> straightPoints;
};

enum class OuterSurfaceCutKind {
    Unknown,
    ClosedSideHole,
    StartOpenSlot,
    EndOpenSlot,
    ThroughSlot,
    FullWrapStartCope,
    FullWrapEndCope
};

inline QString outerSurfaceCutKindName(OuterSurfaceCutKind kind) {
    switch (kind) {
        case OuterSurfaceCutKind::ClosedSideHole:
            return QStringLiteral("closedSideHole");
        case OuterSurfaceCutKind::StartOpenSlot:
            return QStringLiteral("startOpenSlot");
        case OuterSurfaceCutKind::EndOpenSlot:
            return QStringLiteral("endOpenSlot");
        case OuterSurfaceCutKind::ThroughSlot:
            return QStringLiteral("throughSlot");
        case OuterSurfaceCutKind::FullWrapStartCope:
            return QStringLiteral("fullWrapStartCope");
        case OuterSurfaceCutKind::FullWrapEndCope:
            return QStringLiteral("fullWrapEndCope");
        case OuterSurfaceCutKind::Unknown:
            return QStringLiteral("unknown");
    }
    return QStringLiteral("unknown");
}

struct OuterSurfaceCutStats {
    OuterSurfaceCutKind kind=OuterSurfaceCutKind::Unknown;
    bool touchesStart=false;
    bool touchesEnd=false;
    bool isClosed=false;
    bool usesOuterSurfaceOnly=false;
    int sourcePointCount=0;
    int outerCandidatePointCount=0;
    int droppedPointCount=0;
    double droppedPointRatio=0.0;
    bool classificationRejected=false;
    int chainCount=0;
    double sMinMm=0.0;
    double sMaxMm=0.0;
    double thetaMinRad=0.0;
    double thetaMaxRad=0.0;
    double thetaSpanRad=0.0;
    double maxSourceSegmentLengthMm=0.0;
    QStringList warnings;
};

struct MappedNotchLoop {
    QString id;
    QString sourceFeature;
    int tubeId=-1;
    int relatedTubeId=-1;
    QString reconstructionMode=QStringLiteral("legacyBoolean");
    ParametricEndCopeStats parametricStats;
    OuterSurfaceLaserPathStats laserPath;
    OuterSurfaceCutStats outerSurfaceCut;
    std::vector<ClassifiedNotchLoop> classifiedLoops;
    std::optional<MaterialNotchLoop> outerMaterialLoop;
    std::optional<MaterialNotchLoop> innerMaterialLoop;
    std::vector<gp_Pnt> bentPoints;
    std::vector<MaterialPoint> materialPoints;
    std::vector<gp_Pnt> straightPreviewPoints;
    int mappingFailureCount=0;
    double sMinMm=0;
    double sMaxMm=0;
    bool overlapsBend=false;
    bool cutToolCreated=false;
    bool booleanCutSucceeded=false;
    ShapeDiagnosticStats shapeAfterStats;
    QStringList overlapBendIds;
    QStringList warnings;
    QStringList cutWarnings;
};

struct NormalizedCut {
    QString id;
    CutNormalizationMode mode=CutNormalizationMode::NormalToTubeSurface;
    TopoDS_Shape cuttingTool;
    QStringList warnings;
};

enum class StraightNotchReconstructionMode { WallThicknessSolid, OuterSurfaceLaserPath };

enum class StraightPreviewGeometryMode {
    FacetedOuterSurface,
    AnalyticTrimmedCylinder
};

inline QString straightPreviewGeometryModeName(StraightPreviewGeometryMode mode) {
    switch (mode) {
        case StraightPreviewGeometryMode::FacetedOuterSurface:
            return QStringLiteral("facetedOuterSurface");
        case StraightPreviewGeometryMode::AnalyticTrimmedCylinder:
            return QStringLiteral("analyticTrimmedCylinder");
    }
    return QStringLiteral("facetedOuterSurface");
}

struct StraightExportOptions {
    bool writeStep=true;
    bool writeStl=false;
    bool writeReport=true;
    bool includeStepAnnotations=true;
    bool extractNotches=true;
    CutNormalizationMode cutNormalizationMode=CutNormalizationMode::NormalToTubeSurface;
    StraightNotchReconstructionMode notchReconstructionMode=StraightNotchReconstructionMode::OuterSurfaceLaserPath;
    StraightPreviewGeometryMode previewGeometryMode=StraightPreviewGeometryMode::AnalyticTrimmedCylinder;
    double notchSampleToleranceMm=0.25;
};

struct StraightExportResult {
    bool success=false;
    QStringList outputFiles;
    QStringList warnings;
    QString errorMessage;
};

struct StraightTubeReport {
    int tubeId=-1;
    QString tubeName;
    double outerDiameterMm=0;
    double wallThicknessMm=0;
    double developedLengthMm=0;
    QString cutNormalizationMode=QStringLiteral("normalToTubeSurface");
    QString bendCompensationMode=QStringLiteral("geometricOnly");
    QString previewGeometryMode=QStringLiteral("facetedOuterSurface");
    bool previewGeometryFallbackUsed=false;
    QStringList previewGeometryWarnings;
    bool camSafeStep=false;
    int camSafeFaceCount=0;
    int camSafeCylindricalSurfaceCount=0;
    QStringList camSafeWarnings;
    std::vector<BendZone> bendZones;
    std::vector<MappedNotchLoop> notches;
    ShapeDiagnosticStats finalShapeStats;
    QStringList warnings;
    QStringList outputFiles;
    QJsonObject toJson() const;
};
}
