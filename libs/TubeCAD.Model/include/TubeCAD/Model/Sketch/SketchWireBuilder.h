// libs/TubeCAD.Model/include/TubeCAD/Model/Sketch/SketchWireBuilder.h
#pragma once

#include <TubeCAD/Geometry/Math/Plane.h>
#include <TubeCAD/Model/Sketch/ClosedProfileFinder.h>

#include <TopoDS_Edge.hxx>
#include <TopoDS_Face.hxx>
#include <TopoDS_Shape.hxx>
#include <TopoDS_Wire.hxx>

#include <utility>
#include <vector>

namespace TubeCAD::Model {

class Sketch;

struct BuiltProfileFace {
    TopoDS_Face face;
    int profileIndex = 0;
    int outerAnchorEntityId = -1;
    std::vector<std::pair<TopoDS_Edge, int>> edgeSketchIds;
};

/**
 * @brief Builds OCCT 3D wires and multi-hole planar faces from 2D sketch profiles.
 *
 * Maps every 2D (u, v) coordinate strictly through plane.toWorld3D(u, v) and
 * gp_Ax2(O, N, U) with zero XY / z = 0 assumptions (Spec 10 §2.1), while
 * preserving per-edge sourceEntityId provenance for TopoRef v2.
 */
class SketchWireBuilder {
public:
    static TopoDS_Wire buildWireFromEdges(const Geometry::Plane& plane,
                                          const std::vector<ProfileEdge2D>& edges);

    static TopoDS_Wire buildRawWire(const Sketch& sketch);

    static TopoDS_Face buildFaceFromProfile(const Geometry::Plane& plane,
                                            const SketchProfile& profile);

    static BuiltProfileFace buildFaceWithProvenance(const Geometry::Plane& plane,
                                                    const SketchProfile& profile);

    static std::vector<TopoDS_Face> buildAllFaces(const Sketch& sketch);

    static std::vector<BuiltProfileFace> buildAllFacesWithProvenance(const Sketch& sketch);

    static TopoDS_Shape buildAllProfileFaces(const Sketch& sketch);
};

} // namespace TubeCAD::Model
