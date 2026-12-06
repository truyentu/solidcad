#pragma once

#include "StepBendRecognizer.h"
#include <core/tube/ToleranceProfile.h>
#include <core/tube/TubeReferenceTypes.h>

#include <TopoDS_Edge.hxx>
#include <TopoDS_Face.hxx>

namespace TubeCAD::Import {

enum class OdEdgeRole {
    MaterialBoundary,
    InternalJunction,
    PeriodicSeam,
    Unresolved
};

struct OdEdgeRecord {
    int edgeIndex = -1;
    TopoDS_Edge edge;
    TopoDS_Face sourceFace;
    int sourceFaceIndex = -1;
    OdEdgeRole role = OdEdgeRole::Unresolved;
    QString reason;
};

struct SourceBoundaryFeature {
    QString id;
    std::vector<int> edgeIndices;
    std::vector<int> sourceFaceIndices;
    bool touchesChainStart = false;
    bool touchesChainEnd = false;
    QStringList warnings;
};

struct OdBoundaryResult {
    std::vector<OdEdgeRecord> edges;
    std::vector<SourceBoundaryFeature> features;
    int unresolvedEdgeCount = 0;
    bool success = false;
    bool ambiguous = false;
    QString errorMessage;
    QStringList warnings;
};

class OdBoundaryExtractor {
public:
    OdBoundaryResult extract(
        const TubeRecognitionResult& recognition,
        const std::vector<TubeCAD::Tube::ReferenceSegment>& segments,
        const TubeCAD::Tube::ToleranceProfile& tol) const;
};

} // namespace TubeCAD::Import
