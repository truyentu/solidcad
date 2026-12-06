// libs/TubeCAD.SheetMetalCore/include/TubeCAD/SheetMetalCore/SheetMetalModel.h
// Layer 2 SheetMetalAssembly, SheetMetalPart, BendTree & BaseFlangeSpec (ZERO VTK/QtGui/QtWidgets).
#pragma once

#include <TubeCAD/Geometry/Math/Plane.h>
#include <TubeCAD/Geometry/Math/Point3.h>
#include <TubeCAD/Geometry/Math/Vector3.h>
#include <TubeCAD/SheetMetalCore/SheetMetalGeometryTypes.h>
#include <TubeCAD/SheetMetalCore/ShopRuleCatalog.h>

#include <QJsonObject>
#include <QString>
#include <TopoDS_Shape.hxx>

#include <optional>
#include <utility>
#include <vector>

namespace TubeCAD::SheetMetalCore {

enum class BendDirection {
    Up = 0,
    Down = 1
};

enum class BendEdgeState {
    Bend = 0,
    Rip = 1
};

enum class SheetOpKind {
    BaseFlange = 0,
    EdgeFlange = 1,
    MiterFlange = 2,
    Hem = 3,
    Jog = 4,
    SketchedBend = 5,
    ClosedCorner = 6,
    WeldedCorner = 7,
    BreakCorner = 8,
    CornerRelief = 9,
    NormalCut = 10,
    BendNotch = 11,
    LaserEtch = 12,
    TabAndSlot = 13,
    ConvertOrStepUnfold = 14,
    Unfold = 15,
    Fold = 16
};

struct BendLocalOverride {
    std::optional<double> insideRadiusMm;
    std::optional<double> kFactor;
    std::optional<AutoReliefShape> reliefShape;
    std::optional<double> reliefRatio;

    bool hasAny() const noexcept {
        return insideRadiusMm.has_value() || kFactor.has_value() ||
               reliefShape.has_value() || reliefRatio.has_value();
    }
};

struct BendNode {
    int id = 0;
    int sequenceOrder = 1;
    int sourceOpId = 0;
    int parentFlangeId = 0;
    int childFlangeId = -1;
    BendDirection direction = BendDirection::Up;
    BendEdgeState edgeState = BendEdgeState::Bend;
    double bendAngleDeg = 90.0;
    double bendLineLengthMm = 0.0;
    Geometry::Point3 bendAxisOrigin;
    Geometry::Vector3 bendAxisDir = Geometry::Vector3(0.0, 0.0, 1.0);
    BendLocalOverride localOverride;
    double computedAllowanceMm = 0.0;
    double computedDeductionMm = 0.0;
    double computedOssbMm = 0.0;
    bool isHem = false;
    double hemGapMm = 0.0;
    bool unfoldedInHistory = false;

    double effectiveRadiusMm(const ShopRuleSpec& rule) const noexcept {
        return localOverride.insideRadiusMm.value_or(rule.insideRadiusMm);
    }
    double effectiveKFactor(const ShopRuleSpec& rule) const noexcept {
        return localOverride.kFactor.value_or(rule.kFactor);
    }
};

struct BaseFlangeSpec {
    bool isOpenContour = false;
    std::vector<std::pair<double, double>> openPolyline2D;
    std::vector<std::vector<std::pair<double, double>>> closedLoops2D;
    Geometry::Plane hostPlane;
    QString hostReferenceName = QStringLiteral("Front Plane");
    bool midPlane = true;
    double extrudeDepth1Mm = 80.0;
    double extrudeDepth2Mm = 0.0;
    bool reverseThicknessSide = false;
    bool symmetricThickness = false;
    bool mergeWithExistingBody = false;
    BendLocalOverride localOverride;
};

struct SheetOpRecord {
    int id = 0;
    SheetOpKind kind = SheetOpKind::BaseFlange;
    QString name;
    bool suppressed = false;
    std::optional<BaseFlangeSpec> baseFlange;
    QJsonObject extraParams;
};

struct FlatBlankMetrics {
    bool valid = false;
    double developedLengthMm = 0.0;
    double developedWidthMm = 0.0;
    double flatAreaMm2 = 0.0;
    int bendCount = 0;
};

class SheetMetalPart {
public:
    int id = 0;
    QString name = QStringLiteral("SheetMetal1");
    ShopRuleSpec activeRule;
    std::vector<SheetOpRecord> operations;
    std::vector<BendNode> bendTree;
    std::vector<FlangeFaceNode> flangeTree;
    std::vector<EtchPolyline2D> etchStrokes;
    std::vector<BendNotchRecord> bendNotches;
    std::vector<CornerReliefRecord> cornerReliefs;
    std::vector<WeldedCornerRecord> weldedCorners;
    TopoDS_Shape foldedShape;
    FlatBlankMetrics flatMetrics;
    int rollbackAfterOpId = -1;
    bool noBendsActive = false;

    bool applyShopRule(const ShopRuleSpec& newRule,
                       bool keepLocalOverrides,
                       RuleValidationResult* outValidation = nullptr);

    bool setBendLocalOverride(int bendId,
                              const BendLocalOverride& overrideSpec,
                              QString* errorOut = nullptr);

    bool rebuild(QString* errorOut = nullptr);

    BendNode* findBendById(int bendId);
    const BendNode* findBendById(int bendId) const;
    FlangeFaceNode* findFlangeById(int flangeId);
    const FlangeFaceNode* findFlangeById(int flangeId) const;
    int allocateFlangeId() const noexcept;
    int allocateBendId() const noexcept;
};

class SheetMetalAssembly {
public:
    SheetMetalAssembly();

    ShopRuleCatalog& ruleCatalog() noexcept { return m_ruleCatalog; }
    const ShopRuleCatalog& ruleCatalog() const noexcept { return m_ruleCatalog; }

    std::vector<SheetMetalPart>& parts() noexcept { return m_parts; }
    const std::vector<SheetMetalPart>& parts() const noexcept { return m_parts; }

    bool empty() const noexcept { return m_parts.empty(); }
    void clear();

    int allocatePartId() noexcept { return m_nextPartId++; }
    int allocateOpId() noexcept { return m_nextOpId++; }
    int nextPartId() const noexcept { return m_nextPartId; }
    int nextOpId() const noexcept { return m_nextOpId; }
    void setNextIds(int nextPart, int nextOp) noexcept {
        m_nextPartId = (nextPart > 0) ? nextPart : 1;
        m_nextOpId = (nextOp > 0) ? nextOp : 1;
    }

    SheetMetalPart* findPartById(int partId);
    const SheetMetalPart* findPartById(int partId) const;
    SheetMetalPart& addPart(SheetMetalPart part);
    bool removePartById(int partId);

private:
    ShopRuleCatalog m_ruleCatalog;
    std::vector<SheetMetalPart> m_parts;
    int m_nextPartId = 1;
    int m_nextOpId = 1;
};

} // namespace TubeCAD::SheetMetalCore
