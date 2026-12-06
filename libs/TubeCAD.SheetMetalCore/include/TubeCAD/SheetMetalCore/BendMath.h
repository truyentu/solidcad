// libs/TubeCAD.SheetMetalCore/include/TubeCAD/SheetMetalCore/BendMath.h
// Layer 2 SOLIDWORKS-compatible K-Factor / BA / OSSB / BD, Flange Position, Jog & Hem equations.
// STRICT LAYER PURITY: ZERO VTK, ZERO QtWidgets, ZERO QtGui.
#pragma once

#include <TubeCAD/SheetMetalCore/ShopRuleCatalog.h>

#include <QString>

#include <optional>
#include <vector>

namespace TubeCAD::SheetMetalCore {

enum class FlangeLengthDatum {
    OuterVirtualSharp = 0,
    InnerVirtualSharp = 1,
    TangentBend = 2
};

enum class FlangePosition {
    MaterialInside = 0,
    MaterialOutside = 1,
    BendOutside = 2,
    BendFromVirtualSharp = 3,
    TangentToBend = 4
};

enum class JogOffsetDimension {
    OutsideOffset = 0,
    InsideOffset = 1,
    OverallDimension = 2
};

enum class HemPosition {
    MaterialInside = 0,
    BendOutside = 1
};

struct BendAllowanceValues {
    bool valid = false;
    QString errorCode;
    double neutralOffsetMm = 0.0;
    double bendAllowanceMm = 0.0;
    double outsideSetbackMm = 0.0;
    double bendDeductionMm = 0.0;
};

class BendMath {
public:
    static BendAllowanceValues compute(double thicknessMm,
                                       double insideRadiusMm,
                                       double kFactor,
                                       double bendAngleDeg);

    static BendAllowanceValues computeWithRule(const ShopRuleSpec& rule,
                                               double bendAngleDeg,
                                               std::optional<double> radiusOverrideMm = std::nullopt,
                                               std::optional<double> kFactorOverride = std::nullopt);

    static double computeTwoLegFlatLengthOvs(double leg1OvsMm,
                                             double leg2OvsMm,
                                             double thicknessMm,
                                             double insideRadiusMm,
                                             double kFactor,
                                             double bendAngleDeg);

    static double computeOpenContourFlatLength(
        const std::vector<double>& outerSegmentLengthsMm,
        const std::vector<double>& bendAnglesDeg,
        const ShopRuleSpec& rule,
        const std::vector<std::optional<double>>& radiusOverrides = {},
        const std::vector<std::optional<double>>& kOverrides = {});

    static double computeFlangePositionBaseShiftMm(FlangePosition position,
                                                   double thicknessMm,
                                                   double insideRadiusMm,
                                                   double bendAngleDeg);

    static double computeFlangeOuterVirtualSharpLength(double inputLengthMm,
                                                       FlangeLengthDatum datum,
                                                       double thicknessMm,
                                                       double insideRadiusMm,
                                                       double bendAngleDeg);

    static double computeMinJogOverallHeightMm(double thicknessMm,
                                               double insideRadiusMm,
                                               double bendAngleDeg);

    static double computeJogFlatLengthFixProjected(double projectedLengthMm,
                                                   double offsetValueMm,
                                                   JogOffsetDimension dimMode,
                                                   double thicknessMm,
                                                   double insideRadiusMm,
                                                   double kFactor,
                                                   double bendAngleDeg);

    static double computeOpenHemFlatLength(double baseLengthMm,
                                           double hemLengthMm,
                                           double hemGapMm,
                                           HemPosition position,
                                           double thicknessMm,
                                           double kFactor);
};

} // namespace TubeCAD::SheetMetalCore
