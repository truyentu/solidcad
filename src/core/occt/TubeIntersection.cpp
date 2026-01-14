/**
 * @file TubeIntersection.cpp
 * @brief Implementation of tube intersection operations
 */

#include "TubeIntersection.h"
#include "RollCageProject.h"

// OCCT Boolean operations
#include <BRepAlgoAPI_Cut.hxx>
#include <BRepAlgoAPI_Common.hxx>
#include <BRepAlgoAPI_Section.hxx>

// OCCT Shape analysis
#include <BRepCheck_Analyzer.hxx>
#include <BRepBndLib.hxx>
#include <Bnd_Box.hxx>
#include <BRepGProp.hxx>
#include <GProp_GProps.hxx>

// OCCT Shape fixing
#include <ShapeFix_Shape.hxx>
#include <ShapeFix_Wire.hxx>

// OCCT Topology
#include <TopExp_Explorer.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Face.hxx>
#include <TopoDS_Edge.hxx>
#include <TopoDS_Wire.hxx>
#include <TopoDS_Compound.hxx>
#include <BRep_Builder.hxx>
#include <BRep_Tool.hxx>

// OCCT Geometry
#include <gp_Lin.hxx>
#include <gp_Vec.hxx>
#include <GeomAPI_ProjectPointOnCurve.hxx>
#include <Geom_Curve.hxx>

// OCCT Wire builder
#include <BRepBuilderAPI_MakeWire.hxx>

#include <cmath>
#include <algorithm>

TubeIntersection::TubeIntersection()
{
}

TubeIntersection::~TubeIntersection()
{
}

// === Configuration ===

void TubeIntersection::setFuzzyTolerance(double tolerance)
{
    m_fuzzyTolerance = tolerance;
    m_autoTolerance = false;
}

// === Intersection Detection ===

bool TubeIntersection::doTubesIntersect(const TubeMember& tube1,
                                         const TubeMember& tube2)
{
    if (!tube1.isBuilt || !tube2.isBuilt) {
        return false;
    }

    // Quick bounding box check
    if (!boundingBoxesIntersect(tube1.solidShape, tube2.solidShape)) {
        return false;
    }

    // Use BRepAlgoAPI_Common to check actual intersection
    double fuzzy = m_autoTolerance
        ? calculateFuzzyTolerance(tube1.outerDiameter / 2, tube2.outerDiameter / 2)
        : m_fuzzyTolerance;

    BRepAlgoAPI_Common common(tube1.solidShape, tube2.solidShape);
    common.SetFuzzyValue(fuzzy);
    common.Build();

    if (!common.IsDone()) {
        return false;
    }

    TopoDS_Shape commonShape = common.Shape();

    // Check if common shape has any volume
    GProp_GProps props;
    BRepGProp::VolumeProperties(commonShape, props);

    return props.Mass() > 1e-6;  // Has some volume
}

IntersectionResult TubeIntersection::analyzeIntersection(const TubeMember& tube1,
                                                          const TubeMember& tube2)
{
    IntersectionResult result;

    if (!tube1.isBuilt || !tube2.isBuilt) {
        result.errorMessage = "One or both tubes not built";
        return result;
    }

    // Determine header and branch (larger OD = header)
    const TubeMember* header = &tube1;
    const TubeMember* branch = &tube2;

    if (tube2.outerDiameter > tube1.outerDiameter) {
        header = &tube2;
        branch = &tube1;
    }

    result.headerTubeId = header->id;
    result.branchTubeId = branch->id;

    // Quick bounding box check
    if (!boundingBoxesIntersect(tube1.solidShape, tube2.solidShape)) {
        result.hasIntersection = false;
        return result;
    }

    // Calculate fuzzy tolerance
    double fuzzy = m_autoTolerance
        ? calculateFuzzyTolerance(tube1.outerDiameter / 2, tube2.outerDiameter / 2)
        : m_fuzzyTolerance;

    // Use Section to get intersection curve
    BRepAlgoAPI_Section section(branch->solidShape, header->solidShape);
    section.SetFuzzyValue(fuzzy);
    section.ComputePCurveOn1(true);
    section.Build();

    if (!section.IsDone()) {
        result.errorMessage = "Section operation failed";
        return result;
    }

    TopoDS_Shape sectionShape = section.Shape();

    // Extract edges from section
    for (TopExp_Explorer exp(sectionShape, TopAbs_EDGE); exp.More(); exp.Next()) {
        TopoDS_Edge edge = TopoDS::Edge(exp.Current());
        result.intersectionEdges.push_back(edge);

        // Extract points along edge
        TopLoc_Location loc;
        Standard_Real first, last;
        Handle(Geom_Curve) curve = BRep_Tool::Curve(edge, loc, first, last);

        if (!curve.IsNull()) {
            int numSamples = 20;
            for (int i = 0; i <= numSamples; ++i) {
                double t = first + (last - first) * i / numSamples;
                gp_Pnt p = curve->Value(t);
                p.Transform(loc.Transformation());
                result.intersectionPoints.push_back(p);
            }
        }
    }

    if (result.intersectionEdges.empty()) {
        result.hasIntersection = false;
        return result;
    }

    result.hasIntersection = true;

    // Build wire from edges if possible
    if (!result.intersectionEdges.empty()) {
        BRepBuilderAPI_MakeWire wireBuilder;
        for (const TopoDS_Edge& edge : result.intersectionEdges) {
            wireBuilder.Add(edge);
        }
        if (wireBuilder.IsDone()) {
            result.intersectionCurve = wireBuilder.Wire();
        }
    }

    // Calculate center of intersection
    if (!result.intersectionPoints.empty()) {
        double cx = 0, cy = 0, cz = 0;
        for (const gp_Pnt& p : result.intersectionPoints) {
            cx += p.X();
            cy += p.Y();
            cz += p.Z();
        }
        int n = static_cast<int>(result.intersectionPoints.size());
        result.intersectionCenter = gp_Pnt(cx / n, cy / n, cz / n);
    }

    // Calculate intersection angle
    result.intersectionAngle = calculateIntersectionAngle(*branch, *header,
                                                           result.intersectionCenter);

    // Perform the trim operation
    auto trimmed = trimBranchWithHeader(*branch, *header);
    if (trimmed) {
        result.trimmedBranchShape = *trimmed;
        result.trimSuccess = true;
    }

    return result;
}

