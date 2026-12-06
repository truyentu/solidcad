// libs/TubeCAD.Model/include/TubeCAD/Model/Features/HoleWizardHostOps.h
// Layer 2 pure CAD math & TopoRef v2 face/edge hosting for HoleWizardFeature (0% VTK/QtGui).
#pragma once

#include <TubeCAD/Geometry/Math/Plane.h>
#include <TubeCAD/Model/Core/TopoRef.h>

#include <Eigen/Core>
#include <QString>
#include <TopoDS_Edge.hxx>
#include <TopoDS_Face.hxx>

#include <array>
#include <optional>
#include <vector>

namespace TubeCAD::Model {

class IFeature;
class Sketch;

/**
 * @brief ISO 273 metric clearance hole fit series (B2-02).
 */
enum class HoleClearanceFit {
    Close = 0,  // Fine series
    Normal = 1, // Medium series (default, matches v2 legacy clearanceDiaMm)
    Loose = 2   // Coarse series
};

/**
 * @brief Parametric positioning mode for HoleWizardFeature (B2-02).
 */
enum class HolePositionMode {
    LegacyWorldPoints = 0, // Static world XYZ (100% .tcproj v2 backward-compat)
    FaceUV = 1,            // hostFaceRef (TopoRef v2) + 2D (u, v) centers on host face
    FaceTwoEdgeOffset = 2, // hostFaceRef + 2 linear edges (TopoRef v2) + dist1 / dist2
    PositionSketch2D = 3   // Host-attached 2D Sketch whose standalone points drive holes
};

struct HoleHostSupport {
    TopoRef hostFaceRef{};
    std::array<double, 3> refNormalWorld = {0.0, 0.0, 1.0};
    std::array<double, 3> refUAxisWorld = {1.0, 0.0, 0.0};
    bool valid = false;
};

struct HoleEdgeOffsetConstraint {
    TopoRef edge1Ref{};
    TopoRef edge2Ref{};
    double dist1Mm = 15.0;
    double dist2Mm = 15.0;
    int sign1 = 1;
    int sign2 = 1;
};

struct ResolvedHoleEntries {
    bool ok = false;
    bool danglingTopoRef = false;
    QString errorMessage;
    Geometry::Plane hostPlane = Geometry::Plane::XY();
    Eigen::Vector3d holeAxisIntoBody = Eigen::Vector3d(0.0, 0.0, -1.0);
    std::vector<Eigen::Vector3d> entryPointsWorld;
};

class HoleWizardHostOps {
public:
    static double iso273ClearanceDiameterMm(const QString& boltSize, HoleClearanceFit fit);
    static QString clearanceFitToString(HoleClearanceFit fit);
    static bool parseClearanceFit(const QString& text, HoleClearanceFit& out);

    static QString positionModeToString(HolePositionMode mode);
    static bool parsePositionMode(const QString& text, HolePositionMode& out);

    static bool captureHostSupport(
        const IFeature& targetBody,
        int bodyId,
        const TopoDS_Face& planarFace,
        HoleHostSupport& outSupport,
        Geometry::Plane& outHostPlane);

    static bool captureEdgeOffsetConstraint(
        const IFeature& targetBody,
        int bodyId,
        const Geometry::Plane& hostPlane,
        const TopoDS_Edge& edge1,
        const TopoDS_Edge& edge2,
        double dist1Mm,
        double dist2Mm,
        HoleEdgeOffsetConstraint& outConstraint,
        QString* errorOut = nullptr);

    static bool resolveHostPlane(
        const HoleHostSupport& support,
        const IFeature& targetBody,
        Geometry::Plane& outPlane,
        bool& outDangling,
        QString& outError);

    static bool resolveTwoEdgeOffsetUV(
        const Geometry::Plane& hostPlane,
        const IFeature& targetBody,
        const HoleEdgeOffsetConstraint& constraint,
        Eigen::Vector2d& outUV,
        bool& outDangling,
        QString& outError);

    static ResolvedHoleEntries resolveLiveEntries(
        HolePositionMode mode,
        const IFeature& targetBody,
        const HoleHostSupport& hostSupport,
        const std::vector<Eigen::Vector2d>& localUVPositions,
        const std::optional<HoleEdgeOffsetConstraint>& twoEdgeOffset,
        const Sketch* positionSketch);
};

} // namespace TubeCAD::Model
