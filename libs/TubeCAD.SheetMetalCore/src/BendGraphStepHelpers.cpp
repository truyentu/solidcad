// libs/TubeCAD.SheetMetalCore/src/BendGraphStepHelpers.cpp
// Internal STEP I/O and planar/cylindrical face extraction helpers for BendGraphUnfolder.
// STRICT LAYER PURITY: ZERO VTK, ZERO QtWidgets, ZERO QtGui.
#include "BendGraphStepHelpers.h"
#include "SheetMetalOcctHelpers.h"

#include <BRepAdaptor_Curve.hxx>
#include <BRepAdaptor_Surface.hxx>
#include <BRepBndLib.hxx>
#include <BRepGProp.hxx>
#include <BRepTools.hxx>
#include <BRepTools_WireExplorer.hxx>
#include <BRep_Tool.hxx>
#include <GProp_GProps.hxx>
#include <GeomAbs_CurveType.hxx>
#include <GeomAbs_SurfaceType.hxx>
#include <Interface_Static.hxx>
#include <STEPControl_Reader.hxx>
#include <STEPControl_Writer.hxx>
#include <Standard_Failure.hxx>
#include <TopAbs_Orientation.hxx>
#include <TopExp.hxx>
#include <TopExp_Explorer.hxx>
#include <TopTools_IndexedDataMapOfShapeListOfShape.hxx>
#include <TopTools_IndexedMapOfShape.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Edge.hxx>
#include <TopoDS_Vertex.hxx>
#include <TopoDS_Wire.hxx>
#include <gp_Cylinder.hxx>
#include <gp_Pln.hxx>

#include <Eigen/Geometry>

#include <algorithm>
#include <cmath>
#include <limits>
#include <mutex>

