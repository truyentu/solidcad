// libs/TubeCAD.Model/src/Sketch/ClosedProfileMath.h
#pragma once

#include <TubeCAD/Model/Sketch/ClosedProfileFinder.h>

#include <Eigen/Core>
#include <vector>

namespace TubeCAD::Model::Detail {

constexpr double kPi = 3.14159265358979323846;
constexpr double kTwoPi = 2.0 * kPi;

double wrap2Pi(double a);
double wrapPi(double a);
double ccwDelta(double a0, double a1);
double edgeSignedSweep(const ProfileEdge2D& e);
double cross2(const Eigen::Vector2d& a, const Eigen::Vector2d& b);

struct RawCurve {
    ProfileEdgeKind kind = ProfileEdgeKind::Line;
    int entityId = -1;
    Eigen::Vector2d p0{0.0, 0.0};
    Eigen::Vector2d p1{0.0, 0.0};
    Eigen::Vector2d center{0.0, 0.0};
    double radius = 0.0;
    double startAngle = 0.0;
    double sweep = 0.0;

    Eigen::Vector2d evalAngle(double ang) const;
    Eigen::Vector2d evalParam(double s) const;
    bool angleToParam(double ang, double tolMm, double& outParam) const;
};

struct LoopCandidate {
    std::vector<ProfileEdge2D> edges;
    std::vector<Eigen::Vector2d> polygon;
    double signedArea = 0.0;
    Eigen::Vector2d bboxMin{0.0, 0.0};
    Eigen::Vector2d bboxMax{0.0, 0.0};
    Eigen::Vector2d samplePt{0.0, 0.0};
};

std::vector<RawCurve> extractRawCurves(const Sketch& sketch, double mergeTolMm);

void intersectCurvePair(const RawCurve& a, const RawCurve& b, double tol,
                        std::vector<double>& sa, std::vector<double>& sb,
                        bool* strictCross = nullptr);

double computeLoopSignedArea(const std::vector<ProfileEdge2D>& edges);
std::vector<Eigen::Vector2d> tessellateLoop(const std::vector<ProfileEdge2D>& edges);
Eigen::Vector2d computePolygonCentroid(const std::vector<Eigen::Vector2d>& poly);
LoopCandidate makeLoopCandidate(std::vector<ProfileEdge2D> edges, double area);
bool loopContainsPoint(const LoopCandidate& loop, const Eigen::Vector2d& pt);
std::vector<ProfileEdge2D> reverseLoopToCW(const std::vector<ProfileEdge2D>& ccwEdges);

} // namespace TubeCAD::Model::Detail