// === Boolean Operations ===

std::optional<TopoDS_Shape> TubeIntersection::trimBranchWithHeader(
    const TubeMember& branch, const TubeMember& header)
{
    if (!branch.isBuilt || !header.isBuilt) {
        m_lastError = "One or both tubes not built";
        return std::nullopt;
    }

    const TopoDS_Shape& branchShape = branch.isTrimmed
        ? branch.trimmedShape
        : branch.solidShape;

    return trimShapes(branchShape, header.solidShape,
                      branch.outerDiameter / 2, header.outerDiameter / 2);
}

std::optional<TopoDS_Shape> TubeIntersection::trimShapes(
    const TopoDS_Shape& branchShape,
    const TopoDS_Shape& headerShape,
    double branchRadius,
    double headerRadius)
{
    if (branchShape.IsNull() || headerShape.IsNull()) {
        m_lastError = "Null shape provided";
        return std::nullopt;
    }

    // Quick bounding box check
    if (!boundingBoxesIntersect(branchShape, headerShape)) {
        // No intersection, return original
        return branchShape;
    }

    // Calculate fuzzy tolerance
    double fuzzy = m_fuzzyTolerance;
    if (m_autoTolerance && branchRadius > 0 && headerRadius > 0) {
        fuzzy = calculateFuzzyTolerance(branchRadius, headerRadius);
    }

    // Perform Boolean cut
    BRepAlgoAPI_Cut cutter(branchShape, headerShape);
    cutter.SetFuzzyValue(fuzzy);
    cutter.Build();

    if (!cutter.IsDone()) {
        m_lastError = "Boolean cut operation failed";
        return std::nullopt;
    }

    TopoDS_Shape result = cutter.Shape();

    // Validate result
    if (!validateShape(result)) {
        // Try to fix
        result = fixShape(result);

        if (!validateShape(result)) {
            m_lastError = "Result shape is invalid after fixing";
            return std::nullopt;
        }
    }

    // Check that result has some volume
    GProp_GProps props;
    BRepGProp::VolumeProperties(result, props);

    if (props.Mass() < 1e-6) {
        m_lastError = "Result has no volume";
        return std::nullopt;
    }

    return result;
}

// === Coping Profile ===

CopingProfile TubeIntersection::generateCopingProfile(
    const IntersectionResult& intersection)
{
    CopingProfile profile;

    if (!intersection.hasIntersection) {
        return profile;
    }

    profile.copingCurve = intersection.intersectionCurve;
    profile.intersectionAngle = intersection.intersectionAngle;
    profile.isValid = !intersection.intersectionCurve.IsNull();

    // Copy intersection points as unfolded (for now, just project to 2D)
    // Full unfolding requires cylindrical surface projection
    for (const gp_Pnt& p : intersection.intersectionPoints) {
        profile.unfoldedPoints.push_back(p);
    }

    return profile;
}

