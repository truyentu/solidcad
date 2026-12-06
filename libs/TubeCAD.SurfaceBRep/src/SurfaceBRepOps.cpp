// libs/TubeCAD.SurfaceBRep/src/SurfaceBRepOps.cpp
// Layer 2 headless OCCT Boolean Cut, Crease Fillet, and STEP MM round-trip operations.

#include <TubeCAD/SurfaceBRep/SurfaceBRepOps.h>

#include <BRepAdaptor_Surface.hxx>
#include <BRepAlgoAPI_Cut.hxx>
#include <BRepCheck_Analyzer.hxx>
#include <BRepFilletAPI_MakeFillet.hxx>
#include <BRepGProp.hxx>
#include <BRepLProp_SLProps.hxx>
#include <BRepPrimAPI_MakeCylinder.hxx>
#include <BRep_Tool.hxx>
#include <ChFiDS_ErrorStatus.hxx>
#include <GProp_GProps.hxx>
#include <Geom2d_Curve.hxx>
#include <Interface_Static.hxx>
#include <STEPControl_Controller.hxx>
#include <STEPControl_Reader.hxx>
#include <STEPControl_Writer.hxx>
#include <Standard_Failure.hxx>
#include <TopExp.hxx>
#include <TopTools_IndexedDataMapOfShapeListOfShape.hxx>
#include <TopTools_IndexedMapOfShape.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Edge.hxx>
#include <TopoDS_Face.hxx>
#include <TopoDS_Vertex.hxx>
#include <gp_Ax2.hxx>
#include <gp_Dir.hxx>
#include <gp_Pnt.hxx>
#include <gp_Pnt2d.hxx>

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <mutex>
#include <sstream>
#include <unordered_map>

