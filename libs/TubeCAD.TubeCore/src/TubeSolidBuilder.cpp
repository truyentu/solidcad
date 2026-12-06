// libs/TubeCAD.TubeCore/src/TubeSolidBuilder.cpp
#include <TubeCAD/TubeCore/TubeSolidBuilder.h>
#include <TubeCAD/TubeCore/TubeFeatureHistory.h>
#include <TubeCAD/TubeCore/TubeSectionProfileBuilder.h>

#include <BRepAlgoAPI_Cut.hxx>
#include <BRepBuilderAPI_Copy.hxx>
#include <BRepBuilderAPI_MakeEdge.hxx>
#include <BRepBuilderAPI_MakeWire.hxx>
#include <BRepBuilderAPI_TransitionMode.hxx>
#include <BRepCheck_Analyzer.hxx>
#include <BRepGProp.hxx>
#include <BRepOffsetAPI_MakePipeShell.hxx>
#include <BRepPrimAPI_MakeCylinder.hxx>
#include <GC_MakeArcOfCircle.hxx>
#include <GProp_GProps.hxx>
#include <ShapeFix_Shape.hxx>
#include <Standard_Failure.hxx>
#include <TopAbs_ShapeEnum.hxx>
#include <TopExp_Explorer.hxx>
#include <TopTools_ListOfShape.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Edge.hxx>
#include <TopoDS_Wire.hxx>
#include <gp_Ax2.hxx>
#include <gp_Circ.hxx>
#include <gp_Dir.hxx>
#include <gp_Pnt.hxx>

#include <algorithm>
#include <cmath>
#include <vector>