CopingProfile TubeIntersection::generateCopingProfile(
    const TubeMember& branch, const TubeMember& header)
{
    IntersectionResult intersection = analyzeIntersection(branch, header);
    CopingProfile profile = generateCopingProfile(intersection);

    profile.branchOD = branch.outerDiameter;
    profile.headerOD = header.outerDiameter;

    return profile;
}

// === Validation ===

bool TubeIntersection::validateShape(const TopoDS_Shape& shape) const
{
    if (shape.IsNull()) {
        return false;
    }

    BRepCheck_Analyzer analyzer(shape);
    return analyzer.IsValid();
}

TopoDS_Shape TubeIntersection::fixShape(const TopoDS_Shape& shape) const
{
    if (shape.IsNull()) {
        return shape;
    }

    ShapeFix_Shape fixer(shape);
    fixer.SetPrecision(m_fixPrecision);
    fixer.SetMaxTolerance(m_fixPrecision * 10);
    fixer.Perform();

    return fixer.Shape();
}

// === Utilities ===

double TubeIntersection::calculateIntersectionAngle(
    const TubeMember& tube1, const TubeMember& tube2,
    const gp_Pnt& atPoint) const
{
    if (tube1.centerlinePoints.size() < 2 || tube2.centerlinePoints.size() < 2) {
        return 90.0;  // Default to perpendicular
    }

    // Get axis direction of each tube at the point
    gp_Dir dir1 = getTubeAxisAtPoint(tube1, atPoint);
    gp_Dir dir2 = getTubeAxisAtPoint(tube2, atPoint);

    // Calculate angle
    double angleRad = dir1.Angle(dir2);
    double angleDeg = angleRad * 180.0 / M_PI;

    // Return the acute angle
    if (angleDeg > 90.0) {
        angleDeg = 180.0 - angleDeg;
    }

    return angleDeg;
}

// === Private Methods ===

bool TubeIntersection::boundingBoxesIntersect(
    const TopoDS_Shape& shape1, const TopoDS_Shape& shape2) const
{
    Bnd_Box box1, box2;
    BRepBndLib::Add(shape1, box1);
    BRepBndLib::Add(shape2, box2);

    return !box1.IsOut(box2);
}

TopoDS_Wire TubeIntersection::extractIntersectionCurve(
    const TopoDS_Shape& branchShape,
    const TopoDS_Shape& headerShape) const
{
    BRepAlgoAPI_Section section(branchShape, headerShape);
    section.Build();

    if (!section.IsDone()) {
        return TopoDS_Wire();
    }

    TopoDS_Shape sectionShape = section.Shape();

    // Try to build a wire from the section edges
    BRepBuilderAPI_MakeWire wireBuilder;

    for (TopExp_Explorer exp(sectionShape, TopAbs_EDGE); exp.More(); exp.Next()) {
        wireBuilder.Add(TopoDS::Edge(exp.Current()));
    }

    if (wireBuilder.IsDone()) {
        return wireBuilder.Wire();
    }

    return TopoDS_Wire();
}

gp_Dir TubeIntersection::getTubeAxisAtPoint(const TubeMember& tube,
                                             const gp_Pnt& point) const
{
    if (tube.centerlinePoints.size() < 2) {
        return gp_Dir(0, 0, 1);  // Default to Z
    }

    // Find the closest segment
    double minDist = std::numeric_limits<double>::max();
    size_t closestIndex = 0;

    for (size_t i = 0; i < tube.centerlinePoints.size(); ++i) {
        double dist = point.Distance(tube.centerlinePoints[i]);
        if (dist < minDist) {
            minDist = dist;
            closestIndex = i;
        }
    }

    // Get direction from adjacent points
    gp_Pnt p1, p2;

    if (closestIndex == 0) {
        p1 = tube.centerlinePoints[0];
        p2 = tube.centerlinePoints[1];
    } else if (closestIndex == tube.centerlinePoints.size() - 1) {
        p1 = tube.centerlinePoints[tube.centerlinePoints.size() - 2];
        p2 = tube.centerlinePoints[tube.centerlinePoints.size() - 1];
    } else {
        // Average of two segments
        p1 = tube.centerlinePoints[closestIndex - 1];
        p2 = tube.centerlinePoints[closestIndex + 1];
    }

    gp_Vec vec(p1, p2);
    if (vec.Magnitude() < 1e-6) {
        return gp_Dir(0, 0, 1);
    }

    return gp_Dir(vec);
}

double TubeIntersection::calculateFuzzyTolerance(double radius1,
                                                  double radius2) const
{
    double minRadius = std::min(radius1, radius2);
    return 0.001 * minRadius;  // 0.1% of smaller radius
}
