// libs/TubeCAD.SurfaceBRep/src/OcctCadDeleteAndKnit.cpp
// Layer 2 headless OCCT Delete-and-Knit with WARN_CAD_MATCH_GAP guard (GB-SF-05).
// STRICT LAYER PURITY: ZERO Qt, ZERO VTK, EIGEN_MPL2_ONLY.

#include <TubeCAD/SurfaceBRep/OcctCadBoundaryMatcher.h>
#include <TubeCAD/SurfaceBRep/SurfaceBRepOps.h>

#include <BRepAdaptor_Curve.hxx>
#include <BRepBuilderAPI_MakeSolid.hxx>
#include <BRepBuilderAPI_MakeVertex.hxx>
#include <BRepBuilderAPI_Sewing.hxx>
#include <BRepCheck_Analyzer.hxx>
#include <BRepExtrema_DistShapeShape.hxx>
#include <BRep_Builder.hxx>
#include <BRep_Tool.hxx>
#include <Standard_Failure.hxx>
#include <TopExp.hxx>
#include <TopExp_Explorer.hxx>
#include <TopTools_IndexedDataMapOfShapeListOfShape.hxx>
#include <TopTools_MapOfShape.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Compound.hxx>
#include <TopoDS_Shell.hxx>
#include <TopoDS_Solid.hxx>
#include <gp_Pnt.hxx>

#include <algorithm>
#include <cmath>
#include <limits>
#include <vector>

