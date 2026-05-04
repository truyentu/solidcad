#pragma once

#include "SolidWorksTubePayload.h"

#include <core/occt/RollCageProject.h>
#include <TopoDS_Shape.hxx>

#include <optional>

namespace TubeCAD::Import::SolidWorks {

class SolidWorksTubePayloadConverter {
public:
    std::optional<TubeMember> toTubeMember(const SolidWorksTubePayload& payload,
                                           const TopoDS_Shape& trimmedShape,
                                           QString& errorMessage) const;
};

} // namespace TubeCAD::Import::SolidWorks
