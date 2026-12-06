// libs/TubeCAD.Model/include/TubeCAD/Model/Sketch/SketchHostSupport.h
#pragma once

#include <TubeCAD/Geometry/Math/Plane.h>
#include <TubeCAD/Model/Core/TopoRef.h>

#include <QString>
#include <TopoDS_Face.hxx>

#include <array>

namespace TubeCAD::Model {

class PartDocument;

enum class SketchHostKind {
    FreePlane = 0,
    ReferencePlane = 1,
    SolidFace = 2
};

struct SketchHostSupport {
    SketchHostKind kind = SketchHostKind::FreePlane;
    int referencePlaneId = 0;
    int hostFeatureId = -1;
    TopoRef faceRef{};
    bool flipNormal = false;
    std::array<double, 3> refNormalWorld = {0.0, 0.0, 1.0};
    std::array<double, 3> refUAxisWorld = {1.0, 0.0, 0.0};
    std::array<double, 2> originOffsetLocal2D = {0.0, 0.0};

    bool isParametric() const noexcept { return kind != SketchHostKind::FreePlane; }
};

class SketchHostSupportOps {
public:
    static bool extractPlanarFaceCenterAndNormal(
        const TopoDS_Face& face,
        Geometry::Point3& outCenter,
        Geometry::Vector3& outOutwardNormal);

    static Geometry::Plane transportPlaneFrame(
        const Geometry::Point3& newAnchorWorld,
        const Geometry::Vector3& newNormalWorld,
        const std::array<double, 3>& refNormalWorld,
        const std::array<double, 3>& refUAxisWorld,
        const std::array<double, 2>& originOffsetLocal2D);

    static SketchHostSupport buildReferencePlaneSupport(
        int referencePlaneId,
        const Geometry::Plane& refPlaneGeom,
        const Geometry::Plane& currentSketchPlane,
        bool preserveExistingOffset,
        bool flipNormal,
        Geometry::Plane& outInitialPlane);

    static bool buildSolidFaceSupport(
        int hostFeatureId,
        const TopoRef& faceRef,
        const TopoDS_Face& resolvedFace,
        const Geometry::Plane& currentSketchPlane,
        bool preserveExistingFrameIfAligned,
        bool flipNormal,
        SketchHostSupport& outSupport,
        Geometry::Plane& outInitialPlane);

    static TopoResolveResult evaluateHostPlane(
        const SketchHostSupport& support,
        const PartDocument* doc,
        Geometry::Plane& outPlane);
};

} // namespace TubeCAD::Model