namespace TubeCAD::TubeCore {

namespace {

constexpr double kInnerEndExtendMm = 10.0;
constexpr double kEdgeMinLenMm = 1e-4;

gp_Pnt toOcctPnt(const Eigen::Vector3d& v) noexcept
{
    return gp_Pnt(v.x(), v.y(), v.z());
}

gp_Dir toOcctDir(const Eigen::Vector3d& v)
{
    return gp_Dir(v.x(), v.y(), v.z());
}

bool hasSolid(const TopoDS_Shape& shape)
{
    if (shape.IsNull()) return false;
    TopExp_Explorer exp(shape, TopAbs_SOLID);
    return exp.More() == Standard_True;
}

TopoDS_Shape extractLargestSolid(const TopoDS_Shape& shape)
{
    if (shape.IsNull()) return TopoDS_Shape();
    if (shape.ShapeType() == TopAbs_SOLID) return shape;

    TopoDS_Shape best;
    double bestVol = -1.0;
    for (TopExp_Explorer exp(shape, TopAbs_SOLID); exp.More(); exp.Next()) {
        const TopoDS_Shape cand = exp.Current();
        const double vol = TubeSolidBuilder::computeSolidVolumeMm3(cand);
        if (vol > bestVol) {
            bestVol = vol;
            best = cand;
        }
    }
    return best;
}

bool validateOrFixSolid(TopoDS_Shape& shape)
{
    try {
        TopoDS_Shape solid = extractLargestSolid(shape);
        if (!solid.IsNull() &&
            BRepCheck_Analyzer(solid).IsValid() == Standard_True &&
            TubeSolidBuilder::computeSolidVolumeMm3(solid) > 1e-6) {
            shape = solid;
            return true;
        }
        if (shape.IsNull()) return false;

        ShapeFix_Shape fixer(shape);
        fixer.SetPrecision(1e-4);
        fixer.SetMaxTolerance(1e-2);
        fixer.Perform();
        TopoDS_Shape fixed = extractLargestSolid(fixer.Shape());
        if (!fixed.IsNull() &&
            BRepCheck_Analyzer(fixed).IsValid() == Standard_True &&
            TubeSolidBuilder::computeSolidVolumeMm3(fixed) > 1e-6) {
            shape = fixed;
            return true;
        }
    } catch (const Standard_Failure&) {
        return false;
    }
    return false;
}

bool makeCylinderSolid(const Eigen::Vector3d& start,
                       const Eigen::Vector3d& dir,
                       double radiusMm,
                       double lengthMm,
                       TopoDS_Shape& outShape,
                       QString& err)
{
    if (radiusMm <= 1e-4 || lengthMm <= 1e-4) {
        err = QStringLiteral("Cylinder radius and length must be strictly positive.");
        return false;
    }
    try {
        const gp_Ax2 ax(toOcctPnt(start), toOcctDir(dir));
        BRepPrimAPI_MakeCylinder maker(ax, radiusMm, lengthMm);
        maker.Build();
        if (!maker.IsDone() || maker.Shape().IsNull()) {
            err = QStringLiteral("OCCT BRepPrimAPI_MakeCylinder failed.");
            return false;
        }
        outShape = maker.Shape();
        return true;
    } catch (const Standard_Failure& ex) {
        err = QStringLiteral("OCCT cylinder error: %1").arg(ex.GetMessageString());
        return false;
    }
}

bool cutHollowFromSolids(const TopoDS_Shape& outerSolid,
                         const TopoDS_Shape& innerSolid,
                         TopoDS_Shape& outShape,
                         QString& err,
                         Handle(BRepTools_History)* outCutHist = nullptr)
{
    try {
        BRepBuilderAPI_Copy outerCopy(outerSolid, Standard_True);
        BRepBuilderAPI_Copy innerCopy(innerSolid, Standard_True);
        if (!outerCopy.IsDone() || !innerCopy.IsDone()) {
            err = QStringLiteral("Failed to copy solids for hollow tube cut.");
            return false;
        }

        TopTools_ListOfShape args;
        args.Append(outerCopy.Shape());
        TopTools_ListOfShape tools;
        tools.Append(innerCopy.Shape());

        BRepAlgoAPI_Cut cut;
        cut.SetArguments(args);
        cut.SetTools(tools);
        cut.SetFuzzyValue(1e-4);
        cut.SetNonDestructive(Standard_True);
        cut.Build();

        if (!cut.IsDone() || cut.HasErrors() || cut.Shape().IsNull()) {
            err = QStringLiteral("OCCT non-destructive hollow cut failed.");
            return false;
        }

        TopoDS_Shape candidate = cut.Shape();
        if (!validateOrFixSolid(candidate)) {
            err = QStringLiteral("Hollow tube cut produced an invalid solid.");
            return false;
        }

        BRepBuilderAPI_Copy finalCopy(candidate, Standard_True);
        if (!finalCopy.IsDone() || finalCopy.Shape().IsNull()) {
            err = QStringLiteral("Failed to clone validated hollow tube solid.");
            return false;
        }
        outShape = finalCopy.Shape();
        if (outCutHist) *outCutHist = cut.History();
        return true;
    } catch (const Standard_Failure& ex) {
        err = QStringLiteral("OCCT hollow cut exception: %1").arg(ex.GetMessageString());
        return false;
    }
}

bool buildSolidPipeFromBentReport(const BentTubeValidationReport& report,
                                  double radiusMm,
                                  double startExtMm,
                                  double endExtMm,
                                  TopoDS_Shape& outSolid,
                                  QString& err)
{
    if (report.straightSegments.empty() || radiusMm <= 1e-4) {
        err = QStringLiteral("Cannot build pipe from empty spine or invalid radius.");
        return false;
    }

    if (report.bendArcs.empty()) {
        const Eigen::Vector3d p0 = report.straightSegments.front().pStart;
        const Eigen::Vector3d p1 = report.straightSegments.back().pEnd;
        const Eigen::Vector3d delta = p1 - p0;
        const double baseLen = delta.norm();
        if (!std::isfinite(baseLen) || baseLen <= 1e-4) {
            err = QStringLiteral("Straight BentTube has degenerate length.");
            return false;
        }
        const Eigen::Vector3d dir = delta / baseLen;
        const Eigen::Vector3d pStart = p0 - startExtMm * dir;
        const double totalLen = baseLen + startExtMm + endExtMm;
        if (!makeCylinderSolid(pStart, dir, radiusMm, totalLen, outSolid, err)) {
            return false;
        }
        return validateOrFixSolid(outSolid);
    }

    try {
        std::vector<TopoDS_Edge> edges;
        const std::size_t nStraights = report.straightSegments.size();
        const std::size_t nArcs = report.bendArcs.size();

        const Eigen::Vector3d firstTangent = report.straightSegments.front().dir;
        const Eigen::Vector3d lastTangent = report.straightSegments.back().dir;
        const Eigen::Vector3d spineStartPt =
            report.straightSegments.front().pStart - startExtMm * firstTangent;

        auto addLineEdge = [&](const Eigen::Vector3d& pA, const Eigen::Vector3d& pB) -> bool {
            if ((pB - pA).norm() <= kEdgeMinLenMm) return true;
            BRepBuilderAPI_MakeEdge em(toOcctPnt(pA), toOcctPnt(pB));
            if (!em.IsDone()) return false;
            edges.push_back(em.Edge());
            return true;
        };

        auto addArcEdge = [&](const BendSegmentGeometry& arc) -> bool {
            GC_MakeArcOfCircle am(
                toOcctPnt(arc.pTangentIn),
                toOcctPnt(arc.pArcMid),
                toOcctPnt(arc.pTangentOut));
            if (!am.IsDone()) return false;
            BRepBuilderAPI_MakeEdge em(am.Value());
            if (!em.IsDone()) return false;
            edges.push_back(em.Edge());
            return true;
        };

        std::size_t arcCursor = 0;
        for (std::size_t j = 0; j < nStraights; ++j) {
            Eigen::Vector3d pA = report.straightSegments[j].pStart;
            Eigen::Vector3d pB = report.straightSegments[j].pEnd;
            if (j == 0 && startExtMm > 0.0) {
                pA -= startExtMm * firstTangent;
            }
            if (j + 1 == nStraights && endExtMm > 0.0) {
                pB += endExtMm * lastTangent;
            }
            if (!addLineEdge(pA, pB)) {
                err = QStringLiteral("Failed to build spine straight edge %1.").arg(static_cast<int>(j));
                return false;
            }

            // Emit matching bend arc(s) linked by explicit afterStraightIndex (fallback: tangent proximity).
            while (arcCursor < nArcs) {
                const BendSegmentGeometry& arc = report.bendArcs[arcCursor];
                const bool indexMatch = (arc.afterStraightIndex >= 0)
                    ? (arc.afterStraightIndex == static_cast<int>(j))
                    : ((arc.pTangentIn - report.straightSegments[j].pEnd).norm() <= 1e-2);
                if (!indexMatch) break;
                if (!addArcEdge(arc)) {
                    err = QStringLiteral("Failed to build spine bend arc edge %1.").arg(static_cast<int>(arcCursor));
                    return false;
                }
                ++arcCursor;
            }
        }

        if (edges.empty()) {
            err = QStringLiteral("Bent spine produced zero edges.");
            return false;
        }

        BRepBuilderAPI_MakeWire wireMaker;
        for (const TopoDS_Edge& edge : edges) {
            wireMaker.Add(edge);
        }
        if (!wireMaker.IsDone()) {
            err = QStringLiteral("Failed to assemble G1 spine wire.");
            return false;
        }
        const TopoDS_Wire spineWire = wireMaker.Wire();

        const gp_Ax2 profileAx(toOcctPnt(spineStartPt), toOcctDir(firstTangent));
        const gp_Circ profileCirc(profileAx, radiusMm);
        BRepBuilderAPI_MakeEdge circEdge(profileCirc);
        if (!circEdge.IsDone()) {
            err = QStringLiteral("Failed to build circular sweep profile.");
            return false;
        }
        BRepBuilderAPI_MakeWire profileWire(circEdge.Edge());
        if (!profileWire.IsDone()) {
            err = QStringLiteral("Failed to build circular sweep profile wire.");
            return false;
        }

        BRepOffsetAPI_MakePipeShell pipe(spineWire);
        pipe.SetMode(Standard_False);
        pipe.SetTransitionMode(BRepBuilderAPI_RoundCorner);
        pipe.Add(profileWire.Wire(), Standard_False, Standard_False);
        pipe.Build();

        if (!pipe.IsDone() || !pipe.MakeSolid()) {
            err = QStringLiteral("OCCT BRepOffsetAPI_MakePipeShell failed to create solid pipe.");
            return false;
        }

        TopoDS_Shape candidate = pipe.Shape();
        if (!validateOrFixSolid(candidate)) {
            err = QStringLiteral("Swept bent pipe failed BRepCheck validation.");
            return false;
        }

        BRepBuilderAPI_Copy finalCopy(candidate, Standard_True);
        if (!finalCopy.IsDone() || finalCopy.Shape().IsNull()) {
            err = QStringLiteral("Failed to copy swept bent pipe solid.");
            return false;
        }
        outSolid = finalCopy.Shape();
        return true;
    } catch (const Standard_Failure& ex) {
        err = QStringLiteral("OCCT bent pipe exception: %1").arg(ex.GetMessageString());
        return false;
    }
}

} // namespace

double TubeSolidBuilder::computeSolidVolumeMm3(const TopoDS_Shape& shape)
{
    if (shape.IsNull()) return 0.0;
    try {
        if (!hasSolid(shape)) return 0.0;
        GProp_GProps props;
        BRepGProp::VolumeProperties(shape, props);
        const double vol = std::abs(props.Mass());
        return std::isfinite(vol) ? vol : 0.0;
    } catch (const Standard_Failure&) {
        return 0.0;
    }
}

bool TubeSolidBuilder::buildCutWeldHollowSolid(
    const CutWeldMemberSpec& spec,
    TopoDS_Shape& outShape,
    QString& err,
    Model::FeatureShapeHistory* outHistory)
{
    outShape.Nullify();
    err.clear();
    if (outHistory) outHistory->clear();

    if (spec.sectionProfile != TubeSectionProfile::RoundChs) {
        return TubeSectionProfileBuilder::buildBoxHollowSolid(spec, outShape, err, outHistory);
    }

    if (!std::isfinite(spec.outerDiameterMm) || !std::isfinite(spec.wallThicknessMm) ||
        spec.outerDiameterMm <= 0.0 || spec.wallThicknessMm <= 0.0) {
        err = QStringLiteral("CutWeldMember requires positive OD and wall thickness.");
        return false;
    }
    const double rOut = 0.5 * spec.outerDiameterMm;
    const double rIn = rOut - spec.wallThicknessMm;
    if (rIn <= 0.05) {
        err = QStringLiteral("CutWeldMember inner radius must exceed 0.05 mm.");
        return false;
    }

    const Eigen::Vector3d delta = spec.endPoint - spec.startPoint;
    const double len = delta.norm();
    if (!std::isfinite(len) || len <= 1e-3) {
        err = QStringLiteral("CutWeldMember length must exceed 0.001 mm.");
        return false;
    }
    const Eigen::Vector3d axis = delta / len;

    TopoDS_Shape outerCyl;
    if (!makeCylinderSolid(spec.startPoint, axis, rOut, len, outerCyl, err)) {
        return false;
    }

    const Eigen::Vector3d innerStart = spec.startPoint - kInnerEndExtendMm * axis;
    TopoDS_Shape innerCyl;
    if (!makeCylinderSolid(innerStart, axis, rIn, len + 2.0 * kInnerEndExtendMm, innerCyl, err)) {
        return false;
    }

    Handle(BRepTools_History) cutHist;
    if (!cutHollowFromSolids(outerCyl, innerCyl, outShape, err, outHistory ? &cutHist : nullptr)) {
        return false;
    }
    if (outHistory) {
        TubeFeatureHistory::recordCutWeldTubeProvenance(spec.id, spec, outShape, cutHist, *outHistory);
    }
    return true;
}

bool TubeSolidBuilder::buildBentTubeHollowSolid(
    const BentTubeSpec& spec,
    const BentTubeValidationReport& report,
    TopoDS_Shape& outShape,
    QString& err,
    Model::FeatureShapeHistory* outHistory)
{
    outShape.Nullify();
    err.clear();
    if (outHistory) outHistory->clear();

    if (!report.valid) {
        err = report.message.isEmpty()
            ? QStringLiteral("Cannot build solid from invalid BentTube validation report.")
            : report.message;
        return false;
    }

    const double rOut = 0.5 * spec.outerDiameterMm;
    const double rIn = rOut - spec.wallThicknessMm;
    if (rIn <= 0.05) {
        err = QStringLiteral("BentTube inner radius must exceed 0.05 mm.");
        return false;
    }

    if (report.bendArcs.empty()) {
        if (report.straightSegments.empty()) {
            err = QStringLiteral("Cannot build straight BentTube with empty segments.");
            return false;
        }
        CutWeldMemberSpec straightSpec;
        straightSpec.id = spec.id;
        straightSpec.startPoint = report.straightSegments.front().pStart;
        straightSpec.endPoint = report.straightSegments.back().pEnd;
        straightSpec.outerDiameterMm = spec.outerDiameterMm;
        straightSpec.wallThicknessMm = spec.wallThicknessMm;
        return buildCutWeldHollowSolid(straightSpec, outShape, err, outHistory);
    }

    TopoDS_Shape outerSolid;
    if (!buildSolidPipeFromBentReport(report, rOut, 0.0, 0.0, outerSolid, err)) {
        return false;
    }

    TopoDS_Shape innerSolid;
    if (!buildSolidPipeFromBentReport(report, rIn, kInnerEndExtendMm, kInnerEndExtendMm, innerSolid, err)) {
        return false;
    }

    Handle(BRepTools_History) cutHist;
    if (!cutHollowFromSolids(outerSolid, innerSolid, outShape, err, outHistory ? &cutHist : nullptr)) {
        return false;
    }
    if (outHistory) {
        TubeFeatureHistory::recordBentTubeProvenance(spec.id, spec, report, outShape, cutHist, *outHistory);
    }
    return true;
}

bool TubeSolidBuilder::buildExtendedSolidCutter(
    const TubeFrameMember& member,
    double radiusMm,
    double extensionMm,
    TopoDS_Shape& outCutter,
    QString& err)
{
    outCutter.Nullify();
    err.clear();

    if (!std::isfinite(radiusMm) || radiusMm <= 0.05) {
        err = QStringLiteral("Extended cutter radius must exceed 0.05 mm.");
        return false;
    }
    const double ext = std::max(0.0, std::isfinite(extensionMm) ? extensionMm : 0.0);

    if (member.kind == TubeMemberKind::CutWeldMember) {
        if (member.isBoxSection()) {
            const double halfMin = 0.5 * std::min(
                TubeSectionProfileBuilder::effectiveWidthMm(member.cutWeldSpec),
                TubeSectionProfileBuilder::effectiveHeightMm(member.cutWeldSpec));
            const double radTol = std::max(0.0, radiusMm - halfMin);
            return TubeSectionProfileBuilder::buildExtendedBoxCutter(
                member.cutWeldSpec, ext, radTol, outCutter, err);
        }
        const Eigen::Vector3d delta = member.cutWeldSpec.endPoint - member.cutWeldSpec.startPoint;
        const double len = delta.norm();
        if (!std::isfinite(len) || len <= 1e-3) {
            err = QStringLiteral("Header CutWeldMember has degenerate centerline.");
            return false;
        }
        const Eigen::Vector3d axis = delta / len;
        const Eigen::Vector3d startExt = member.cutWeldSpec.startPoint - ext * axis;
        TopoDS_Shape cyl;
        if (!makeCylinderSolid(startExt, axis, radiusMm, len + 2.0 * ext, cyl, err)) {
            return false;
        }
        if (!validateOrFixSolid(cyl)) {
            err = QStringLiteral("Extended straight solid cutter failed BRepCheck.");
            return false;
        }
        outCutter = cyl;
        return true;
    }

    if (!member.bentValidation.valid) {
        err = QStringLiteral("Header BentTube has invalid centerline geometry.");
        return false;
    }
    return buildSolidPipeFromBentReport(member.bentValidation, radiusMm, ext, ext, outCutter, err);
}

} // namespace TubeCAD::TubeCore