namespace TubeCAD::SurfaceBRep {

namespace {

std::vector<TopoDS_Edge> collectFreeBoundaryEdges(const TopoDS_Shape& shape)
{
    std::vector<TopoDS_Edge> edges;
    if (shape.IsNull()) return edges;
    TopTools_IndexedDataMapOfShapeListOfShape e2f;
    TopExp::MapShapesAndAncestors(shape, TopAbs_EDGE, TopAbs_FACE, e2f);
    for (int i = 1; i <= e2f.Extent(); ++i) {
        const TopoDS_Edge e = TopoDS::Edge(e2f.FindKey(i));
        if (!e.IsNull() && !BRep_Tool::Degenerated(e) && e2f.FindFromIndex(i).Extent() == 1) {
            edges.push_back(e);
        }
    }
    return edges;
}

std::vector<Eigen::Vector3d> sampleEdgePoints3D(const TopoDS_Edge& e)
{
    std::vector<Eigen::Vector3d> pts;
    try {
        BRepAdaptor_Curve c(e);
        const double t0 = c.FirstParameter();
        const double t1 = c.LastParameter();
        static constexpr double kFracs[3] = {0.1, 0.5, 0.9};
        pts.reserve(3);
        for (double f : kFracs) {
            const gp_Pnt p = c.Value(t0 + (t1 - t0) * f);
            pts.emplace_back(p.X(), p.Y(), p.Z());
        }
    } catch (const Standard_Failure&) {
    }
    return pts;
}

Eigen::Vector3d edgeMidpoint3D(const TopoDS_Edge& e)
{
    const auto pts = sampleEdgePoints3D(e);
    return pts.size() >= 2ULL ? pts[1] : Eigen::Vector3d::Zero();
}

std::vector<TopoDS_Edge> collectSeamOpeningEdges(const TopoDS_Shape& hostShape,
                                                 const TopTools_MapOfShape& delSet)
{
    std::vector<TopoDS_Edge> seamEdges;
    TopTools_IndexedDataMapOfShapeListOfShape hostE2F;
    TopExp::MapShapesAndAncestors(hostShape, TopAbs_EDGE, TopAbs_FACE, hostE2F);
    for (int i = 1; i <= hostE2F.Extent(); ++i) {
        const TopoDS_Edge e = TopoDS::Edge(hostE2F.FindKey(i));
        if (e.IsNull() || BRep_Tool::Degenerated(e)) continue;
        bool touchesDeleted = false;
        bool touchesKept = false;
        const TopTools_ListOfShape& faces = hostE2F.FindFromIndex(i);
        for (TopTools_ListOfShape::Iterator it(faces); it.More(); it.Next()) {
            if (delSet.Contains(it.Value())) touchesDeleted = true;
            else touchesKept = true;
        }
        if (touchesDeleted && touchesKept) {
            seamEdges.push_back(e);
        }
    }
    return seamEdges;
}

void measureEdgeSetGap(const std::vector<TopoDS_Edge>& srcEdges,
                       const std::vector<TopoDS_Edge>& dstEdges,
                       double tolMm,
                       double& ioMaxGapMm,
                       std::vector<Eigen::Vector3d>& ioGapLocations)
{
    if (srcEdges.empty() || dstEdges.empty()) return;
    for (const auto& se : srcEdges) {
        const auto pts = sampleEdgePoints3D(se);
        for (const auto& pt : pts) {
            const TopoDS_Shape vtx = BRepBuilderAPI_MakeVertex(gp_Pnt(pt.x(), pt.y(), pt.z())).Vertex();
            double minD = std::numeric_limits<double>::infinity();
            for (const auto& de : dstEdges) {
                BRepExtrema_DistShapeShape dist(vtx, de);
                dist.Perform();
                if (dist.IsDone() && dist.Value() < minD) minD = dist.Value();
            }
            if (std::isfinite(minD) && minD > tolMm) {
                ioMaxGapMm = std::max(ioMaxGapMm, minD);
                ioGapLocations.push_back(pt);
            }
        }
    }
}

int countShells(const TopoDS_Shape& shape)
{
    int n = 0;
    for (TopExp_Explorer sExp(shape, TopAbs_SHELL); sExp.More(); sExp.Next()) ++n;
    return n;
}

} // namespace

DeleteAndKnitResult OcctCadBoundaryMatcher::deleteAndKnit(
    const TopoDS_Shape& hostShape,
    const std::vector<TopoDS_Face>& facesToDelete,
    const TopoDS_Shape& replacementShape,
    const DeleteAndKnitOptions& opts)
{
    DeleteAndKnitResult res;
    if (hostShape.IsNull() || replacementShape.IsNull()) {
        res.errorMessage = "deleteAndKnit requires non-null hostShape and replacementShape.";
        return res;
    }
    try {
        TopTools_MapOfShape delSet;
        for (const auto& f : facesToDelete) if (!f.IsNull()) delSet.Add(f);

        const int hostShellCount = countShells(hostShape);
        BRep_Builder bld;
        TopoDS_Compound keptComp;
        bld.MakeCompound(keptComp);
        BRepBuilderAPI_Sewing sewer(opts.sewingToleranceMm);
        sewer.SetNonManifoldMode(Standard_False);

        int keptFaces = 0, repFaces = 0;
        for (TopExp_Explorer fExp(hostShape, TopAbs_FACE); fExp.More(); fExp.Next()) {
            const TopoDS_Face f = TopoDS::Face(fExp.Current());
            if (delSet.Contains(f)) continue;
            bld.Add(keptComp, f);
            sewer.Add(f);
            keptFaces++;
        }
        for (TopExp_Explorer fExp(replacementShape, TopAbs_FACE); fExp.More(); fExp.Next()) {
            sewer.Add(TopoDS::Face(fExp.Current()));
            repFaces++;
        }
        if (keptFaces == 0 || repFaces == 0) {
            res.errorMessage = "deleteAndKnit has empty kept host faces or empty replacement faces.";
            return res;
        }

        const auto repFreeEdges = collectFreeBoundaryEdges(replacementShape);
        const auto hostFreeEdges = collectFreeBoundaryEdges(keptComp);
        const auto seamOpeningEdges = collectSeamOpeningEdges(hostShape, delSet);
        const auto& seamTargets = seamOpeningEdges.empty() ? hostFreeEdges : seamOpeningEdges;

        // Sample 3 points (0.1, 0.5, 0.9) along every seam opening edge to catch tilted or corner-gapped patches
        measureEdgeSetGap(seamTargets, repFreeEdges, opts.sewingToleranceMm, res.maxGapMm, res.gapLocations3D);
        if (opts.makeSolidIfClosed) {
            measureEdgeSetGap(repFreeEdges, hostFreeEdges, opts.sewingToleranceMm, res.maxGapMm, res.gapLocations3D);
        }

        sewer.Perform();
        const TopoDS_Shape sewed = sewer.SewedShape();
        const int sewedShellCount = sewed.IsNull() ? 0 : countShells(sewed);
        const int freeEdges = sewed.IsNull() ? 1 : SurfaceBRepOps::countFreeEdges(sewed);

        bool seamUnclosed = false;
        if (!sewed.IsNull() && !opts.makeSolidIfClosed) {
            TopTools_IndexedDataMapOfShapeListOfShape sewedE2F;
            TopExp::MapShapesAndAncestors(sewed, TopAbs_EDGE, TopAbs_FACE, sewedE2F);
            for (const auto& se : seamOpeningEdges) {
                const TopoDS_Shape mapped = sewer.IsModifiedSubShape(se) ? sewer.ModifiedSubShape(se) : TopoDS_Shape(se);
                bool foundEdge = false;
                for (TopExp_Explorer eExp(mapped, TopAbs_EDGE); eExp.More(); eExp.Next()) {
                    foundEdge = true;
                    const TopoDS_Edge me = TopoDS::Edge(eExp.Current());
                    if (BRep_Tool::Degenerated(me)) continue;
                    if (!sewedE2F.Contains(me) || sewedE2F.FindFromKey(me).Extent() < 2) {
                        seamUnclosed = true;
                        res.gapLocations3D.push_back(edgeMidpoint3D(me));
                    }
                }
                if (!foundEdge) {
                    seamUnclosed = true;
                    res.gapLocations3D.push_back(edgeMidpoint3D(se));
                }
            }
            const bool hasLooseFace = TopExp_Explorer(sewed, TopAbs_FACE, TopAbs_SHELL).More() == Standard_True;
            if (sewedShellCount == 0 || (hostShellCount <= 1 && sewedShellCount > 1) || hasLooseFace) {
                seamUnclosed = true;
            }
        }

        const bool closedModeFail = opts.makeSolidIfClosed && (freeEdges > 0 || sewedShellCount != 1);
        const bool openModeFail = !opts.makeSolidIfClosed && seamUnclosed;
        if (sewed.IsNull() || closedModeFail || openModeFail || res.maxGapMm > opts.sewingToleranceMm) {
            if (!sewed.IsNull() && res.gapLocations3D.empty()) {
                for (const auto& fe : collectFreeBoundaryEdges(sewed)) {
                    res.gapLocations3D.push_back(edgeMidpoint3D(fe));
                }
            }
            res.hasGapWarning = true;
            res.diagnosticCode = "WARN_CAD_MATCH_GAP";
            res.errorMessage = "WARN_CAD_MATCH_GAP: Open seam gap exceeds sewingToleranceMm; refusing to force invalid Solid/Shell.";
            return res;
        }

        TopoDS_Shape finalShape = sewed;
        if (opts.makeSolidIfClosed) {
            TopExp_Explorer sExp(sewed, TopAbs_SHELL);
            if (!sExp.More()) {
                res.hasGapWarning = true;
                res.diagnosticCode = "WARN_CAD_MATCH_GAP";
                res.errorMessage = "deleteAndKnit produced no closed shell.";
                return res;
            }
            TopoDS_Shell shell = TopoDS::Shell(sExp.Current());
            shell.Closed(Standard_True);
            BRepBuilderAPI_MakeSolid solidMaker(shell);
            if (!solidMaker.IsDone()) {
                res.hasGapWarning = true;
                res.diagnosticCode = "WARN_CAD_MATCH_GAP";
                res.errorMessage = "BRepBuilderAPI_MakeSolid failed after sewing.";
                return res;
            }
            TopoDS_Solid solid = solidMaker.Solid();
            if (SurfaceBRepOps::computeVolumeMm3(solid) < 0.0) solid.Reverse();
            finalShape = solid;
            res.isSolid = true;
        }

        res.isBRepValid = (BRepCheck_Analyzer(finalShape).IsValid() == Standard_True);
        if (!res.isBRepValid) {
            res.hasGapWarning = true;
            res.diagnosticCode = "WARN_CAD_MATCH_GAP";
            res.isSolid = false;
            res.errorMessage = "Knitted shape failed BRepCheck_Analyzer.";
            return res;
        }
        res.resultShape = finalShape;
        res.ok = true;
        return res;
    } catch (const Standard_Failure& ex) {
        res.hasGapWarning = true;
        res.diagnosticCode = "WARN_CAD_MATCH_GAP";
        res.errorMessage = std::string("OCCT deleteAndKnit failure: ") +
                           (ex.GetMessageString() ? ex.GetMessageString() : "unknown");
        return res;
    }
}

} // namespace TubeCAD::SurfaceBRep