namespace TubeCAD::SurfaceBRep {

namespace {

constexpr double kRadToDeg = 180.0 / 3.14159265358979323846;

const char* chfiStatusName(ChFiDS_ErrorStatus st)
{
    switch (st) {
        case ChFiDS_Ok: return "ChFiDS_Ok";
        case ChFiDS_Error: return "ChFiDS_Error";
        case ChFiDS_WalkingFailure: return "ChFiDS_WalkingFailure";
        case ChFiDS_StartsolFailure: return "ChFiDS_StartsolFailure";
        case ChFiDS_TwistedSurface: return "ChFiDS_TwistedSurface";
        default: return "ChFiDS_Unknown";
    }
}

std::mutex& stepUnitMutex()
{
    static std::mutex mtx;
    return mtx;
}

struct ScopedStepUnitGuard {
    std::string prev;
    ScopedStepUnitGuard()
    {
        const char* cur = Interface_Static::CVal("write.step.unit");
        prev = cur ? cur : "MM";
    }
    ~ScopedStepUnitGuard()
    {
        Interface_Static::SetCVal("write.step.unit", prev.c_str());
    }
};

bool faceNormalAtEdgeParam(const TopoDS_Edge& edge,
                           const TopoDS_Face& face,
                           double tParam,
                           Eigen::Vector3d& outNormal)
{
    Standard_Real first = 0.0, last = 0.0;
    Handle(Geom2d_Curve) pcurve = BRep_Tool::CurveOnSurface(edge, face, first, last);
    if (pcurve.IsNull()) return false;
    const gp_Pnt2d uv = pcurve->Value(first + tParam * (last - first));
    BRepLProp_SLProps props(BRepAdaptor_Surface(face, Standard_False), uv.X(), uv.Y(), 1, 1e-7);
    if (!props.IsNormalDefined()) return false;
    gp_Dir n = props.Normal();
    if (face.Orientation() == TopAbs_REVERSED) n.Reverse();
    outNormal = Eigen::Vector3d(n.X(), n.Y(), n.Z()).normalized();
    return outNormal.allFinite();
}

double edgeMaxDihedralDeg(const TopoDS_Edge& edge,
                          const TopoDS_Face& f1,
                          const TopoDS_Face& f2)
{
    static constexpr double kSamples[5] = {0.15, 0.325, 0.5, 0.675, 0.85};
    double maxAng = 0.0;
    bool gotAny = false;
    for (double t : kSamples) {
        Eigen::Vector3d n1, n2;
        if (!faceNormalAtEdgeParam(edge, f1, t, n1)) continue;
        if (!faceNormalAtEdgeParam(edge, f2, t, n2)) continue;
        const double d = std::clamp(n1.dot(n2), -1.0, 1.0);
        maxAng = std::max(maxAng, std::acos(d) * kRadToDeg);
        gotAny = true;
    }
    return gotAny ? maxAng : -1.0;
}

} // namespace

double SurfaceBRepOps::computeVolumeMm3(const TopoDS_Shape& shape)
{
    if (shape.IsNull()) return 0.0;
    try {
        GProp_GProps props;
        const Standard_Real gkErr = BRepGProp::VolumePropertiesGK(
            shape, props, 1e-4, Standard_False, Standard_False, Standard_False, Standard_False);
        if (gkErr >= 0.0 && std::isfinite(props.Mass())) {
            return props.Mass();
        }
        GProp_GProps fallback;
        BRepGProp::VolumeProperties(shape, fallback);
        return fallback.Mass();
    } catch (const Standard_Failure&) {
        return 0.0;
    }
}

int SurfaceBRepOps::countFaces(const TopoDS_Shape& shape)
{
    if (shape.IsNull()) return 0;
    TopTools_IndexedMapOfShape faceMap;
    TopExp::MapShapes(shape, TopAbs_FACE, faceMap);
    return faceMap.Extent();
}

int SurfaceBRepOps::countFreeEdges(const TopoDS_Shape& shape)
{
    if (shape.IsNull()) return -1;
    TopTools_IndexedDataMapOfShapeListOfShape edgeToFaces;
    TopExp::MapShapesAndAncestors(shape, TopAbs_EDGE, TopAbs_FACE, edgeToFaces);
    int freeCount = 0;
    for (int i = 1; i <= edgeToFaces.Extent(); ++i) {
        const TopoDS_Edge& e = TopoDS::Edge(edgeToFaces.FindKey(i));
        if (BRep_Tool::Degenerated(e)) continue;
        if (edgeToFaces.FindFromIndex(i).Extent() < 2) freeCount++;
    }
    return freeCount;
}

BooleanCutResult SurfaceBRepOps::cutThroughCylindricalHoles(
    const TopoDS_Shape& solidShape,
    const std::vector<CylinderHoleSpec>& holes,
    double fuzzyTolMm)
{
    BooleanCutResult res;
    if (solidShape.IsNull() || holes.empty()) {
        res.errorMessage = "Empty solid shape or empty hole specification.";
        return res;
    }

    res.volumeBeforeMm3 = computeVolumeMm3(solidShape);
    TopoDS_Shape current = solidShape;
    try {
        for (size_t i = 0; i < holes.size(); ++i) {
            const auto& h = holes[i];
            if (h.diameterMm <= 1e-4 || h.halfLengthMm <= 1e-4 || h.axisDir.norm() <= 1e-9) {
                res.errorMessage = "Invalid cylinder hole parameters at index " + std::to_string(i);
                return res;
            }
            const Eigen::Vector3d dir = h.axisDir.normalized();
            const Eigen::Vector3d base = h.origin - h.halfLengthMm * dir;
            const gp_Ax2 ax(gp_Pnt(base.x(), base.y(), base.z()), gp_Dir(dir.x(), dir.y(), dir.z()));
            BRepPrimAPI_MakeCylinder cylMaker(ax, 0.5 * h.diameterMm, 2.0 * h.halfLengthMm);
            cylMaker.Build();
            if (!cylMaker.IsDone()) {
                res.errorMessage = "Failed to build cutter cylinder " + std::to_string(i);
                return res;
            }

            BRepAlgoAPI_Cut cutter(current, cylMaker.Shape());
            cutter.SetFuzzyValue(fuzzyTolMm);
            cutter.Build();
            if (!cutter.IsDone() || cutter.Shape().IsNull()) {
                res.errorMessage = "BRepAlgoAPI_Cut failed for hole " + std::to_string(i);
                return res;
            }
            current = cutter.Shape();
        }

        res.resultShape = current;
        res.volumeAfterMm3 = computeVolumeMm3(current);
        res.actualRemovedVolumeMm3 = res.volumeBeforeMm3 - res.volumeAfterMm3;
        res.isBRepValid = (BRepCheck_Analyzer(current).IsValid() == Standard_True);
        res.ok = res.isBRepValid && (res.actualRemovedVolumeMm3 > 1e-3);
        if (!res.ok && res.errorMessage.empty()) {
            res.errorMessage = res.isBRepValid
                ? "Cut did not remove volume (NO_INTERSECTION)."
                : "Result of BRepAlgoAPI_Cut failed BRepCheck_Analyzer.";
        }
    } catch (const Standard_Failure& ex) {
        res.errorMessage = std::string("OCCT Cut Standard_Failure: ") +
            (ex.GetMessageString() ? ex.GetMessageString() : "unknown");
    }
    return res;
}

CreaseFilletResult SurfaceBRepOps::filletSharpCreaseEdges(
    const TopoDS_Shape& solidShape,
    double filletRadiusMm,
    double minDihedralAngleDeg,
    bool onlyLargestRimLoop)
{
    CreaseFilletResult res;
    if (solidShape.IsNull() || filletRadiusMm <= 1e-4) {
        res.errorMessage = "Invalid solid shape or fillet radius.";
        return res;
    }

    try {
        TopTools_IndexedDataMapOfShapeListOfShape edgeToFaces;
        TopExp::MapShapesAndAncestors(solidShape, TopAbs_EDGE, TopAbs_FACE, edgeToFaces);

        std::vector<TopoDS_Edge> sharpEdges;
        for (int i = 1; i <= edgeToFaces.Extent(); ++i) {
            const TopoDS_Edge edge = TopoDS::Edge(edgeToFaces.FindKey(i));
            if (BRep_Tool::Degenerated(edge)) continue;
            const TopTools_ListOfShape& fl = edgeToFaces.FindFromIndex(i);
            if (fl.Extent() != 2) continue;
            if (edgeMaxDihedralDeg(edge, TopoDS::Face(fl.First()), TopoDS::Face(fl.Last())) >= minDihedralAngleDeg) {
                sharpEdges.push_back(edge);
            }
        }
        res.candidateSharpEdgeCount = static_cast<int>(sharpEdges.size());
        if (sharpEdges.empty()) {
            res.errorMessage = "No sharp crease edges found above threshold angle.";
            return res;
        }

        std::vector<TopoDS_Edge> targetEdges = sharpEdges;
        if (onlyLargestRimLoop && sharpEdges.size() > 1ULL) {
            // Isolate the single largest ~90-deg flat-rim crease loop without jumping onto vertical wall edges
            std::vector<TopoDS_Edge> rimCandidates;
            for (const auto& e : sharpEdges) {
                const TopTools_ListOfShape& fl = edgeToFaces.FindFromKey(e);
                if (fl.Extent() != 2) continue;
                const double ang = edgeMaxDihedralDeg(e, TopoDS::Face(fl.First()), TopoDS::Face(fl.Last()));
                if (ang >= 55.0 && ang <= 130.0) rimCandidates.push_back(e);
            }
            if (rimCandidates.empty()) rimCandidates = sharpEdges;

            struct EdgeGeom {
                Eigen::Vector3d p1, p2, dir;
                double len = 0.0;
            };
            std::vector<EdgeGeom> geoms(rimCandidates.size());
            for (size_t i = 0; i < rimCandidates.size(); ++i) {
                TopoDS_Vertex v1, v2;
                TopExp::Vertices(rimCandidates[i], v1, v2);
                const gp_Pnt q1 = BRep_Tool::Pnt(v1), q2 = BRep_Tool::Pnt(v2);
                geoms[i].p1 = {q1.X(), q1.Y(), q1.Z()};
                geoms[i].p2 = {q2.X(), q2.Y(), q2.Z()};
                const Eigen::Vector3d d = geoms[i].p2 - geoms[i].p1;
                geoms[i].len = d.norm();
                if (geoms[i].len > 1e-9) geoms[i].dir = d / geoms[i].len;
                else geoms[i].dir.setZero();
            }

            std::vector<bool> vis(rimCandidates.size(), false);
            std::vector<size_t> bestComp;
            double bestLen = 0.0;
            for (size_t i = 0; i < rimCandidates.size(); ++i) {
                if (vis[i]) continue;
                std::vector<size_t> comp = {i};
                double compLen = geoms[i].len;
                vis[i] = true;
                for (size_t q = 0; q < comp.size(); ++q) {
                    const size_t u = comp[q];
                    for (size_t v = 0; v < rimCandidates.size(); ++v) {
                        if (vis[v]) continue;
                        // Determine shared vertex and check tangent continuity (avoid 90-deg vertical jumps)
                        int touchMode = 0;
                        if ((geoms[u].p2 - geoms[v].p1).norm() < 1e-2) touchMode = 1;
                        else if ((geoms[u].p2 - geoms[v].p2).norm() < 1e-2) touchMode = 2;
                        else if ((geoms[u].p1 - geoms[v].p2).norm() < 1e-2) touchMode = 3;
                        else if ((geoms[u].p1 - geoms[v].p1).norm() < 1e-2) touchMode = 4;
                        if (touchMode == 0) continue;
                        const double cosTurn = (touchMode == 1 || touchMode == 3)
                            ? geoms[u].dir.dot(geoms[v].dir)
                            : -geoms[u].dir.dot(geoms[v].dir);
                        if (cosTurn < 0.25) continue; // reject ~90 deg vertical wall turns
                        vis[v] = true;
                        comp.push_back(v);
                        compLen += geoms[v].len;
                    }
                }
                if (compLen > bestLen) {
                    bestLen = compLen;
                    bestComp.swap(comp);
                }
            }
            targetEdges.clear();
            for (size_t idx : bestComp) targetEdges.push_back(rimCandidates[idx]);
            res.candidateSharpEdgeCount = static_cast<int>(targetEdges.size());
        }

        BRepFilletAPI_MakeFillet batchFillet(solidShape);
        for (const auto& e : targetEdges) batchFillet.Add(filletRadiusMm, e);

        // Snapshot contour -> edges mapping BEFORE Build() because OCCT ChFi3d may nullify spines on failed contours!
        std::unordered_map<int, std::vector<TopoDS_Edge>> contourEdges;
        for (const auto& e : targetEdges) {
            const int ic = batchFillet.Contour(e);
            if (ic > 0) contourEdges[ic].push_back(e);
        }

        batchFillet.Build();
        if (batchFillet.IsDone() && !batchFillet.Shape().IsNull() &&
            BRepCheck_Analyzer(batchFillet.Shape()).IsValid() == Standard_True) {
            res.resultShape = batchFillet.Shape();
            res.isBRepValid = true;
            res.filletedEdgeCount = static_cast<int>(targetEdges.size());
            res.ok = true;
            return res;
        }

        {
            std::ostringstream msg;
            const int nFaulty = batchFillet.NbFaultyContours();
            msg << "Batch BRepFilletAPI_MakeFillet failed on " << targetEdges.size()
                << " rim edges (preBuildContours=" << contourEdges.size()
                << ", faultyContours=" << nFaulty
                << ", faultyVertices=" << batchFillet.NbFaultyVertices() << ")";
            const int nSafeContours = batchFillet.NbContours();
            for (int fc = 1; fc <= std::min(nFaulty, 5); ++fc) {
                const int ic = batchFillet.FaultyContour(fc);
                const auto cit = contourEdges.find(ic);
                const int nCE = (cit != contourEdges.end()) ? static_cast<int>(cit->second.size()) : 0;
                const char* stName = (ic >= 1 && ic <= nSafeContours)
                    ? chfiStatusName(batchFillet.StripeStatus(ic))
                    : "ChFiDS_NullSpine";
                msg << " [contour#" << ic << ":" << stName << ",nEdges=" << nCE << "]";
                if (cit != contourEdges.end()) {
                    for (int ej = 0; ej < std::min(nCE, 10); ++ej) {
                        const TopoDS_Edge& fe = cit->second[static_cast<size_t>(ej)];
                        if (fe.IsNull()) continue;
                        TopoDS_Vertex v1, v2;
                        TopExp::Vertices(fe, v1, v2);
                        if (v1.IsNull() || v2.IsNull()) continue;
                        const gp_Pnt q1 = BRep_Tool::Pnt(v1), q2 = BRep_Tool::Pnt(v2);
                        double dih = -1.0;
                        if (edgeToFaces.Contains(fe)) {
                            const TopTools_ListOfShape& fl = edgeToFaces.FindFromKey(fe);
                            if (fl.Extent() == 2) {
                                dih = edgeMaxDihedralDeg(fe, TopoDS::Face(fl.First()), TopoDS::Face(fl.Last()));
                            }
                        }
                        std::ostringstream eoss;
                        eoss << "FaultyContour#" << ic << " Edge " << (ej + 1) << "/" << nCE
                             << " len=" << q1.Distance(q2) << "mm dih=" << dih
                             << "deg p1=(" << q1.X() << "," << q1.Y() << "," << q1.Z() << ")"
                             << " status=" << stName;
                        res.edgeFailureLogs.push_back(eoss.str());
                    }
                }
            }
            res.errorMessage = msg.str();
        }

        // Safe contour-level pass/fail probe using our pre-build edge snapshot (zero post-failure OCCT spine deref)
        int probedContours = 0;
        for (const auto& kv : contourEdges) {
            if (kv.second.empty() || probedContours >= 8) continue;
            probedContours++;
            const int nCE = static_cast<int>(kv.second.size());
            try {
                BRepFilletAPI_MakeFillet probe(solidShape);
                probe.Add(filletRadiusMm, kv.second.front());
                probe.Build();
                if (probe.IsDone() && !probe.Shape().IsNull() &&
                    BRepCheck_Analyzer(probe.Shape()).IsValid() == Standard_True) {
                    res.filletedEdgeCount += nCE;
                } else {
                    res.failedEdgeCount += nCE;
                }
            } catch (const Standard_Failure&) {
                res.failedEdgeCount += nCE;
            }
        }
    } catch (const Standard_Failure& ex) {
        res.errorMessage = std::string("OCCT Fillet Standard_Failure: ") +
            (ex.GetMessageString() ? ex.GetMessageString() : "unknown");
    }
    return res;
}

StepRoundTripResult SurfaceBRepOps::exportAndVerifyStepRoundTrip(
    const TopoDS_Shape& shape,
    const std::string& stepFilePath)
{
    StepRoundTripResult res;
    if (shape.IsNull() || stepFilePath.empty()) {
        res.errorMessage = "Null shape or empty STEP output path.";
        return res;
    }

    try {
        res.exportedBRepValid = (BRepCheck_Analyzer(shape).IsValid() == Standard_True);
        res.volumeBeforeMm3 = computeVolumeMm3(shape);

        std::lock_guard<std::mutex> lock(stepUnitMutex());
        STEPControl_Controller::Init();
        ScopedStepUnitGuard guard;
        Interface_Static::SetCVal("write.step.unit", "MM");

        STEPControl_Writer writer;
        if (writer.Transfer(shape, STEPControl_AsIs) != IFSelect_RetDone) {
            res.errorMessage = "STEPControl_Writer::Transfer failed.";
            return res;
        }
        if (writer.Write(stepFilePath.c_str()) != IFSelect_RetDone) {
            res.errorMessage = "STEPControl_Writer::Write failed: " + stepFilePath;
            return res;
        }

        res.fileSizeBytes = static_cast<size_t>(std::filesystem::file_size(stepFilePath));

        STEPControl_Reader reader;
        if (reader.ReadFile(stepFilePath.c_str()) != IFSelect_RetDone) {
            res.errorMessage = "STEPControl_Reader::ReadFile failed.";
            return res;
        }
        reader.TransferRoots();
        res.reimportedShape = reader.OneShape();
        if (res.reimportedShape.IsNull()) {
            res.errorMessage = "STEPControl_Reader produced null shape.";
            return res;
        }

        res.reimportedBRepValid = (BRepCheck_Analyzer(res.reimportedShape).IsValid() == Standard_True);
        res.volumeAfterMm3 = computeVolumeMm3(res.reimportedShape);
        if (std::abs(res.volumeBeforeMm3) > 1e-9) {
            res.relativeVolumeError = std::abs(res.volumeAfterMm3 - res.volumeBeforeMm3) /
                                      std::abs(res.volumeBeforeMm3);
        }
        res.ok = res.exportedBRepValid && res.reimportedBRepValid && (res.fileSizeBytes > 0ULL);
    } catch (const Standard_Failure& ex) {
        res.errorMessage = std::string("OCCT STEP Standard_Failure: ") +
            (ex.GetMessageString() ? ex.GetMessageString() : "unknown");
    } catch (const std::exception& ex) {
        res.errorMessage = std::string("STEP exception: ") + ex.what();
    }
    return res;
}

} // namespace TubeCAD::SurfaceBRep
