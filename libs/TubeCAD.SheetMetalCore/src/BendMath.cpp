// libs/TubeCAD.SheetMetalCore/src/BendMath.cpp
// Layer 2 SOLIDWORKS-compatible K-Factor / BA / OSSB / BD, Flange Position, Jog & Hem equations.
// STRICT LAYER PURITY: ZERO VTK, ZERO QtWidgets, ZERO QtGui.
#include <TubeCAD/SheetMetalCore/BendMath.h>

#include <cmath>
#include <limits>

namespace TubeCAD::SheetMetalCore {

namespace {

constexpr double kPi = 3.14159265358979323846;

double degToRad(double deg) noexcept {
    return deg * (kPi / 180.0);
}

bool validAngleForStandardBend(double angleDeg) noexcept {
    return std::isfinite(angleDeg) && angleDeg > 0.0 && angleDeg < 180.0;
}

} // namespace

BendAllowanceValues BendMath::compute(double thicknessMm,
                                      double insideRadiusMm,
                                      double kFactor,
                                      double bendAngleDeg) {
    BendAllowanceValues out;
    if (!std::isfinite(thicknessMm) || thicknessMm <= 0.0 ||
        !std::isfinite(insideRadiusMm) || insideRadiusMm <= 0.0 ||
        !std::isfinite(kFactor) || kFactor <= 0.0 || kFactor >= 1.0 ||
        !validAngleForStandardBend(bendAngleDeg)) {
        out.valid = false;
        out.errorCode = QStringLiteral("ERR_INVALID_BEND_MATH_INPUT");
        return out;
    }

    const double neutralOffset = kFactor * thicknessMm;
    const double ba = kPi * (insideRadiusMm + neutralOffset) * (bendAngleDeg / 180.0);
    const double ossb = std::tan(degToRad(bendAngleDeg * 0.5)) * (insideRadiusMm + thicknessMm);
    const double bd = 2.0 * ossb - ba;

    out.valid = true;
    out.neutralOffsetMm = neutralOffset;
    out.bendAllowanceMm = ba;
    out.outsideSetbackMm = ossb;
    out.bendDeductionMm = bd;
    return out;
}

BendAllowanceValues BendMath::computeWithRule(const ShopRuleSpec& rule,
                                              double bendAngleDeg,
                                              std::optional<double> radiusOverrideMm,
                                              std::optional<double> kFactorOverride) {
    const double r = radiusOverrideMm.value_or(rule.insideRadiusMm);
    const double k = kFactorOverride.value_or(rule.kFactor);
    BendAllowanceValues out = compute(rule.thicknessMm, r, k, bendAngleDeg);
    if (!out.valid) {
        return out;
    }
    if (rule.allowanceMethod == BendAllowanceMethod::BendAllowance && !kFactorOverride.has_value()) {
        out.bendAllowanceMm = rule.fixedBendAllowanceMm;
        out.bendDeductionMm = 2.0 * out.outsideSetbackMm - out.bendAllowanceMm;
    } else if (rule.allowanceMethod == BendAllowanceMethod::BendDeduction && !kFactorOverride.has_value()) {
        out.bendDeductionMm = rule.fixedBendDeductionMm;
        out.bendAllowanceMm = 2.0 * out.outsideSetbackMm - out.bendDeductionMm;
    }
    return out;
}

double BendMath::computeTwoLegFlatLengthOvs(double leg1OvsMm,
                                           double leg2OvsMm,
                                           double thicknessMm,
                                           double insideRadiusMm,
                                           double kFactor,
                                           double bendAngleDeg) {
    if (!std::isfinite(leg1OvsMm) || !std::isfinite(leg2OvsMm)) {
        return std::numeric_limits<double>::quiet_NaN();
    }
    const BendAllowanceValues bv = compute(thicknessMm, insideRadiusMm, kFactor, bendAngleDeg);
    if (!bv.valid) {
        return std::numeric_limits<double>::quiet_NaN();
    }
    return leg1OvsMm + leg2OvsMm - bv.bendDeductionMm;
}

double BendMath::computeOpenContourFlatLength(
    const std::vector<double>& outerSegmentLengthsMm,
    const std::vector<double>& bendAnglesDeg,
    const ShopRuleSpec& rule,
    const std::vector<std::optional<double>>& radiusOverrides,
    const std::vector<std::optional<double>>& kOverrides) {
    if (outerSegmentLengthsMm.empty() ||
        bendAnglesDeg.size() + 1U != outerSegmentLengthsMm.size()) {
        return std::numeric_limits<double>::quiet_NaN();
    }

    double sumOuter = 0.0;
    for (double len : outerSegmentLengthsMm) {
        if (!std::isfinite(len) || len <= 0.0) {
            return std::numeric_limits<double>::quiet_NaN();
        }
        sumOuter += len;
    }

    double sumBd = 0.0;
    for (size_t i = 0; i < bendAnglesDeg.size(); ++i) {
        const std::optional<double> rOv = (i < radiusOverrides.size()) ? radiusOverrides[i] : std::nullopt;
        const std::optional<double> kOv = (i < kOverrides.size()) ? kOverrides[i] : std::nullopt;
        const BendAllowanceValues bv = computeWithRule(rule, bendAnglesDeg[i], rOv, kOv);
        if (!bv.valid) {
            return std::numeric_limits<double>::quiet_NaN();
        }
        sumBd += bv.bendDeductionMm;
    }
    return sumOuter - sumBd;
}

double BendMath::computeFlangePositionBaseShiftMm(FlangePosition position,
                                                  double thicknessMm,
                                                  double insideRadiusMm,
                                                  double bendAngleDeg) {
    if (!std::isfinite(thicknessMm) || thicknessMm <= 0.0 ||
        !std::isfinite(insideRadiusMm) || insideRadiusMm <= 0.0 ||
        !validAngleForStandardBend(bendAngleDeg)) {
        return std::numeric_limits<double>::quiet_NaN();
    }
    const double halfRad = degToRad(bendAngleDeg * 0.5);
    const double ossb = std::tan(halfRad) * (insideRadiusMm + thicknessMm);
    const double issb = std::tan(halfRad) * insideRadiusMm;
    switch (position) {
    case FlangePosition::MaterialInside:
        return 0.0;
    case FlangePosition::MaterialOutside:
        return thicknessMm / std::sin(degToRad(bendAngleDeg));
    case FlangePosition::BendOutside:
        return ossb;
    case FlangePosition::BendFromVirtualSharp:
        return ossb - issb;
    case FlangePosition::TangentToBend:
        return (bendAngleDeg > 90.0) ? (insideRadiusMm + thicknessMm) : ossb;
    }
    return 0.0;
}

double BendMath::computeFlangeOuterVirtualSharpLength(double inputLengthMm,
                                                     FlangeLengthDatum datum,
                                                     double thicknessMm,
                                                     double insideRadiusMm,
                                                     double bendAngleDeg) {
    if (!std::isfinite(inputLengthMm) || inputLengthMm <= 0.0 ||
        !std::isfinite(thicknessMm) || thicknessMm <= 0.0 ||
        !std::isfinite(insideRadiusMm) || insideRadiusMm <= 0.0 ||
        !validAngleForStandardBend(bendAngleDeg)) {
        return std::numeric_limits<double>::quiet_NaN();
    }
    const double halfRad = degToRad(bendAngleDeg * 0.5);
    switch (datum) {
    case FlangeLengthDatum::OuterVirtualSharp:
        return inputLengthMm;
    case FlangeLengthDatum::InnerVirtualSharp:
        return inputLengthMm + thicknessMm * std::tan(halfRad);
    case FlangeLengthDatum::TangentBend: {
        const double ossb = std::tan(halfRad) * (insideRadiusMm + thicknessMm);
        const double rOut = insideRadiusMm + thicknessMm;
        const double delta = ossb - rOut;
        return inputLengthMm + delta;
    }
    }
    return inputLengthMm;
}

double BendMath::computeMinJogOverallHeightMm(double thicknessMm,
                                              double insideRadiusMm,
                                              double bendAngleDeg) {
    if (!std::isfinite(thicknessMm) || thicknessMm <= 0.0 ||
        !std::isfinite(insideRadiusMm) || insideRadiusMm <= 0.0 ||
        !validAngleForStandardBend(bendAngleDeg)) {
        return std::numeric_limits<double>::quiet_NaN();
    }
    // S-bend (2 opposite bends) non-self-intersection condition (R75):
    // H_overall >= T + (2*R + T) * (1 - cos(A))
    return thicknessMm + (2.0 * insideRadiusMm + thicknessMm) * (1.0 - std::cos(degToRad(bendAngleDeg)));
}

double BendMath::computeJogFlatLengthFixProjected(double projectedLengthMm,
                                                  double offsetValueMm,
                                                  JogOffsetDimension dimMode,
                                                  double thicknessMm,
                                                  double insideRadiusMm,
                                                  double kFactor,
                                                  double bendAngleDeg) {
    if (!std::isfinite(projectedLengthMm) || projectedLengthMm <= 0.0 ||
        !std::isfinite(offsetValueMm) || offsetValueMm <= 0.0) {
        return std::numeric_limits<double>::quiet_NaN();
    }
    const BendAllowanceValues bv = compute(thicknessMm, insideRadiusMm, kFactor, bendAngleDeg);
    if (!bv.valid) {
        return std::numeric_limits<double>::quiet_NaN();
    }

    // Per SOLIDWORKS 2026 R75 icons:
    // OutsideOffset = top-to-top step height = H_overall - T
    // InsideOffset  = H_overall - 2*T
    // OverallDimension = H_overall
    double hOverall = offsetValueMm;
    if (dimMode == JogOffsetDimension::OutsideOffset) {
        hOverall = offsetValueMm + thicknessMm;
    } else if (dimMode == JogOffsetDimension::InsideOffset) {
        hOverall = offsetValueMm + 2.0 * thicknessMm;
    }

    const double minH = computeMinJogOverallHeightMm(thicknessMm, insideRadiusMm, bendAngleDeg);
    if (hOverall + 1e-9 < minH) {
        return std::numeric_limits<double>::quiet_NaN();
    }

    const double rad = degToRad(bendAngleDeg);
    const double sinA = std::sin(rad);
    const double cosA = std::cos(rad);
    const double tanHalf = std::tan(rad * 0.5);
    const double rMidSum = 2.0 * insideRadiusMm + thicknessMm;

    // Straight angled web length between the 2 opposite tangent points:
    const double webStraight = (hOverall - thicknessMm - rMidSum * (1.0 - cosA)) / sinA;
    // Horizontal span consumed by the angled web + 2 opposite arcs:
    const double horizConsumed = rMidSum * sinA + webStraight * cosA;
    // At 90 deg: webStraight = H_overall - 2*(R+T), horizConsumed = 2*R + T,
    // L_flat = (L_proj - horizConsumed) + webStraight + 2*BA = L_proj + H_overall - 4R - 3T + 2*BA.
    const double horizLegs = projectedLengthMm - horizConsumed;
    if (horizLegs <= 0.0) {
        return std::numeric_limits<double>::quiet_NaN();
    }
    (void)tanHalf;
    return horizLegs + webStraight + 2.0 * bv.bendAllowanceMm;
}

double BendMath::computeOpenHemFlatLength(double baseLengthMm,
                                          double hemLengthMm,
                                          double hemGapMm,
                                          HemPosition position,
                                          double thicknessMm,
                                          double kFactor) {
    if (!std::isfinite(baseLengthMm) || baseLengthMm <= 0.0 ||
        !std::isfinite(hemLengthMm) || hemLengthMm <= 0.0 ||
        !std::isfinite(hemGapMm) || hemGapMm <= 0.0 ||
        !std::isfinite(thicknessMm) || thicknessMm <= 0.0 ||
        !std::isfinite(kFactor) || kFactor <= 0.0 || kFactor >= 1.0) {
        return std::numeric_limits<double>::quiet_NaN();
    }

    // Per SOLIDWORKS 2026 R74 PM_hem_length.gif:
    // R_in = G / 2, R_out = G / 2 + T, L_hem_straight = L - R_out, BA_hem = pi * (G/2 + K*T)
    const double rIn = 0.5 * hemGapMm;
    const double rOut = rIn + thicknessMm;
    const double lHemStraight = hemLengthMm - rOut;
    if (lHemStraight < 0.0) {
        return std::numeric_limits<double>::quiet_NaN();
    }
    const double baHem = kPi * (rIn + kFactor * thicknessMm);
    const double baseStraight = (position == HemPosition::MaterialInside)
                                    ? (baseLengthMm - rOut)
                                    : baseLengthMm;
    if (baseStraight < 0.0) {
        return std::numeric_limits<double>::quiet_NaN();
    }
    return baseStraight + baHem + lHemStraight;
}

} // namespace TubeCAD::SheetMetalCore
