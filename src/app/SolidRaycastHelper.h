/**
 * @file SolidRaycastHelper.h
 * @brief Exact OCCT B-Rep solid raycasting (Face/Cylinder/Cone/Edge/Vertex/ArcCenter) with TopLoc_Location awareness
 */

#pragma once

#include <TubeCAD/Model/Core/TopoRef.h>

#include <Eigen/Core>
#include <GeomAbs_SurfaceType.hxx>
#include <TopoDS_Edge.hxx>
#include <TopoDS_Face.hxx>
#include <TopoDS_Shape.hxx>
#include <TopoDS_Vertex.hxx>

#include <limits>

namespace TubeCAD::Model {
class FeatureShapeHistory;
}

namespace TubeCAD::AppShell {

struct BRepFaceRayHit {
    bool hit = false;
    double rayT = std::numeric_limits<double>::max();
    int domainKind = 0; // 0 = PartDocument Solid, 1 = TubeFrameAssembly Member
    int bodyId = -1;
    int featureOrMemberId = -1;
    int faceIndex = -1;
    TopoDS_Face face;
    GeomAbs_SurfaceType surfaceType = GeomAbs_OtherSurface;
    Eigen::Vector3d hitPointWorld = Eigen::Vector3d::Zero();
    Eigen::Vector3d normalOutwardWorld = Eigen::Vector3d::UnitZ();
    Eigen::Vector3d axisOriginWorld = Eigen::Vector3d::Zero(); // Cylinder / Cone axis origin
    Eigen::Vector3d axisDirWorld = Eigen::Vector3d::UnitZ();   // Cylinder / Cone unit axis direction
    double radiusMm = 0.0;                                     // Cylinder / Sphere radius
    TubeCAD::Model::TopoRef faceRef{};
};

struct BRepEdgeOrVertexRayHit {
    enum class Kind { None, Vertex, LinearEdge, CircularEdgeCenter, CurveEdge };
    bool hit = false;
    Kind kind = Kind::None;
    double rayT = std::numeric_limits<double>::max();
    double perpDistMm = std::numeric_limits<double>::max();
    int domainKind = 0;
    int bodyId = -1;
    int featureOrMemberId = -1;
    TopoDS_Edge edge;
    TopoDS_Vertex vertex;
    Eigen::Vector3d pointWorld = Eigen::Vector3d::Zero();
    Eigen::Vector3d dirWorld = Eigen::Vector3d::UnitZ();
    double curveParamNormalized = 0.5;
    double radiusMm = 0.0;
    TubeCAD::Model::TopoRef topoRef{};
};

bool raycastSolidBody(const TopoDS_Shape& shape,
                      const Eigen::Vector3d& origin,
                      const Eigen::Vector3d& dir,
                      double& outT,
                      Eigen::Vector3d& outPoint,
                      Eigen::Vector3d& outNormal);

bool raycastSolidBodyDetailed(const TopoDS_Shape& shape,
                              const Eigen::Vector3d& origin,
                              const Eigen::Vector3d& dir,
                              int bodyId,
                              int featureOrMemberId,
                              int domainKind,
                              const TubeCAD::Model::FeatureShapeHistory* shapeHistory,
                              BRepFaceRayHit& outHit);

bool raycastSolidEdgeOrVertex(const TopoDS_Shape& shape,
                              const Eigen::Vector3d& origin,
                              const Eigen::Vector3d& dir,
                              double maxPerpDistMm,
                              double maxOcclusionT,
                              int bodyId,
                              int featureOrMemberId,
                              int domainKind,
                              const TubeCAD::Model::FeatureShapeHistory* shapeHistory,
                              bool allowVertices,
                              bool allowEdges,
                              bool preferArcCenter,
                              BRepEdgeOrVertexRayHit& outHit);

} // namespace TubeCAD::AppShell
