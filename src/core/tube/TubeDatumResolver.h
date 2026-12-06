#pragma once

#include "TubeReferenceTypes.h"

#include <QStringList>

namespace TubeCAD::Tube {

struct DatumOptions {
    int preferredDatumEndIndex = -1;
    double maxEndMiterAngleDeg = 60.0;
};

struct DatumResult {
    TubeDatum datum;
    // Chain theo đầu được chọn; caller dùng cùng chain này cho YBC và mapping.
    std::vector<ReferenceSegment> orderedSegments;
    bool success = false;
    QString errorMessage;
    QStringList warnings;
};

class TubeDatumResolver {
public:
    DatumResult resolve(const std::vector<ReferenceSegment>& orderedSegments,
                        double outerRadiusMm,
                        const DatumOptions& options = {}) const;
};

} // namespace TubeCAD::Tube
