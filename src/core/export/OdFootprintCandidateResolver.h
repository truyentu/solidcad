#pragma once

#include "CutterContourSectionBuilder.h"
#include "OuterSurfaceCutTopology.h"
#include "OuterSurfaceLaserPathBuilder.h"

#include <core/occt/RollCageProject.h>

#include <optional>
#include <vector>

namespace TubeCAD::Export {

enum class OdFootprintCandidateSource {
    CutExtrudeOdSection,
    OdBoundaryLoop,
    BoundaryLoop,
    LegacyLoop
};

QString odFootprintCandidateSourceName(OdFootprintCandidateSource source);

struct OdFootprintCandidate {
    QString featureKey;
    QString notchId;
    QString sourceLoopId;
    OdFootprintCandidateSource source = OdFootprintCandidateSource::LegacyLoop;
    MaterialNotchLoop materialLoop;
    OuterSurfaceCutResult cutTopology;
    OuterSurfaceLaserPathResult laserPath;
    int sourcePointCount = 0;
    int mappedPointCount = 0;
    int mappingFailureCount = 0;
    double maxSegmentLengthMm = 0.0;
    bool fromSketchFallback = false;
    bool denseGeometryLoopAvailable = false;
    bool valid = false;
    int score = 0;
    QStringList warnings;
};

struct OdFootprintResolverInput {
    QString featureKey;
    QString notchId;
    std::optional<TubeCutExtrudeIntent> cutExtrude;
    std::vector<NotchLoop> loops;
    DevelopedCenterline centerline;
    double outerRadiusMm = 0.0;
    double innerRadiusMm = 0.0;
    double developedLengthMm = 0.0;
    int sampleCount = 384;
};

struct OdFootprintResolverResult {
    bool success = false;
    OdFootprintCandidate selected;
    std::vector<OdFootprintCandidate> candidates;
    QStringList warnings;
};

class OdFootprintCandidateResolver {
public:
    OdFootprintResolverResult resolve(const OdFootprintResolverInput& input) const;
};

} // namespace TubeCAD::Export