namespace TubeCAD::SheetMetalCore::detail {

namespace {

std::mutex& stepIoMutex() {
    static std::mutex m;
    return m;
}

Eigen::Vector3d toEig(const gp_Pnt& p) { return Eigen::Vector3d(p.X(), p.Y(), p.Z()); }
Eigen::Vector3d toEig(const gp_Dir& d) { return Eigen::Vector3d(d.X(), d.Y(), d.Z()); }

} // namespace

TopoDS_Shape readStepFileMm(const QString& path, QString* errorOut) {
    std::lock_guard<std::mutex> lock(stepIoMutex());
    try {
        Interface_Static::SetCVal("xstep.cascade.unit", "MM");
        STEPControl_Reader reader;
        const IFSelect_ReturnStatus status = reader.ReadFile(path.toLocal8Bit().constData());
        if (status != IFSelect_RetDone) {
            if (errorOut) *errorOut = QStringLiteral("ERR_STEP_READ_FAILED");
            return {};
        }
        reader.TransferRoots();
        const TopoDS_Shape shape = reader.OneShape();
        if (shape.IsNull()) {
            if (errorOut) *errorOut = QStringLiteral("ERR_STEP_EMPTY");
            return {};
        }
        return shape;
    } catch (const Standard_Failure& ex) {
        if (errorOut) *errorOut = QString::fromLatin1(ex.GetMessageString() ? ex.GetMessageString() : "STEP error");
        return {};
    }
}

bool writeStepFileMm(const TopoDS_Shape& shape, const QString& path, QString* errorOut) {
    if (shape.IsNull()) {
        if (errorOut) *errorOut = QStringLiteral("ERR_NULL_SHAPE");
        return false;
    }
    std::lock_guard<std::mutex> lock(stepIoMutex());
    try {
        Interface_Static::SetCVal("write.step.unit", "MM");
        STEPControl_Writer writer;
        writer.Transfer(shape, STEPControl_AsIs);
        const IFSelect_ReturnStatus status = writer.Write(path.toLocal8Bit().constData());
        if (status != IFSelect_RetDone) {
            if (errorOut) *errorOut = QStringLiteral("ERR_STEP_WRITE_FAILED");
            return false;
        }
        return true;
    } catch (const Standard_Failure& ex) {
        if (errorOut) *errorOut = QString::fromLatin1(ex.GetMessageString() ? ex.GetMessageString() : "STEP error");
        return false;
    }
}

void extractStepPlanarAndCylFaces(const TopoDS_Shape& shape,
                                  const std::set<int>& excludedFaces,
                                  std::vector<StepPlanarFace>& outPlanar,
                                  std::vector<StepCylFace>& outCyls) {
    outPlanar.clear();
    outCyls.clear();
    TopTools_IndexedMapOfShape faceMap;
    TopExp::MapShapes(shape, TopAbs_FACE, faceMap);

    for (int fi = 1; fi <= faceMap.Extent(); ++fi) {
        if (excludedFaces.count(fi) > 0) continue;
        const TopoDS_Face face = TopoDS::Face(faceMap(fi));
        if (face.IsNull()) continue;

        BRepAdaptor_Surface surf(face, Standard_True);
        const GeomAbs_SurfaceType st = surf.GetType();
        if (st == GeomAbs_Plane) {
            GProp_GProps sp;
            BRepGProp::SurfaceProperties(face, sp);
            const double area = std::abs(sp.Mass());
            if (!std::isfinite(area) || area < 1.0) continue;

            const gp_Pln pln = surf.Plane();
            Eigen::Vector3d n = toEig(pln.Axis().Direction()).normalized();
            if (face.Orientation() == TopAbs_REVERSED) n = -n;
            const Eigen::Vector3d uA = toEig(pln.XAxis().Direction()).normalized();
            const Eigen::Vector3d vA = n.cross(uA).normalized();
            const Eigen::Vector3d org = toEig(pln.Location());

            double uMin = std::numeric_limits<double>::max(), uMax = std::numeric_limits<double>::lowest();
            double vMin = std::numeric_limits<double>::max(), vMax = std::numeric_limits<double>::lowest();
            for (TopExp_Explorer ve(face, TopAbs_VERTEX); ve.More(); ve.Next()) {
                const Eigen::Vector3d p = toEig(BRep_Tool::Pnt(TopoDS::Vertex(ve.Current())));
                const Eigen::Vector3d rel = p - org;
                const double u = rel.dot(uA);
                const double v = rel.dot(vA);
                uMin = std::min(uMin, u); uMax = std::max(uMax, u);
                vMin = std::min(vMin, v); vMax = std::max(vMax, v);
            }

            StepPlanarFace pf;
            pf.faceIndex = fi;
            pf.face = face;
            pf.origin = org;
            pf.outwardNormal = n;
            pf.centroid = toEig(sp.CentreOfMass());
            pf.areaMm2 = area;
            pf.uAxis = uA;
            pf.vAxis = vA;
            pf.uSpanMm = std::max(0.0, uMax - uMin);
            pf.vSpanMm = std::max(0.0, vMax - vMin);
            pf.minDimMm = std::min(pf.uSpanMm, pf.vSpanMm);
            pf.maxDimMm = std::max(pf.uSpanMm, pf.vSpanMm);
            pf.effWidthMm = std::min(pf.minDimMm, 2.0 * pf.areaMm2 / std::max(1.0, pf.maxDimMm));
            outPlanar.push_back(std::move(pf));
        } else if (st == GeomAbs_Cylinder) {
            const gp_Cylinder cyl = surf.Cylinder();
            double u1 = 0.0, u2 = 0.0, v1 = 0.0, v2 = 0.0;
            BRepTools::UVBounds(face, u1, u2, v1, v2);
            const double angDeg = std::abs(u2 - u1) * kRadToDeg;
            const double axLen = std::abs(v2 - v1);
            if (angDeg < 5.0 || axLen < 0.5 || cyl.Radius() <= 0.05) continue;

            GProp_GProps csp;
            BRepGProp::SurfaceProperties(face, csp);
            StepCylFace cf;
            cf.faceIndex = fi;
            cf.axisOrigin = toEig(cyl.Location());
            cf.axisDir = toEig(cyl.Axis().Direction()).normalized();
            cf.axisStart3D = cf.axisOrigin + v1 * cf.axisDir;
            cf.axisEnd3D = cf.axisOrigin + v2 * cf.axisDir;
            cf.centroid3D = toEig(csp.CentreOfMass());
            cf.radiusMm = cyl.Radius();
            cf.axialLengthMm = axLen;
            cf.angleDeg = angDeg;
            BRepBndLib::AddOptimal(face, cf.box3D, Standard_True, Standard_False);
            outCyls.push_back(std::move(cf));
        }
    }
}

void buildFaceAdjacencyMap(const TopoDS_Shape& shape,
                           std::vector<std::set<int>>& outAdjByFace1Based) {
    TopTools_IndexedMapOfShape faceMap;
    TopExp::MapShapes(shape, TopAbs_FACE, faceMap);
    outAdjByFace1Based.assign(static_cast<size_t>(faceMap.Extent() + 1), {});

    TopTools_IndexedDataMapOfShapeListOfShape edgeFaces;
    TopExp::MapShapesAndAncestors(shape, TopAbs_EDGE, TopAbs_FACE, edgeFaces);
    for (int ei = 1; ei <= edgeFaces.Extent(); ++ei) {
        const TopTools_ListOfShape& flist = edgeFaces(ei);
        std::vector<int> ids;
        for (TopTools_ListIteratorOfListOfShape it(flist); it.More(); it.Next()) {
            const int fIdx = faceMap.FindIndex(it.Value());
            if (fIdx > 0) ids.push_back(fIdx);
        }
        for (size_t a = 0; a < ids.size(); ++a) {
            for (size_t b = a + 1U; b < ids.size(); ++b) {
                outAdjByFace1Based[static_cast<size_t>(ids[a])].insert(ids[b]);
                outAdjByFace1Based[static_cast<size_t>(ids[b])].insert(ids[a]);
            }
        }
    }
}

namespace {

double pointToLineDist(const Eigen::Vector3d& p, const Eigen::Vector3d& linePt, const Eigen::Vector3d& lineDir) {
    const Eigen::Vector3d v = p - linePt;
    return (v - v.dot(lineDir) * lineDir).norm();
}

bool boxesNear3D(const Bnd_Box& a, const Bnd_Box& b, double padMm) {
    if (a.IsVoid() || b.IsVoid()) return false;
    double ax0, ay0, az0, ax1, ay1, az1;
    double bx0, by0, bz0, bx1, by1, bz1;
    a.Get(ax0, ay0, az0, ax1, ay1, az1);
    b.Get(bx0, by0, bz0, bx1, by1, bz1);
    return ax0 <= bx1 + padMm && ax1 + padMm >= bx0 &&
           ay0 <= by1 + padMm && ay1 + padMm >= by0 &&
           az0 <= bz1 + padMm && az1 + padMm >= bz0;
}

} // namespace

std::vector<StepBendBridge> detectCoaxialBendBridges(
    const std::vector<StepCylFace>& cyls,
    const std::vector<StepWallPair>& walls,
    const std::vector<std::set<int>>& faceAdj,
    const std::map<int, int>& faceToWall,
    double detectedT) {
    // Group coaxial cylinders that share the same axis (within 0.08 mm)
    struct AxisCluster {
        Eigen::Vector3d origin = Eigen::Vector3d::Zero();
        Eigen::Vector3d dir = Eigen::Vector3d::UnitZ();
        std::vector<size_t> members;
    };
    std::vector<AxisCluster> clusters;
    for (size_t i = 0; i < cyls.size(); ++i) {
        bool placed = false;
        for (auto& cl : clusters) {
            if (std::abs(cl.dir.dot(cyls[i].axisDir)) >= 0.998 &&
                pointToLineDist(cyls[i].axisOrigin, cl.origin, cl.dir) <= 0.12) {
                cl.members.push_back(i);
                placed = true;
                break;
            }
        }
        if (!placed) {
            AxisCluster nc;
            nc.origin = cyls[i].axisOrigin;
            nc.dir = cyls[i].axisDir;
            nc.members.push_back(i);
            clusters.push_back(std::move(nc));
        }
    }

    std::vector<StepBendBridge> bridges;
    std::set<std::pair<int, int>> connectedWallPairs;

    for (const auto& cl : clusters) {
        // Find inner & outer radius pair differing by detectedT
        double rIn = -1.0;
        double rOut = -1.0;
        double axLen = 0.0;
        double angDeg = 0.0;
        double minS = std::numeric_limits<double>::max();
        double maxS = std::numeric_limits<double>::lowest();
        Eigen::Vector3d sumCentroid = Eigen::Vector3d::Zero();
        Bnd_Box clusterBox;
        std::vector<int> cylFaceIds;

        for (size_t a = 0; a < cl.members.size(); ++a) {
            const auto& ca = cyls[cl.members[a]];
            cylFaceIds.push_back(ca.faceIndex);
            if (!ca.box3D.IsVoid()) clusterBox.Add(ca.box3D);
            axLen = std::max(axLen, ca.axialLengthMm);
            angDeg = std::max(angDeg, ca.angleDeg);
            sumCentroid += ca.centroid3D;
            const double sA = (ca.axisStart3D - cl.origin).dot(cl.dir);
            const double sB = (ca.axisEnd3D - cl.origin).dot(cl.dir);
            minS = std::min({minS, sA, sB});
            maxS = std::max({maxS, sA, sB});
            for (size_t b = a + 1U; b < cl.members.size(); ++b) {
                const auto& cb = cyls[cl.members[b]];
                if (std::abs(std::abs(ca.radiusMm - cb.radiusMm) - detectedT) <= 0.10) {
                    const double candIn = std::min(ca.radiusMm, cb.radiusMm);
                    const double candOut = std::max(ca.radiusMm, cb.radiusMm);
                    if (rIn < 0.0 || candIn < rIn) {
                        rIn = candIn;
                        rOut = candOut;
                    }
                }
            }
        }
        if (rIn <= 0.0) continue;

        // 1. Collect walls via 1-hop & 2-hop topological face adjacency (bridges 0.002 mm overlap strips)
        std::set<int> adjWalls;
        for (int fIdx : cylFaceIds) {
            if (fIdx <= 0 || static_cast<size_t>(fIdx) >= faceAdj.size()) continue;
            for (int nb1 : faceAdj[static_cast<size_t>(fIdx)]) {
                auto it1 = faceToWall.find(nb1);
                if (it1 != faceToWall.end()) {
                    adjWalls.insert(it1->second);
                } else if (nb1 > 0 && static_cast<size_t>(nb1) < faceAdj.size()) {
                    for (int nb2 : faceAdj[static_cast<size_t>(nb1)]) {
                        auto it2 = faceToWall.find(nb2);
                        if (it2 != faceToWall.end()) adjWalls.insert(it2->second);
                    }
                }
            }
        }

        // 2. Filter or supplement by exact geometric tangency + 3D box proximity
        std::vector<int> tangentWalls;
        for (size_t wi = 0; wi < walls.size(); ++wi) {
            const auto& w = walls[wi];
            if (std::abs(w.planeNormal.dot(cl.dir)) > 0.03) continue;
            const double d0 = std::abs((cl.origin - w.planeOrigin).dot(w.planeNormal));
            const double d1 = std::abs((cl.origin - (w.planeOrigin + w.thicknessMm * w.planeNormal)).dot(w.planeNormal));
            const bool distMatches = (std::abs(std::min(d0, d1) - rIn) <= 0.20) &&
                                     (std::abs(std::max(d0, d1) - rOut) <= 0.20);
            if (!distMatches) continue;
            if (!boxesNear3D(w.box3D, clusterBox, 1.5)) continue;
            tangentWalls.push_back(static_cast<int>(wi));
        }

        // Prefer walls that are BOTH topologically adjacent and geometrically tangent
        std::vector<int> chosen;
        for (int wi : tangentWalls) {
            if (adjWalls.count(wi) > 0) chosen.push_back(wi);
        }
        if (chosen.size() < 2U) chosen = tangentWalls;
        if (chosen.size() < 2U && adjWalls.size() >= 2U) {
            chosen.assign(adjWalls.begin(), adjWalls.end());
        }
        if (chosen.size() < 2U) continue;

        const int wA = chosen[0];
        const int wB = chosen[1];
        const std::pair<int, int> key{std::min(wA, wB), std::max(wA, wB)};
        if (connectedWallPairs.count(key) > 0) continue;
        connectedWallPairs.insert(key);

        auto nTowardAxis = [&](const StepWallPair& w) -> Eigen::Vector3d {
            const double s = (cl.origin - w.centroid).dot(w.planeNormal);
            return (s >= 0.0) ? w.planeNormal : -w.planeNormal;
        };
        const Eigen::Vector3d nToA = nTowardAxis(walls[static_cast<size_t>(wA)]);
        const Eigen::Vector3d nToB = nTowardAxis(walls[static_cast<size_t>(wB)]);
        const double dotN = std::clamp(nToA.dot(nToB), -1.0, 1.0);
        const double bendAng = std::acos(dotN) * kRadToDeg;
        const double effAng = (bendAng > 1.0) ? bendAng : angDeg;

        StepBendBridge br;
        br.wallA = wA;
        br.wallB = wB;
        br.insideRadiusMm = rIn;
        br.bendAngleDeg = effAng;
        br.bendLineLengthMm = (maxS > minS + 1e-4) ? (maxS - minS) : axLen;
        br.axisOrigin = cl.origin;
        br.axisDir = cl.dir;
        br.axisStart3D = (maxS > minS + 1e-4) ? (cl.origin + minS * cl.dir) : cl.origin;
        br.axisEnd3D = (maxS > minS + 1e-4) ? (cl.origin + maxS * cl.dir) : (cl.origin + axLen * cl.dir);
        br.cylMidPt3D = sumCentroid / static_cast<double>(cl.members.size());
        br.isBendUp = true;
        bridges.push_back(std::move(br));
    }

    return bridges;
}

void extractFacePolys2D(const TopoDS_Face& face,
                        const Geometry::Plane& plane,
                        int hostFlangeId,
                        Poly2D& outOuterCCW,
                        std::vector<CutOpening2D>& outInnerCuts) {
    outOuterCCW.clear();
    outInnerCuts.clear();
    if (face.IsNull()) return;

    auto wireToPoly = [&](const TopoDS_Wire& wire) -> Poly2D {
        Poly2D poly;
        for (BRepTools_WireExplorer we(wire, face); we.More(); we.Next()) {
            const TopoDS_Edge edge = we.Current();
            BRepAdaptor_Curve curve(edge);
            const double f = curve.FirstParameter();
            const double l = curve.LastParameter();
            const bool rev = (we.Orientation() == TopAbs_REVERSED);
            const int segs = (curve.GetType() == GeomAbs_Line) ? 1 : 12;
            for (int k = 0; k < segs; ++k) {
                const double t = static_cast<double>(k) / static_cast<double>(segs);
                const double u = rev ? (l - t * (l - f)) : (f + t * (l - f));
                const gp_Pnt p = curve.Value(u);
                const auto uv = plane.toLocal2D(Geometry::Point3(p.X(), p.Y(), p.Z()));
                const Vec2 pt{uv.first, uv.second};
                if (poly.empty() || vLen(vSub(pt, poly.back())) > 1e-4) {
                    poly.push_back(pt);
                }
            }
        }
        if (poly.size() >= 2U && vLen(vSub(poly.front(), poly.back())) <= 1e-4) {
            poly.pop_back();
        }
        return poly;
    };

    const TopoDS_Wire outerW = BRepTools::OuterWire(face);
    if (!outerW.IsNull()) {
        outOuterCCW = ensureCCW(wireToPoly(outerW));
    }
    int cutId = 1;
    for (TopExp_Explorer we(face, TopAbs_WIRE); we.More(); we.Next()) {
        const TopoDS_Wire w = TopoDS::Wire(we.Current());
        if (w.IsSame(outerW)) continue;
        Poly2D inner = ensureCW(wireToPoly(w));
        if (inner.size() < 3U) continue;
        double x0 = 1e30, x1 = -1e30, y0 = 1e30, y1 = -1e30;
        for (const Vec2& p : inner) {
            x0 = std::min(x0, p.x); x1 = std::max(x1, p.x);
            y0 = std::min(y0, p.y); y1 = std::max(y1, p.y);
        }
        CutOpening2D op;
        op.id = cutId++;
        op.hostFlangeId = hostFlangeId;
        op.kind = CutOpeningKind::Polygon;
        op.center = {0.5 * (x0 + x1), 0.5 * (y0 + y1)};
        op.lengthMm = x1 - x0;
        op.widthMm = y1 - y0;
        op.contourCW = std::move(inner);
        outInnerCuts.push_back(std::move(op));
    }
}

} // namespace TubeCAD::SheetMetalCore::detail
