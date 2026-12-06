#include "StraightSurfaceService.h"
#include <QJsonObject>

namespace TubeCAD::Export {

struct GateInput {
    bool datumConfirmedByUser = false;
    int unresolvedEdgeCount = 0;
    bool boundariesAmbiguous = false;
};

class StraightSurfaceGate {
public:
    void apply(StraightSurfaceOutput& output, const GateInput& input) const;
};

} // namespace TubeCAD::Export
