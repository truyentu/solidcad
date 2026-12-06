// libs/TubeCAD.Model/include/TubeCAD/Model/Documents/PartHistoryOps.h
#pragma once

#include <TubeCAD/Geometry/Math/Plane.h>
#include <TubeCAD/Model/Core/TopoRef.h>

#include <QString>
#include <vector>

namespace TubeCAD::Model {

class PartDocument;

enum class HistoryDiagSeverity {
    Warning = 0,
    Error = 1
};

struct FeatureRebuildDiagnostic {
    int featureId = -1;
    QString featureName;
    QString featureType;
    HistoryDiagSeverity severity = HistoryDiagSeverity::Error;
    QString code;
    QString message;
    int missingTopoRefCount = 0;
    std::vector<int> conflictingConstraintIds;
};

class PartHistoryOps {
public:
    // INS-SW-04 F01 / D03: Parent & Child dependency queries
    static std::vector<int> directParentsOf(const PartDocument& doc, int objectId);
    static std::vector<int> allDownstreamDependentsOf(const PartDocument& doc, int objectId);

    // INS-SW-04 F04 & F05 + Stage 2A: Edit Sketch Plane re-hosting + downstream rebuild
    static bool reattachSketchPlane(
        PartDocument& doc,
        int sketchId,
        const Geometry::Plane& newPlane,
        bool flipNormal,
        QString* outError = nullptr);

    static bool reattachSketchToReferencePlane(
        PartDocument& doc,
        int sketchId,
        int referencePlaneId,
        bool flipNormal,
        QString* outError = nullptr);

    static bool reattachSketchToSolidFace(
        PartDocument& doc,
        int sketchId,
        int hostFeatureId,
        const TopoRef& faceRef,
        bool flipNormal,
        QString* outError = nullptr);

    // INS-SW-04 F07: Collect What's Wrong rebuild errors & missing TopoRef warnings
    static std::vector<FeatureRebuildDiagnostic> collectWhatIsWrongDiagnostics(
        const PartDocument& doc);
};

} // namespace TubeCAD::Model
