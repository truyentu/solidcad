// libs/TubeCAD.Model/include/TubeCAD/Model/Core/SolidEdgeSelector.h
#pragma once

#include <TubeCAD/Model/Core/TopoRef.h>

#include <Eigen/Core>
#include <TopoDS_Edge.hxx>
#include <TopoDS_Face.hxx>
#include <TopoDS_Shape.hxx>

#include <vector>

namespace TubeCAD::Model {

class FeatureShapeHistory;

struct PickedEdgeHit {
    bool valid = false;
    int edgeIndex1Based = -1;
    TopoDS_Edge edge;
    Eigen::Vector3d closestPointOnEdge = Eigen::Vector3d::Zero();
    double rayDistanceMm = 1e9;
    double rayParamT = 1e9;
};

struct ConcentricSnapHit {
    bool valid = false;
    Eigen::Vector3d centerWorld = Eigen::Vector3d::Zero();
    Eigen::Vector3d axisWorld = Eigen::Vector3d::UnitZ();
    double radiusMm = 0.0;
};

class SolidEdgeSelector {
public:
    static PickedEdgeHit pickClosestEdgeAlongRay(
        const TopoDS_Shape& solidShape,
        const Eigen::Vector3d& rayOrigin,
        const Eigen::Vector3d& rayUnitDir,
        double maxRayDistanceMm = 3.5);

    static std::vector<TopoDS_Edge> collectTangentEdgeChain(
        const TopoDS_Shape& solidShape,
        const TopoDS_Edge& seedEdge,
        double maxAngleDiffDeg = 2.0);

    static DihedralConvexity classifyEdgeConvexity(
        const TopoDS_Shape& ownerShape,
        const TopoDS_Edge& edge);

    static TopoRef captureEdgeRef(
        int bodyId,
        int creatorFeatureId,
        const TopoDS_Edge& edge);

    static TopoRef captureEdgeRef(
        int bodyId,
        int creatorFeatureId,
        const TopoDS_Edge& edge,
        const TopoDS_Shape& ownerShape,
        const FeatureShapeHistory* history = nullptr);

    static void enrichEdgeRefFromShape(
        TopoRef& ref,
        const TopoDS_Shape& ownerShape,
        const FeatureShapeHistory* history = nullptr);

    static TopoResolveResult resolveEdge(
        const TopoRef& ref,
        const TopoDS_Shape& currentShape,
        const FeatureShapeHistory* history = nullptr);

    static ConcentricSnapHit findConcentricCenterNearPoint(
        const TopoDS_Shape& solidShape,
        const Eigen::Vector3d& pickPointWorld,
        double snapRadiusMm = 8.0);
};

} // namespace TubeCAD::Model
