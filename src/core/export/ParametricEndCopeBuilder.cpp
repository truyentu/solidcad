#include "ParametricEndCopeBuilder.h"

#include <BRepBuilderAPI_MakeFace.hxx>
#include <BRepBuilderAPI_MakePolygon.hxx>
#include <BRepBuilderAPI_MakeSolid.hxx>
#include <BRepBuilderAPI_Sewing.hxx>
#include <BRepCheck_Analyzer.hxx>
#include <Bnd_Box.hxx>
#include <BRepBndLib.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Face.hxx>
#include <TopoDS_Shape.hxx>
#include <TopoDS_Shell.hxx>
#include <TopoDS_Solid.hxx>
#include <TopAbs_ShapeEnum.hxx>
#include <TopExp_Explorer.hxx>

#include <algorithm>
#include <cmath>
#include <limits>
#include <numeric>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

namespace TubeCAD::Export {
namespace {

constexpr double kTwoPi = 2.0 * M_PI;

double normalizeTheta0To2Pi(double theta) {
    while (theta < 0.0) {
        theta += kTwoPi;
    }
    while (theta >= kTwoPi) {
        theta -= kTwoPi;
    }
    return theta;
}

std::vector<MaterialPoint> sortedLoop0To2Pi(const std::vector<MaterialPoint>& points) {
    std::vector<MaterialPoint> sorted = points;
    for (MaterialPoint& point : sorted) {
        point.thetaRad = normalizeTheta0To2Pi(point.thetaRad);
    }
    std::sort(sorted.begin(), sorted.end(), [](const MaterialPoint& a, const MaterialPoint& b) {
        return a.thetaRad < b.thetaRad;
    });
    return sorted;
}

double interpolateSAtTheta(const std::vector<MaterialPoint>& sorted, double theta) {
    if (sorted.empty()) {
        return 0.0;
    }
    if (sorted.size() == 1) {
        return sorted.front().sMm;
    }

    const double normalizedTheta = normalizeTheta0To2Pi(theta);
    for (size_t i = 0; i + 1 < sorted.size(); ++i) {
        const double a = sorted[i].thetaRad;
        const double b = sorted[i + 1].thetaRad;
        if (normalizedTheta >= a && normalizedTheta <= b) {
            const double t = (b - a) <= kDistanceToleranceMm ? 0.0 : (normalizedTheta - a) / (b - a);
            return sorted[i].sMm + (sorted[i + 1].sMm - sorted[i].sMm) * t;
        }
    }

    const MaterialPoint& last = sorted.back();
    const MaterialPoint& first = sorted.front();
    const double wrappedEnd = first.thetaRad + kTwoPi;
    const double wrappedTheta = normalizedTheta < last.thetaRad ? normalizedTheta + kTwoPi : normalizedTheta;
    const double denom = wrappedEnd - last.thetaRad;
    const double t = denom <= kDistanceToleranceMm ? 0.0 : (wrappedTheta - last.thetaRad) / denom;
    return last.sMm + (first.sMm - last.sMm) * t;
}

gp_Pnt pointAt(double s, double theta, double radius) {
    return gp_Pnt(s, radius * std::cos(theta), radius * std::sin(theta));
}

TopoDS_Face makeTriangleFace(const gp_Pnt& a, const gp_Pnt& b, const gp_Pnt& c) {
    BRepBuilderAPI_MakePolygon polygon;
    polygon.Add(a);
    polygon.Add(b);
    polygon.Add(c);
    polygon.Close();
    if (!polygon.IsDone()) {
        return TopoDS_Face();
    }

    BRepBuilderAPI_MakeFace faceMaker(polygon.Wire());
    return faceMaker.IsDone() ? faceMaker.Face() : TopoDS_Face();
}

bool addTriangle(BRepBuilderAPI_Sewing& sewing,
                 const gp_Pnt& a,
                 const gp_Pnt& b,
                 const gp_Pnt& c,
                 int& faceCount) {
    TopoDS_Face face = makeTriangleFace(a, b, c);
    if (face.IsNull()) {
        return false;
    }
    sewing.Add(face);
    ++faceCount;
    return true;
}

bool addQuad(BRepBuilderAPI_Sewing& sewing,
             const gp_Pnt& a,
             const gp_Pnt& b,
             const gp_Pnt& c,
             const gp_Pnt& d,
             int& faceCount) {
    return addTriangle(sewing, a, b, c, faceCount) &&
           addTriangle(sewing, a, c, d, faceCount);
}

double xSpanOf(const TopoDS_Shape& shape) {
    if (shape.IsNull()) {
        return -std::numeric_limits<double>::max();
    }
    Bnd_Box box;
    BRepBndLib::Add(shape, box);
    if (box.IsVoid()) {
        return -std::numeric_limits<double>::max();
    }
    double xmin = 0.0;
    double ymin = 0.0;
    double zmin = 0.0;
    double xmax = 0.0;
    double ymax = 0.0;
    double zmax = 0.0;
    box.Get(xmin, ymin, zmin, xmax, ymax, zmax);
    return xmax - xmin;
}

TopoDS_Shell largestShellIn(const TopoDS_Shape& shape) {
    if (shape.IsNull()) {
        return TopoDS_Shell();
    }
    if (shape.ShapeType() == TopAbs_SHELL) {
        return TopoDS::Shell(shape);
    }

    TopoDS_Shell bestShell;
    double bestSpan = -std::numeric_limits<double>::max();
    for (TopExp_Explorer shellExplorer(shape, TopAbs_SHELL); shellExplorer.More(); shellExplorer.Next()) {
        const TopoDS_Shell shell = TopoDS::Shell(shellExplorer.Current());
        const double span = xSpanOf(shell);
        if (span > bestSpan) {
            bestSpan = span;
            bestShell = shell;
        }
    }
    return bestShell;
}

bool validInput(const ParametricEndCopeInput& input, QStringList& warnings) {
    if (input.outerLoop.materialPoints.size() < 3) {
        warnings << QStringLiteral("Parametric end cope outer loop has fewer than three material points.");
    }
    if (input.innerLoop.materialPoints.size() < 3) {
        warnings << QStringLiteral("Parametric end cope inner loop has fewer than three material points.");
    }
    if (!std::isfinite(input.developedLengthMm) || input.developedLengthMm <= 0.0) {
        warnings << QStringLiteral("Parametric end cope developed length is invalid.");
    }
    if (!std::isfinite(input.outerRadiusMm) || !std::isfinite(input.innerRadiusMm) ||
        input.outerRadiusMm <= input.innerRadiusMm || input.innerRadiusMm <= 0.0) {
        warnings << QStringLiteral("Parametric end cope radii are invalid.");
    }
    if (input.thetaSampleCount < 12) {
        warnings << QStringLiteral("Parametric end cope theta sample count is too low.");
    }
    if (!input.sideHoles.empty() && input.axialSampleCount < 16) {
        warnings << QStringLiteral("Parametric side-notch axial sample count is too low.");
    }
    for (const ParametricEndCopeInput::SideHole& sideHole : input.sideHoles) {
        if (sideHole.outerLoop.materialPoints.size() < 3) {
            warnings << QStringLiteral("Parametric side notch %1 outer loop has fewer than three material points.").arg(sideHole.id);
        }
        if (sideHole.innerLoop.materialPoints.size() < 3) {
            warnings << QStringLiteral("Parametric side notch %1 inner loop has fewer than three material points.").arg(sideHole.id);
        }
    }
    return warnings.isEmpty();
}

struct ParamPoint {
    double s=0.0;
    double theta=0.0;
};

struct SideHolePolygon {
    QString id;
    std::vector<ParamPoint> points;
    double thetaCenter=0.0;
    double thetaMin=0.0;
    double thetaMax=0.0;
};

double unwrapThetaNear(double theta, double reference) {
    double unwrapped = theta;
    while (unwrapped - reference > M_PI) {
        unwrapped -= kTwoPi;
    }
    while (unwrapped - reference < -M_PI) {
        unwrapped += kTwoPi;
    }
    return unwrapped;
}

SideHolePolygon makeSideHolePolygon(const ParametricEndCopeInput::SideHole& sideHole) {
    SideHolePolygon polygon;
    polygon.id = sideHole.id;

    const std::vector<MaterialPoint>& source = sideHole.outerLoop.materialPoints;
    if (source.empty()) {
        return polygon;
    }

    double sinSum = 0.0;
    double cosSum = 0.0;
    for (const MaterialPoint& point : source) {
        sinSum += std::sin(point.thetaRad);
        cosSum += std::cos(point.thetaRad);
    }
    polygon.thetaCenter = std::atan2(sinSum, cosSum);

    polygon.points.reserve(source.size());
    polygon.thetaMin = std::numeric_limits<double>::max();
    polygon.thetaMax = -std::numeric_limits<double>::max();
    for (const MaterialPoint& point : source) {
        const double theta = unwrapThetaNear(point.thetaRad, polygon.thetaCenter);
        polygon.points.push_back({point.sMm, theta});
        polygon.thetaMin = std::min(polygon.thetaMin, theta);
        polygon.thetaMax = std::max(polygon.thetaMax, theta);
    }
    return polygon;
}

std::optional<std::pair<double, double>> polygonSIntervalAtTheta(const SideHolePolygon& polygon, double theta) {
    if (polygon.points.size() < 3) {
        return std::nullopt;
    }

    const double unwrappedTheta = unwrapThetaNear(theta, polygon.thetaCenter);
    std::vector<double> intersections;
    intersections.reserve(4);
    for (size_t i = 0, j = polygon.points.size() - 1; i < polygon.points.size(); j = i++) {
        const ParamPoint& a = polygon.points[j];
        const ParamPoint& b = polygon.points[i];
        const bool crosses = (a.theta <= unwrappedTheta && b.theta > unwrappedTheta) ||
                             (b.theta <= unwrappedTheta && a.theta > unwrappedTheta);
        if (!crosses) {
            continue;
        }
        const double denom = b.theta - a.theta;
        if (std::abs(denom) <= kDistanceToleranceMm) {
            continue;
        }
        const double t = (unwrappedTheta - a.theta) / denom;
        intersections.push_back(a.s + (b.s - a.s) * t);
    }

    if (intersections.size() < 2) {
        return std::nullopt;
    }
    std::sort(intersections.begin(), intersections.end());
    return std::make_pair(intersections.front(), intersections.back());
}

bool pointInPolygon(double s, double theta, const SideHolePolygon& polygon) {
    if (polygon.points.size() < 3) {
        return false;
    }

    const double unwrappedTheta = unwrapThetaNear(theta, polygon.thetaCenter);
    bool inside = false;
    for (size_t i = 0, j = polygon.points.size() - 1; i < polygon.points.size(); j = i++) {
        const ParamPoint& pi = polygon.points[i];
        const ParamPoint& pj = polygon.points[j];
        const bool crossesTheta = (pi.theta > unwrappedTheta) != (pj.theta > unwrappedTheta);
        if (!crossesTheta) {
            continue;
        }
        const double sAtTheta = (pj.s - pi.s) * (unwrappedTheta - pi.theta) / (pj.theta - pi.theta) + pi.s;
        if (s < sAtTheta) {
            inside = !inside;
        }
    }
    return inside;
}

std::vector<double> buildThetaStops(const ParametricEndCopeInput& input,
                                    const SideHolePolygon& sideHole) {
    std::vector<double> stops;
    stops.reserve(static_cast<size_t>(input.thetaSampleCount + 8));
    for (int i = 0; i <= input.thetaSampleCount; ++i) {
        stops.push_back(kTwoPi * static_cast<double>(i) / static_cast<double>(input.thetaSampleCount));
    }

    const double minTheta = normalizeTheta0To2Pi(sideHole.thetaMin);
    const double maxTheta = normalizeTheta0To2Pi(sideHole.thetaMax);
    if (sideHole.thetaMax - sideHole.thetaMin < M_PI && minTheta < maxTheta) {
        stops.push_back(minTheta);
        stops.push_back(maxTheta);
    }

    std::sort(stops.begin(), stops.end());
    std::vector<double> uniqueStops;
    uniqueStops.reserve(stops.size());
    for (double value : stops) {
        if (uniqueStops.empty() || std::abs(value - uniqueStops.back()) > 1.0e-5) {
            uniqueStops.push_back(value);
        }
    }
    if (uniqueStops.size() < 2 || std::abs(uniqueStops.back() - kTwoPi) > 1.0e-5) {
        uniqueStops.push_back(kTwoPi);
    }
    return uniqueStops;
}

ParametricEndCopeResult buildWithBoundarySideHole(const ParametricEndCopeInput& input) {
    ParametricEndCopeResult result;
    result.stats.thetaSampleCount = input.thetaSampleCount;
    result.stats.axialSampleCount = 0;
    result.stats.outerSampleCount = input.thetaSampleCount;
    result.stats.innerSampleCount = input.thetaSampleCount;
    result.stats.sideHoleCount = static_cast<int>(input.sideHoles.size());

    if (input.sideHoles.empty()) {
        return result;
    }

    if (input.sideHoles.size() > 1) {
        result.warnings << QStringLiteral("Only the first parametric side notch is boundary-fit in this build.");
    }

    const ParametricEndCopeInput::SideHole& sideHole = input.sideHoles.front();
    const SideHolePolygon outerHole = makeSideHolePolygon(sideHole);
    SideHolePolygon innerHole = makeSideHolePolygon({sideHole.id, sideHole.innerLoop, sideHole.innerLoop});
    innerHole.id = sideHole.id;
    innerHole.thetaCenter = outerHole.thetaCenter;
    innerHole.points.clear();
    innerHole.thetaMin = std::numeric_limits<double>::max();
    innerHole.thetaMax = -std::numeric_limits<double>::max();
    for (const MaterialPoint& point : sideHole.innerLoop.materialPoints) {
        const double theta = unwrapThetaNear(point.thetaRad, innerHole.thetaCenter);
        innerHole.points.push_back({point.sMm, theta});
        innerHole.thetaMin = std::min(innerHole.thetaMin, theta);
        innerHole.thetaMax = std::max(innerHole.thetaMax, theta);
    }

    const std::vector<MaterialPoint> outerSorted = sortedLoop0To2Pi(input.outerLoop.materialPoints);
    const std::vector<MaterialPoint> innerSorted = sortedLoop0To2Pi(input.innerLoop.materialPoints);
    const std::vector<double> thetaStops = buildThetaStops(input, outerHole);
    const double farS = input.side == EndCopeSide::Start ? input.developedLengthMm : 0.0;

    BRepBuilderAPI_Sewing sewing(kDistanceToleranceMm);
    bool failed = false;
    int faceCount = 0;
    int activeBandCount = 0;
    result.stats.sMinMm = std::numeric_limits<double>::max();
    result.stats.sMaxMm = -std::numeric_limits<double>::max();

    auto outerPoint = [&](double s, double theta) {
        result.stats.sMinMm = std::min(result.stats.sMinMm, s);
        result.stats.sMaxMm = std::max(result.stats.sMaxMm, s);
        return pointAt(s, theta, input.outerRadiusMm);
    };
    auto innerPoint = [&](double s, double theta) {
        result.stats.sMinMm = std::min(result.stats.sMinMm, s);
        result.stats.sMaxMm = std::max(result.stats.sMaxMm, s);
        return pointAt(s, theta, input.innerRadiusMm);
    };
    auto outerBoundaryS = [&](double theta) {
        return interpolateSAtTheta(outerSorted, theta);
    };
    auto innerBoundaryS = [&](double theta) {
        return interpolateSAtTheta(innerSorted, theta);
    };
    auto segmentStartOuter = [&](double theta) {
        return input.side == EndCopeSide::Start ? outerBoundaryS(theta) : 0.0;
    };
    auto segmentStartInner = [&](double theta) {
        return input.side == EndCopeSide::Start ? innerBoundaryS(theta) : 0.0;
    };
    auto segmentEndOuter = [&](double theta) {
        return input.side == EndCopeSide::Start ? farS : outerBoundaryS(theta);
    };
    auto segmentEndInner = [&](double theta) {
        return input.side == EndCopeSide::Start ? farS : innerBoundaryS(theta);
    };
    auto addTubeSurfaceSpan = [&](double ta, double tb,
                                  double os0a, double os0b, double os1a, double os1b,
                                  double is0a, double is0b, double is1a, double is1b) {
        failed = failed ||
            !addQuad(sewing, outerPoint(os0a, ta), outerPoint(os0b, tb), outerPoint(os1b, tb), outerPoint(os1a, ta), faceCount) ||
            !addQuad(sewing, innerPoint(is0b, tb), innerPoint(is0a, ta), innerPoint(is1a, ta), innerPoint(is1b, tb), faceCount);
    };
    auto addRadialWallAlongTheta = [&](double ta, double tb,
                                       double outerSa, double outerSb,
                                       double innerSa, double innerSb) {
        failed = failed || !addQuad(
            sewing,
            outerPoint(outerSa, ta),
            outerPoint(outerSb, tb),
            innerPoint(innerSb, tb),
            innerPoint(innerSa, ta),
            faceCount);
    };
    auto addRadialWallAtTheta = [&](double theta,
                                    double outerLow, double outerHigh,
                                    double innerLow, double innerHigh) {
        failed = failed || !addQuad(
            sewing,
            outerPoint(outerLow, theta),
            outerPoint(outerHigh, theta),
            innerPoint(innerHigh, theta),
            innerPoint(innerLow, theta),
            faceCount);
    };

    for (size_t i = 0; i + 1 < thetaStops.size(); ++i) {
        const double ta = thetaStops[i];
        const double tb = thetaStops[i + 1];
        if (tb - ta <= 1.0e-6) {
            continue;
        }

        const double tc = 0.5 * (ta + tb);
        const auto outerMid = polygonSIntervalAtTheta(outerHole, tc);
        const auto innerMid = polygonSIntervalAtTheta(innerHole, tc);
        const bool active = outerMid.has_value() && innerMid.has_value();

        const double osStartA = segmentStartOuter(ta);
        const double osStartB = segmentStartOuter(tb);
        const double isStartA = segmentStartInner(ta);
        const double isStartB = segmentStartInner(tb);
        const double osEndA = segmentEndOuter(ta);
        const double osEndB = segmentEndOuter(tb);
        const double isEndA = segmentEndInner(ta);
        const double isEndB = segmentEndInner(tb);

        if (!active) {
            addTubeSurfaceSpan(ta, tb, osStartA, osStartB, osEndA, osEndB, isStartA, isStartB, isEndA, isEndB);
        } else {
            ++activeBandCount;
            const auto outerA = polygonSIntervalAtTheta(outerHole, ta).value_or(*outerMid);
            const auto outerB = polygonSIntervalAtTheta(outerHole, tb).value_or(*outerMid);
            const auto innerA = polygonSIntervalAtTheta(innerHole, ta).value_or(*innerMid);
            const auto innerB = polygonSIntervalAtTheta(innerHole, tb).value_or(*innerMid);

            addTubeSurfaceSpan(ta, tb, osStartA, osStartB, outerA.first, outerB.first, isStartA, isStartB, innerA.first, innerB.first);
            addTubeSurfaceSpan(ta, tb, outerA.second, outerB.second, osEndA, osEndB, innerA.second, innerB.second, isEndA, isEndB);
            addRadialWallAlongTheta(ta, tb, outerA.first, outerB.first, innerA.first, innerB.first);
            addRadialWallAlongTheta(tb, ta, outerB.second, outerA.second, innerB.second, innerA.second);

            const bool prevActive = i > 0 &&
                polygonSIntervalAtTheta(outerHole, 0.5 * (thetaStops[i - 1] + ta)).has_value();
            const bool nextActive = i + 2 < thetaStops.size() &&
                polygonSIntervalAtTheta(outerHole, 0.5 * (tb + thetaStops[i + 2])).has_value();
            if (!prevActive) {
                addRadialWallAtTheta(ta, outerA.first, outerA.second, innerA.first, innerA.second);
            }
            if (!nextActive) {
                addRadialWallAtTheta(tb, outerB.second, outerB.first, innerB.second, innerB.first);
            }
        }

        failed = failed ||
            !addQuad(sewing, outerPoint(osStartB, tb), outerPoint(osStartA, ta), innerPoint(isStartA, ta), innerPoint(isStartB, tb), faceCount) ||
            !addQuad(sewing, outerPoint(osEndA, ta), outerPoint(osEndB, tb), innerPoint(isEndB, tb), innerPoint(isEndA, ta), faceCount);
    }

    result.stats.faceCount = faceCount;
    result.stats.sideHoleCellCount = activeBandCount;
    result.stats.sideHoleBoundaryBandCount = activeBandCount;
    if (activeBandCount == 0) {
        result.warnings << QStringLiteral("Parametric side notch did not intersect any theta bands; inspect loop coordinates.");
    }
    if (failed) {
        result.warnings << QStringLiteral("Failed to create one or more boundary-fit side-notch faces.");
        return result;
    }

    sewing.Perform();
    TopoDS_Shape sewnShape = sewing.SewedShape();

    TopoDS_Shell shell = largestShellIn(sewnShape);

    if (shell.IsNull()) {
        result.warnings << QStringLiteral("Failed to sew boundary-fit side-notch faces into a shell.");
        return result;
    }

    BRepBuilderAPI_MakeSolid solidMaker(shell);
    if (!solidMaker.IsDone() || solidMaker.Solid().IsNull()) {
        result.warnings << QStringLiteral("Failed to build boundary-fit side-notch solid.");
        return result;
    }

    TopoDS_Solid solid = solidMaker.Solid();
    BRepCheck_Analyzer analyzer(solid);
    if (!analyzer.IsValid()) {
        result.warnings << QStringLiteral("Boundary-fit side-notch solid failed topology validation; exporting sewn solid for visual/debug validation.");
    }

    result.shape = solid;
    return result;
}

std::vector<std::vector<bool>> buildSideHoleMask(const ParametricEndCopeInput& input,
                                                 const std::vector<SideHolePolygon>& sideHoles,
                                                 int thetaCount,
                                                 int axialCount) {
    std::vector<std::vector<bool>> mask(thetaCount, std::vector<bool>(axialCount, false));
    if (sideHoles.empty()) {
        return mask;
    }

    const std::vector<MaterialPoint> outerSorted = sortedLoop0To2Pi(input.outerLoop.materialPoints);
    const double farS = input.side == EndCopeSide::Start ? input.developedLengthMm : 0.0;

    for (int i = 0; i < thetaCount; ++i) {
        const double theta0 = kTwoPi * static_cast<double>(i) / static_cast<double>(thetaCount);
        const double theta1 = kTwoPi * static_cast<double>((i + 1) % thetaCount) / static_cast<double>(thetaCount);
        const double thetaCenter = normalizeTheta0To2Pi(theta0 + kTwoPi / static_cast<double>(thetaCount) * 0.5);
        const double boundaryS = interpolateSAtTheta(outerSorted, thetaCenter);
        const double startS = input.side == EndCopeSide::Start ? boundaryS : 0.0;
        const double endS = input.side == EndCopeSide::Start ? farS : boundaryS;
        for (int k = 0; k < axialCount; ++k) {
            const double tCenter = (static_cast<double>(k) + 0.5) / static_cast<double>(axialCount);
            const double sCenter = startS + (endS - startS) * tCenter;
            for (const SideHolePolygon& hole : sideHoles) {
                if (pointInPolygon(sCenter, thetaCenter, hole)) {
                    mask[i][k] = true;
                    break;
                }
            }
        }
        (void)theta1;
    }

    return mask;
}

ParametricEndCopeResult buildWithSideHoles(const ParametricEndCopeInput& input) {
    ParametricEndCopeResult result;
    result.stats.thetaSampleCount = input.thetaSampleCount;
    result.stats.axialSampleCount = input.axialSampleCount;
    result.stats.outerSampleCount = input.thetaSampleCount;
    result.stats.innerSampleCount = input.thetaSampleCount;
    result.stats.sideHoleCount = static_cast<int>(input.sideHoles.size());

    const int thetaCount = input.thetaSampleCount;
    const int axialCount = input.axialSampleCount;
    const std::vector<MaterialPoint> outerSorted = sortedLoop0To2Pi(input.outerLoop.materialPoints);
    const std::vector<MaterialPoint> innerSorted = sortedLoop0To2Pi(input.innerLoop.materialPoints);

    std::vector<SideHolePolygon> sideHoles;
    sideHoles.reserve(input.sideHoles.size());
    for (const ParametricEndCopeInput::SideHole& sideHole : input.sideHoles) {
        sideHoles.push_back(makeSideHolePolygon(sideHole));
    }
    const std::vector<std::vector<bool>> skip = buildSideHoleMask(input, sideHoles, thetaCount, axialCount);

    std::vector<std::vector<gp_Pnt>> outer(thetaCount, std::vector<gp_Pnt>(axialCount + 1));
    std::vector<std::vector<gp_Pnt>> inner(thetaCount, std::vector<gp_Pnt>(axialCount + 1));
    const double farS = input.side == EndCopeSide::Start ? input.developedLengthMm : 0.0;
    result.stats.sMinMm = std::numeric_limits<double>::max();
    result.stats.sMaxMm = -std::numeric_limits<double>::max();

    for (int i = 0; i < thetaCount; ++i) {
        const double theta = kTwoPi * static_cast<double>(i) / static_cast<double>(thetaCount);
        const double outerBoundaryS = interpolateSAtTheta(outerSorted, theta);
        const double innerBoundaryS = interpolateSAtTheta(innerSorted, theta);
        const double outerStartS = input.side == EndCopeSide::Start ? outerBoundaryS : 0.0;
        const double outerEndS = input.side == EndCopeSide::Start ? farS : outerBoundaryS;
        const double innerStartS = input.side == EndCopeSide::Start ? innerBoundaryS : 0.0;
        const double innerEndS = input.side == EndCopeSide::Start ? farS : innerBoundaryS;
        for (int k = 0; k <= axialCount; ++k) {
            const double t = static_cast<double>(k) / static_cast<double>(axialCount);
            const double outerS = outerStartS + (outerEndS - outerStartS) * t;
            const double innerS = innerStartS + (innerEndS - innerStartS) * t;
            outer[i][k] = pointAt(outerS, theta, input.outerRadiusMm);
            inner[i][k] = pointAt(innerS, theta, input.innerRadiusMm);
            result.stats.sMinMm = std::min(result.stats.sMinMm, std::min(outerS, innerS));
            result.stats.sMaxMm = std::max(result.stats.sMaxMm, std::max(outerS, innerS));
        }
    }

    BRepBuilderAPI_Sewing sewing(kDistanceToleranceMm);
    bool failed = false;
    int faceCount = 0;
    int skippedCellCount = 0;
    auto isSkipped = [&](int thetaIndex, int axialIndex) {
        const int wrappedTheta = (thetaIndex + thetaCount) % thetaCount;
        if (axialIndex < 0 || axialIndex >= axialCount) {
            return false;
        }
        return skip[wrappedTheta][axialIndex];
    };

    for (int i = 0; i < thetaCount; ++i) {
        const int j = (i + 1) % thetaCount;
        for (int k = 0; k < axialCount; ++k) {
            if (skip[i][k]) {
                ++skippedCellCount;
                continue;
            }
            failed = failed ||
                !addQuad(sewing, outer[i][k], outer[j][k], outer[j][k + 1], outer[i][k + 1], faceCount) ||
                !addQuad(sewing, inner[j][k], inner[i][k], inner[i][k + 1], inner[j][k + 1], faceCount);
        }
    }

    for (int i = 0; i < thetaCount; ++i) {
        const int j = (i + 1) % thetaCount;
        for (int k = 0; k < axialCount; ++k) {
            if (!skip[i][k]) {
                continue;
            }
            if (!isSkipped(i, k - 1)) {
                failed = failed || !addQuad(sewing, outer[i][k], outer[j][k], inner[j][k], inner[i][k], faceCount);
            }
            if (!isSkipped(i, k + 1)) {
                failed = failed || !addQuad(sewing, outer[j][k + 1], outer[i][k + 1], inner[i][k + 1], inner[j][k + 1], faceCount);
            }
            if (!isSkipped(i - 1, k)) {
                failed = failed || !addQuad(sewing, outer[i][k + 1], outer[i][k], inner[i][k], inner[i][k + 1], faceCount);
            }
            if (!isSkipped(i + 1, k)) {
                failed = failed || !addQuad(sewing, outer[j][k], outer[j][k + 1], inner[j][k + 1], inner[j][k], faceCount);
            }
        }
    }

    for (int i = 0; i < thetaCount; ++i) {
        const int j = (i + 1) % thetaCount;
        failed = failed ||
            !addQuad(sewing, outer[j][0], outer[i][0], inner[i][0], inner[j][0], faceCount) ||
            !addQuad(sewing, outer[i][axialCount], outer[j][axialCount], inner[j][axialCount], inner[i][axialCount], faceCount);
    }

    result.stats.faceCount = faceCount;
    result.stats.sideHoleCellCount = skippedCellCount;
    if (skippedCellCount == 0) {
        result.warnings << QStringLiteral("Parametric side notch did not cover any sampled tube cells; increase sampling or inspect loop coordinates.");
    }
    if (failed) {
        result.warnings << QStringLiteral("Failed to create one or more parametric side-notch faces.");
        return result;
    }

    sewing.Perform();
    TopoDS_Shape sewnShape = sewing.SewedShape();

    TopoDS_Shell shell = largestShellIn(sewnShape);

    if (shell.IsNull()) {
        result.warnings << QStringLiteral("Failed to sew parametric side-notch faces into a shell.");
        return result;
    }

    BRepBuilderAPI_MakeSolid solidMaker(shell);
    if (!solidMaker.IsDone() || solidMaker.Solid().IsNull()) {
        result.warnings << QStringLiteral("Failed to build parametric side-notch solid.");
        return result;
    }

    TopoDS_Solid solid = solidMaker.Solid();
    BRepCheck_Analyzer analyzer(solid);
    if (!analyzer.IsValid()) {
        result.warnings << QStringLiteral("Parametric side-notch solid failed topology validation.");
        return result;
    }

    result.shape = solid;
    return result;
}

} // namespace

ParametricEndCopeResult ParametricEndCopeBuilder::build(const ParametricEndCopeInput& input) const {
    ParametricEndCopeResult result;
    result.stats.thetaSampleCount = input.thetaSampleCount;
    result.stats.axialSampleCount = input.axialSampleCount;
    result.stats.sideHoleCount = static_cast<int>(input.sideHoles.size());

    if (!validInput(input, result.warnings)) {
        return result;
    }

    if (!input.sideHoles.empty()) {
        return buildWithBoundarySideHole(input);
    }

    const std::vector<MaterialPoint> outerSorted = sortedLoop0To2Pi(input.outerLoop.materialPoints);
    const std::vector<MaterialPoint> innerSorted = sortedLoop0To2Pi(input.innerLoop.materialPoints);
    result.stats.outerSampleCount = input.thetaSampleCount;
    result.stats.innerSampleCount = input.thetaSampleCount;

    std::vector<gp_Pnt> outerBoundary;
    std::vector<gp_Pnt> innerBoundary;
    std::vector<gp_Pnt> outerFar;
    std::vector<gp_Pnt> innerFar;
    outerBoundary.reserve(input.thetaSampleCount);
    innerBoundary.reserve(input.thetaSampleCount);
    outerFar.reserve(input.thetaSampleCount);
    innerFar.reserve(input.thetaSampleCount);

    const double farS = input.side == EndCopeSide::Start ? input.developedLengthMm : 0.0;
    result.stats.sMinMm = std::numeric_limits<double>::max();
    result.stats.sMaxMm = -std::numeric_limits<double>::max();

    for (int i = 0; i < input.thetaSampleCount; ++i) {
        const double theta = kTwoPi * static_cast<double>(i) / static_cast<double>(input.thetaSampleCount);
        const double outerS = interpolateSAtTheta(outerSorted, theta);
        const double innerS = interpolateSAtTheta(innerSorted, theta);
        outerBoundary.push_back(pointAt(outerS, theta, input.outerRadiusMm));
        innerBoundary.push_back(pointAt(innerS, theta, input.innerRadiusMm));
        outerFar.push_back(pointAt(farS, theta, input.outerRadiusMm));
        innerFar.push_back(pointAt(farS, theta, input.innerRadiusMm));
        result.stats.sMinMm = std::min(result.stats.sMinMm, std::min({outerS, innerS, farS}));
        result.stats.sMaxMm = std::max(result.stats.sMaxMm, std::max({outerS, innerS, farS}));
    }

    BRepBuilderAPI_Sewing sewing(kDistanceToleranceMm);
    bool failed = false;
    int faceCount = 0;
    for (int i = 0; i < input.thetaSampleCount; ++i) {
        const int j = (i + 1) % input.thetaSampleCount;

        failed = failed ||
            !addQuad(sewing, outerBoundary[i], outerBoundary[j], outerFar[j], outerFar[i], faceCount) ||
            !addQuad(sewing, innerBoundary[j], innerBoundary[i], innerFar[i], innerFar[j], faceCount) ||
            !addQuad(sewing, outerBoundary[j], outerBoundary[i], innerBoundary[i], innerBoundary[j], faceCount) ||
            !addQuad(sewing, outerFar[i], outerFar[j], innerFar[j], innerFar[i], faceCount);
    }

    result.stats.faceCount = faceCount;
    if (failed) {
        result.warnings << QStringLiteral("Failed to create one or more parametric end cope faces.");
        return result;
    }

    sewing.Perform();
    TopoDS_Shape sewnShape = sewing.SewedShape();

    TopoDS_Shell shell = largestShellIn(sewnShape);

    if (shell.IsNull()) {
        result.warnings << QStringLiteral("Failed to sew parametric end cope faces into a shell.");
        return result;
    }

    BRepBuilderAPI_MakeSolid solidMaker(shell);
    if (!solidMaker.IsDone() || solidMaker.Solid().IsNull()) {
        result.warnings << QStringLiteral("Failed to build parametric end cope solid.");
        return result;
    }

    TopoDS_Solid solid = solidMaker.Solid();
    BRepCheck_Analyzer analyzer(solid);
    if (!analyzer.IsValid()) {
        result.warnings << QStringLiteral("Parametric end cope solid failed topology validation.");
        return result;
    }

    result.shape = solid;
    return result;
}

} // namespace TubeCAD::Export
