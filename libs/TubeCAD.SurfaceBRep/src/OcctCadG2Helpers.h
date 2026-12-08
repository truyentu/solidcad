// libs/TubeCAD.SurfaceBRep/src/OcctCadG2Helpers.h
// Internal OCCT target-surface II-form query, tangent frame, and G0/G1/G2 metric helpers.
// STRICT LAYER PURITY: ZERO Qt, ZERO VTK, EIGEN_MPL2_ONLY.
#pragma once

#include <TubeCAD/SurfaceBRep/OcctCadG2CurvatureMatcher.h>
#include <TubeCAD/SubDCore/OpenSubdivEvaluator.h>

#include <BRepAdaptor_Surface.hxx>
#include <Geom_Curve.hxx>
#include <Geom_Surface.hxx>
#include <TopLoc_Location.hxx>
#include <TopoDS_Face.hxx>

#include <Eigen/Core>
#include <Eigen/SparseCore>

#include <unordered_set>
#include <utility>
#include <vector>

namespace TubeCAD::SurfaceBRep::detail {

constexpr double kG2RadToDeg = 180.0 / 3.14159265358979323846;

struct G2SampleSpec {
    int baseFaceIdx = -1;
    int localEdge = 0; // 0:v=0, 1:u=1, 2:v=1, 3:u=0
    double u = 0.0, v = 0.0, uIn = 0.0, vIn = 0.0;
    bool isChainEndpoint = false;
    bool isEdgeInterior = false;
    bool touchesOpenCorner = false;
    SubDCore::LimitStencilRow stencil;
    SubDCore::LimitStencilRow stencilIn;
};

struct TargetSurfQuery {
    Eigen::Vector3d point = Eigen::Vector3d::Zero();
    Eigen::Vector3d curveTangent = Eigen::Vector3d::UnitX();
    Eigen::Vector3d normal = Eigen::Vector3d::UnitZ();
    Eigen::Vector3d dU = Eigen::Vector3d::UnitX();
    Eigen::Vector3d dV = Eigen::Vector3d::UnitY();
    double Lt = 0.0, Mt = 0.0, Nt = 0.0;
    double Et = 1.0, Ft = 0.0, Gt = 1.0;
    double maxPrincipalAbsK = 0.0;
    bool hasTangent = false;
    bool hasNormal = false;
    bool hasCurvature = false;
};

struct TargetCadContext {
    Handle(Geom_Curve) edgeCurve;
    double eFirst = 0.0, eLast = 0.0;
    Handle(Geom_Surface) rawFaceSurf;
    TopLoc_Location faceLoc;
    BRepAdaptor_Surface faceAdapt;
    TopoDS_Face targetFace;
    bool flipNormal = false;
};

struct NormalEqBuilder {
    std::vector<Eigen::Triplet<double>> trips;
    Eigen::VectorXd rhs;
    explicit NormalEqBuilder(int nDof) : rhs(Eigen::VectorXd::Zero(nDof)) {}
    void addRow(const std::vector<std::pair<int, double>>& row, double bVal);
};

bool solve2x2Sym(double e, double f, double g, double r0, double r1, double& a, double& b) noexcept;
bool evalTargetII(const TargetSurfQuery& q, const Eigen::Vector3d& d1, const Eigen::Vector3d& d2, double& out) noexcept;
bool queryTargetSurface(const Eigen::Vector3d& pt, const TargetCadContext& ctx, TargetSurfQuery& out);
void evalStencil2nd(const SubDCore::LimitStencilRow& st, const std::vector<Eigen::Vector3d>& verts,
                    SubDCore::LimitSample& out);
bool computeTangentFrame(const Eigen::Vector3d& normal, const Eigen::Vector3d& prefAlong,
                         const Eigen::Vector3d& fallbackAlong, Eigen::Vector3d& outTb, Eigen::Vector3d& outTp) noexcept;
Eigen::Vector3d alignedNormal(const Eigen::Vector3d& nLocal, const Eigen::Vector3d& nRef) noexcept;
bool isWellConditionedNormal(const SubDCore::LimitSample& ls) noexcept;
std::unordered_set<int> collectNextRing(const SubDCore::SubDCage& cage,
                                        const std::unordered_set<int>& seed,
                                        const std::unordered_set<int>& excl);
void measureFinalG2Metrics(const SubDCore::OpenSubdivEvaluator& eval,
                           const std::vector<G2SampleSpec>& samples,
                           const TargetCadContext& ctx,
                           const CadG2MatchOptions& opts,
                           CadG2MatchResult& res);

} // namespace TubeCAD::SurfaceBRep::detail
