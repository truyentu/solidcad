// libs/TubeCAD.Workspace/include/TubeCAD/Workspace/BRepTopologyExtractor.h
// Layer 2 BRepNet-style Winged Half-Edge Topology Graph & Lossless Handle <-> TopoRef v2 Mapper (AD-02/AD-04, ZERO VTK/QtGui).
#pragma once

#include <TubeCAD/Model/Core/TopoRef.h>
#include <TubeCAD/Model/Documents/PartDocument.h>
#include <TubeCAD/Model/Transactions/CadTransaction.h>
#include <TubeCAD/Workspace/CadWorkspaceDocument.h>

#include <Eigen/Core>
#include <NCollection_DataMap.hxx>
#include <TopTools_ShapeMapHasher.hxx>
#include <TopoDS_Edge.hxx>
#include <TopoDS_Face.hxx>
#include <TopoDS_Shape.hxx>
#include <QJsonObject>
#include <QString>
#include <QStringList>

#include <map>
#include <optional>
#include <vector>

namespace TubeCAD::Workspace {

struct BRepFaceNode {
    QString id;                      // Deterministic handle, e.g. "B1.F1", "T1.F1"
    QString surfType;                // "Plane" | "Cylinder" | "Cone" | "Sphere" | "Torus" | "BSplineSurface" | "OtherSurface"
    Eigen::Vector3d normalOrAxis = Eigen::Vector3d::UnitZ();
    Eigen::Vector3d centroidMm = Eigen::Vector3d::Zero();
    Eigen::Vector3d samplePointMm = Eigen::Vector3d::Zero();
    double areaMm2 = 0.0;
    double radiusMm = 0.0;
    QString role;
    int innerLoops = 0;
    int sketchEntityId = -1;
    Model::TopoRef topoRef;

    QJsonObject toJson(int detailLevel = 1) const;
};

struct BRepEdgeNode {
    QString id;                      // Deterministic handle, e.g. "B1.E5", "T1.E2"
    QString curveType;               // "Line" | "Circle" | "Ellipse" | "BSplineCurve" | "OtherCurve"
    double lengthMm = 0.0;
    double radiusMm = 0.0;
    bool isClosed = false;
    Eigen::Vector3d centroidMm = Eigen::Vector3d::Zero();
    Eigen::Vector3d samplePointMm = Eigen::Vector3d::Zero();
    Eigen::Vector3d tangentOrAxis = Eigen::Vector3d::UnitX();
    Model::DihedralConvexity convexity = Model::DihedralConvexity::Unknown;
    double dihedralDeg = 180.0;      // Interior solid angle: 90=Convex 90°, 270=Concave 90°, 180=Smooth
    double normalAngleDeg = 0.0;     // Unsigned angle between adjacent face normals in [0, 180]
    QStringList adjacentFaceIds;     // ["B1.F1", "B1.F3"]
    Model::TopoRef topoRef;

    QJsonObject toJson(int detailLevel = 1) const;
};

struct BodyWingedGraph {
    QString handle;                  // "B1", "B2", "T1", "T2", "SM1"
    QString name;
    bool isTubeMember = false;
    bool isSheetMetal = false;
    int objectId = 0;
    int ownerFeatureId = -1;
    double volumeMm3 = 0.0;
    Eigen::Vector3d centerOfMassMm = Eigen::Vector3d::Zero();
    std::vector<BRepFaceNode> faces;
    std::vector<BRepEdgeNode> edges;

    QJsonObject toJson(int detailLevel = 1) const;
};

struct BRepTopologyReport {
    std::vector<BodyWingedGraph> entities;
    std::map<QString, Model::TopoRef> handleToTopoRef;

    std::optional<Model::TopoRef> lookupTopoRef(const QString& handle) const;
    QString lookupHandle(const Model::TopoRef& ref, const CadWorkspaceDocument& ws) const;
    const BodyWingedGraph* findEntity(const QString& handle) const;

    QJsonObject toJson(int detailLevel = 1) const;
};

struct EntityShapeLookup {
    TopoDS_Shape shape;
    bool hasClampViolation = false;
    NCollection_DataMap<TopoDS_Shape, QString, TopTools_ShapeMapHasher> faceShapeToHandle;
    NCollection_DataMap<TopoDS_Shape, QString, TopTools_ShapeMapHasher> edgeShapeToHandle;
    std::vector<TopoDS_Face> orderedFaces;
    std::vector<TopoDS_Edge> orderedEdges;
};

class BRepTopologyExtractor {
public:
    static BRepTopologyReport extract(const CadWorkspaceDocument& ws);
    static BRepTopologyReport extractWithShapeLookup(const CadWorkspaceDocument& ws,
                                                     std::vector<EntityShapeLookup>& outLookups);
    static BRepTopologyReport extractPartOnly(const Model::PartDocument& partDoc);

    // Resolves string handles ("B1.F1", "B1.E5") inside TopoRefSlot / TopoRefList params into lossless TopoRef v2.
    static bool resolveParamBagHandles(Model::ParamBag& bag,
                                       const BRepTopologyReport& topoReport,
                                       QString* errorOut = nullptr);

    static bool resolveTransactionHandles(Model::CadTransaction& tx,
                                          const CadWorkspaceDocument& ws,
                                          QString* errorOut = nullptr);
};

} // namespace TubeCAD::Workspace
