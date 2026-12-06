// libs/TubeCAD.SheetMetalCore/src/SheetMetalModel.cpp
// Layer 2 SheetMetalAssembly, SheetMetalPart & BendTree lifecycle (ZERO VTK/QtGui/QtWidgets).
#include <TubeCAD/SheetMetalCore/SheetMetalModel.h>
#include <TubeCAD/SheetMetalCore/BaseFlangeBuilder.h>
#include <TubeCAD/SheetMetalCore/BendMath.h>
#include "SheetMetalOcctHelpers.h"

#include <BRepCheck_Analyzer.hxx>

#include <algorithm>
#include <cmath>

namespace TubeCAD::SheetMetalCore {

namespace {

bool validateLocalOverride(const BendLocalOverride& ov, QString* errorOut) {
    if (ov.insideRadiusMm.has_value()) {
        const double r = *ov.insideRadiusMm;
        if (!std::isfinite(r) || r <= 0.0 || r > 500.0) {
            if (errorOut) *errorOut = QStringLiteral("ERR_INVALID_SM_RULE: local insideRadiusMm");
            return false;
        }
    }
    if (ov.kFactor.has_value()) {
        const double k = *ov.kFactor;
        if (!std::isfinite(k) || k <= 0.0 || k >= 1.0) {
            if (errorOut) *errorOut = QStringLiteral("ERR_INVALID_SM_RULE: local kFactor");
            return false;
        }
    }
    if (ov.reliefRatio.has_value()) {
        const double rr = *ov.reliefRatio;
        if (!std::isfinite(rr) || rr < 0.05 || rr > 5.0) {
            if (errorOut) *errorOut = QStringLiteral("ERR_INVALID_SM_RULE: local reliefRatio");
            return false;
        }
    }
    return true;
}

} // namespace

bool SheetMetalPart::applyShopRule(const ShopRuleSpec& newRule,
                                   bool keepLocalOverrides,
                                   RuleValidationResult* outValidation) {
    const RuleValidationResult val = ShopRuleCatalog::validateRule(newRule);
    if (outValidation) *outValidation = val;
    if (!val.valid) {
        return false; // Zero mutation on invalid rule
    }

    const SheetMetalPart backup = *this;
    activeRule = newRule;
    if (!keepLocalOverrides) {
        for (auto& bend : bendTree) {
            if (bend.isHem) {
                const auto savedR = bend.localOverride.insideRadiusMm;
                bend.localOverride = BendLocalOverride{};
                bend.localOverride.insideRadiusMm = savedR;
            } else {
                bend.localOverride = BendLocalOverride{};
            }
        }
    }

    QString err;
    if (!rebuild(&err)) {
        *this = backup;
        if (outValidation) {
            outValidation->valid = false;
            outValidation->errorCode = QStringLiteral("ERR_SM_REBUILD_FAILED");
            outValidation->message = err;
        }
        return false;
    }
    return true;
}

bool SheetMetalPart::setBendLocalOverride(int bendId,
                                          const BendLocalOverride& overrideSpec,
                                          QString* errorOut) {
    if (!validateLocalOverride(overrideSpec, errorOut)) {
        return false;
    }
    BendNode* node = findBendById(bendId);
    if (!node) {
        if (errorOut) *errorOut = QStringLiteral("ERR_UNKNOWN_BEND_ID");
        return false;
    }

    const SheetMetalPart backup = *this;
    node->localOverride = overrideSpec;
    if (!rebuild(errorOut)) {
        *this = backup;
        return false;
    }
    return true;
}

bool SheetMetalPart::rebuild(QString* errorOut) {
    const RuleValidationResult val = ShopRuleCatalog::validateRule(activeRule);
    if (!val.valid) {
        if (errorOut) *errorOut = val.errorCode + QStringLiteral(": ") + val.message;
        return false;
    }

    // Detect if this part has multi-op flangeTree state beyond a single pure BaseFlange
    bool hasFlangeExtras = !etchStrokes.empty() || !bendNotches.empty() ||
                           !cornerReliefs.empty() || !weldedCorners.empty();
    for (const auto& fn : flangeTree) {
        if (!fn.openings2D.empty() || !fn.tabs2D.empty() || !fn.stlProfileHeightsMm.empty()) {
            hasFlangeExtras = true;
            break;
        }
    }
    const bool isPureOpenBase =
        (!operations.empty() && operations.size() == 1U &&
         operations[0].kind == SheetOpKind::BaseFlange &&
         operations[0].baseFlange.has_value() &&
         operations[0].baseFlange->isOpenContour &&
         operations[0].baseFlange->openPolyline2D.size() >= 2U &&
         flangeTree.size() == operations[0].baseFlange->openPolyline2D.size() - 1U &&
         !hasFlangeExtras);
    const bool isPureClosedBase =
        (!operations.empty() && operations.size() == 1U &&
         operations[0].kind == SheetOpKind::BaseFlange &&
         operations[0].baseFlange.has_value() &&
         !operations[0].baseFlange->isOpenContour &&
         flangeTree.size() <= 1U &&
         !hasFlangeExtras);

    if (!flangeTree.empty() && !isPureOpenBase && !isPureClosedBase) {
        // Re-evaluate all bends, setbacks, straight legs, descendant planes & B-Rep against activeRule
        const double T = activeRule.thicknessMm;
        for (auto& b : bendTree) {
            const double oldOssb = b.computedOssbMm;
            const double effR = b.effectiveRadiusMm(activeRule);
            const double effK = b.effectiveKFactor(activeRule);
            if (b.isHem) {
                b.computedAllowanceMm = detail::kPi * (effR + effK * T) * (b.bendAngleDeg / 180.0);
                b.computedOssbMm = effR + T;
                b.computedDeductionMm = 2.0 * b.computedOssbMm - b.computedAllowanceMm;
            } else {
                const BendAllowanceValues bv = BendMath::computeWithRule(
                    activeRule, b.bendAngleDeg, b.localOverride.insideRadiusMm, b.localOverride.kFactor);
                if (!bv.valid) {
                    if (errorOut) *errorOut = bv.errorCode;
                    return false;
                }
                b.computedAllowanceMm = bv.bendAllowanceMm;
                b.computedDeductionMm = bv.bendDeductionMm;
                b.computedOssbMm = bv.outsideSetbackMm;
            }
            const double deltaOssb = b.computedOssbMm - oldOssb;
            FlangeFaceNode* child = findFlangeById(b.childFlangeId);
            FlangeFaceNode* parent = findFlangeById(b.parentFlangeId);
            if (child && parent && std::abs(deltaOssb) > 1e-6) {
                if (child->parentSetbackMm > 1e-4) {
                    detail::shiftParentEdgeForSetbackDelta(*parent, *child, child->parentSetbackMm, deltaOssb);
                    child->parentSetbackMm = std::max(0.0, child->parentSetbackMm + deltaOssb);
                }
                if (!child->isRolledArcOnly && child->ovsFlangeLengthMm > 1e-4) {
                    double oldMaxX = 0.0;
                    for (const Vec2& p : child->outerPolygon2D) oldMaxX = std::max(oldMaxX, p.x);
                    const double newStraight = std::max(0.2, child->ovsFlangeLengthMm - b.computedOssbMm);
                    if (oldMaxX > 1e-6) {
                        const double scaleX = newStraight / oldMaxX;
                        for (Vec2& p : child->outerPolygon2D) p.x *= scaleX;
                    }
                }
            }
        }
        detail::propagateChildFlangePlanesBFS(*this, flangeTree[0].id);
        const TopoDS_Shape rebuilt = detail::rebuildPartBRepFromFlanges(*this);
        if (rebuilt.IsNull() || !BRepCheck_Analyzer(rebuilt).IsValid()) {
            if (errorOut) *errorOut = QStringLiteral("ERR_SM_BREP_REBUILD");
            return false;
        }
        foldedShape = rebuilt;
        flatMetrics = detail::computeFlatMetricsQuick(*this);
        return true;
    }

    // Preserve existing local overrides and sequence orders by BendNode ID
    std::vector<BendLocalOverride> preservedOverrides;
    std::vector<int> preservedSeq;
    std::vector<BendEdgeState> preservedStates;
    for (const auto& existing : bendTree) {
        preservedOverrides.push_back(existing.localOverride);
        preservedSeq.push_back(existing.sequenceOrder);
        preservedStates.push_back(existing.edgeState);
    }

    TopoDS_Shape currentShape;
    std::vector<BendNode> newBends;
    std::vector<FlangeFaceNode> newFlanges;
    FlatBlankMetrics newMetrics;
    bool builtAny = false;

    for (const auto& op : operations) {
        if (op.suppressed) {
            continue;
        }
        if (op.kind == SheetOpKind::BaseFlange && op.baseFlange.has_value()) {
            const BaseFlangeBuildResult res = BaseFlangeBuilder::build(
                *op.baseFlange, activeRule, op.id, preservedOverrides);
            if (!res.valid) {
                if (errorOut) *errorOut = res.errorCode + QStringLiteral(": ") + res.errorMessage;
                return false;
            }
            currentShape = res.foldedShape;
            newBends = res.bendNodes;
            newFlanges = res.flangeTree;
            newMetrics = res.flatMetrics;
            builtAny = true;
        }
        if (rollbackAfterOpId > 0 && op.id == rollbackAfterOpId) {
            break;
        }
    }

    if (!builtAny) {
        foldedShape.Nullify();
        bendTree.clear();
        flangeTree.clear();
        flatMetrics = FlatBlankMetrics{};
        return true;
    }

    for (size_t i = 0; i < newBends.size(); ++i) {
        if (i < preservedOverrides.size()) {
            newBends[i].localOverride = preservedOverrides[i];
        }
        if (i < preservedSeq.size() && preservedSeq[i] > 0) {
            newBends[i].sequenceOrder = preservedSeq[i];
        }
        if (i < preservedStates.size()) {
            newBends[i].edgeState = preservedStates[i];
        }
    }

    foldedShape = std::move(currentShape);
    bendTree = std::move(newBends);
    flangeTree = std::move(newFlanges);
    flatMetrics = newMetrics;
    return true;
}

BendNode* SheetMetalPart::findBendById(int bendId) {
    for (auto& b : bendTree) {
        if (b.id == bendId) {
            return &b;
        }
    }
    return nullptr;
}

const BendNode* SheetMetalPart::findBendById(int bendId) const {
    for (const auto& b : bendTree) {
        if (b.id == bendId) {
            return &b;
        }
    }
    return nullptr;
}

FlangeFaceNode* SheetMetalPart::findFlangeById(int flangeId) {
    for (auto& f : flangeTree) {
        if (f.id == flangeId) return &f;
    }
    return nullptr;
}

const FlangeFaceNode* SheetMetalPart::findFlangeById(int flangeId) const {
    for (const auto& f : flangeTree) {
        if (f.id == flangeId) return &f;
    }
    return nullptr;
}

int SheetMetalPart::allocateFlangeId() const noexcept {
    int maxId = -1;
    for (const auto& f : flangeTree) {
        if (f.id > maxId) maxId = f.id;
    }
    return maxId + 1;
}

int SheetMetalPart::allocateBendId() const noexcept {
    int maxId = 0;
    for (const auto& b : bendTree) {
        if (b.id > maxId) maxId = b.id;
    }
    return maxId + 1;
}

SheetMetalAssembly::SheetMetalAssembly()
    : m_ruleCatalog(ShopRuleCatalog::createDefaultVnShopCatalog()) {}

void SheetMetalAssembly::clear() {
    m_parts.clear();
    m_nextPartId = 1;
    m_nextOpId = 1;
}

SheetMetalPart* SheetMetalAssembly::findPartById(int partId) {
    for (auto& p : m_parts) {
        if (p.id == partId) {
            return &p;
        }
    }
    return nullptr;
}

const SheetMetalPart* SheetMetalAssembly::findPartById(int partId) const {
    for (const auto& p : m_parts) {
        if (p.id == partId) {
            return &p;
        }
    }
    return nullptr;
}

SheetMetalPart& SheetMetalAssembly::addPart(SheetMetalPart part) {
    if (part.id <= 0) {
        part.id = allocatePartId();
    } else if (part.id >= m_nextPartId) {
        m_nextPartId = part.id + 1;
    }
    m_parts.push_back(std::move(part));
    return m_parts.back();
}

bool SheetMetalAssembly::removePartById(int partId) {
    const auto it = std::find_if(m_parts.begin(), m_parts.end(),
                                 [&](const SheetMetalPart& p) { return p.id == partId; });
    if (it == m_parts.end()) {
        return false;
    }
    m_parts.erase(it);
    return true;
}

} // namespace TubeCAD::SheetMetalCore
