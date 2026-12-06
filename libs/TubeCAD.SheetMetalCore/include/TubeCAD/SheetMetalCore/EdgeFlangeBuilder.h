// libs/TubeCAD.SheetMetalCore/include/TubeCAD/SheetMetalCore/EdgeFlangeBuilder.h
// Layer 2 Edge Flange Engine: Multi-Edge Auto-Miter, 3 Datums, 5 Positions, Profile Edit, Up-to-STL.
// STRICT LAYER PURITY: ZERO VTK, ZERO QtWidgets, ZERO QtGui.
#pragma once

#include <TubeCAD/Scan/ImmutableRawMesh.h>
#include <TubeCAD/Scan/ScanBvh.h>
#include <TubeCAD/Scan/ScanTransform.h>
#include <TubeCAD/SheetMetalCore/BendMath.h>
#include <TubeCAD/SheetMetalCore/SheetMetalModel.h>

#include <QString>
#include <TopoDS_Shape.hxx>

#include <memory>
#include <optional>
#include <vector>

namespace TubeCAD::SheetMetalCore {

enum class EdgeFlangeEndCondition {
    Blind = 0,
    UpToVertex = 1,
    UpToEdgeMerge = 2,
    UpToStl = 3
};

struct EdgeFlangeEdgeProfileEdit {
    int edgeIndex = -1;
    double startInsetMm = 0.0;
    double endInsetMm = 0.0;
    double startBevelMm = 0.0;
    double endBevelMm = 0.0;
};

struct EdgeFlangeSpec {
    int parentFlangeId = 0;
    std::vector<int> edgeIndices;
    double angleDeg = 90.0;
    double lengthMm = 45.0;
    FlangeLengthDatum lengthDatum = FlangeLengthDatum::OuterVirtualSharp;
    FlangePosition flangePosition = FlangePosition::MaterialInside;
    EdgeFlangeEndCondition endCondition = EdgeFlangeEndCondition::Blind;
    BendDirection direction = BendDirection::Up;
    bool autoMiter = true;
    double miterGapMm = 0.50;
    bool trimSideBends = true;
    bool autoReliefEnabled = true;
    std::optional<AutoReliefShape> reliefShapeOverride;
    std::optional<double> reliefRatioOverride;
    std::optional<double> forcedReliefDepthMm;
    double weldGapMm = 1.00;
    std::vector<EdgeFlangeEdgeProfileEdit> profileEdits;
    BendLocalOverride localOverride;
};

struct EdgeFlangeScanTarget {
    std::shared_ptr<const Scan::ImmutableRawMesh> rawMesh;
    std::shared_ptr<const Scan::ScanBvh> bvh;
    Scan::ScanTransform transform;

    bool isValid() const noexcept {
        return rawMesh && !rawMesh->empty() && bvh && !bvh->empty();
    }
};

struct EdgeFlangeResult {
    bool valid = false;
    QString errorCode;
    QString errorMessage;
    TopoDS_Shape foldedShape;
    std::vector<int> addedFlangeIds;
    std::vector<int> addedBendIds;
    double measuredMinMiterGapMm = 0.0;
    double minStlClearanceMm = 0.0;
    double maxStlClearanceMm = 0.0;
    FlatBlankMetrics flatMetrics;
};

class EdgeFlangeBuilder {
public:
    static EdgeFlangeResult apply(SheetMetalPart& part,
                                  const EdgeFlangeSpec& spec,
                                  const EdgeFlangeScanTarget* scanTarget = nullptr,
                                  int sourceOpId = 0);

    static bool updateFlangeDirect(SheetMetalPart& part,
                                   int flangeId,
                                   double newLengthMm,
                                   double newAngleDeg,
                                   QString* errorOut = nullptr);

    // Internal Up-to-STL helper exposed for unit testing & reuse
    static bool sampleStlEdgeProfile(const Geometry::Plane& basePlane,
                                     const Geometry::Point3& edgeStartWorld,
                                     const Geometry::Point3& edgeEndWorld,
                                     const Geometry::Vector3& flangeDirWorld,
                                     const Geometry::Vector3& thicknessNormalWorld,
                                     double thicknessMm,
                                     double weldGapMm,
                                     double bendOffsetAlongDirMm,
                                     const EdgeFlangeScanTarget& target,
                                     std::vector<double>& outHeightsAlongDirMm,
                                     double& outMinClearanceMm,
                                     double& outMaxClearanceMm,
                                     QString* errorOut = nullptr);
};

} // namespace TubeCAD::SheetMetalCore
