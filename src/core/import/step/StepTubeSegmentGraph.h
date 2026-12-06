#pragma once

#include "StepBendRecognizer.h"
#include <core/tube/ToleranceProfile.h>
#include <core/tube/TubeReferenceTypes.h>

namespace TubeCAD::Import {

struct SegmentChainResult {
    std::vector<TubeCAD::Tube::ReferenceSegment> orderedSegments;
    double totalLengthMm = 0.0;
    bool success = false;
    bool ambiguous = false;
    QString errorMessage;
    QStringList warnings;
};

class StepTubeSegmentGraph {
public:
    SegmentChainResult build(
        const TubeRecognitionResult& recognition,
        const TubeCAD::Tube::ToleranceProfile& tol) const;
};

} // namespace TubeCAD::Import
