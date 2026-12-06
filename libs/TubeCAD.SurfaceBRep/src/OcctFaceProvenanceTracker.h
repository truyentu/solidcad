// libs/TubeCAD.SurfaceBRep/src/OcctFaceProvenanceTracker.h
// Private Layer 2 helper: Tracks TopoDS_Face provenance across BRepBuilderAPI_Sewing & ShapeFix_Shape.
// STRICT LAYER PURITY: ZERO Qt, ZERO VTK.
#pragma once

#include <TubeCAD/SurfaceBRep/ISubDToBRepBridge.h>

#include <BRepBuilderAPI_Sewing.hxx>
#include <ShapeBuild_ReShape.hxx>
#include <TopoDS_Face.hxx>
#include <TopoDS_Shape.hxx>

#include <vector>

namespace TubeCAD::SurfaceBRep::Detail {

struct InputFaceProvenance {
    TopoDS_Face inputFace;
    int groupTag = 0;
    std::vector<int> baseFaceIds;
};

// Maps every face in finalShape (1-based TopTools_IndexedMapOfShape order) to its
// originating composite packedGroup & baseFaceIds, guaranteeing 100% faceCount coverage.
FaceProvenanceMap buildFaceProvenanceMap(
    const std::vector<InputFaceProvenance>& inputFaces,
    const BRepBuilderAPI_Sewing& sewer,
    const Handle(ShapeBuild_ReShape)& fixContext,
    const TopoDS_Shape& finalShape);

// Collects 1-based indices of faces failing BRepCheck_Analyzer for DiagnosticFallback highlighting.
std::vector<int> collectInvalidFaceIndices(const TopoDS_Shape& shape);

} // namespace TubeCAD::SurfaceBRep::Detail
