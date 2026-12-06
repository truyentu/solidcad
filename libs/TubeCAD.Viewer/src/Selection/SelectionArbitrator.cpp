// libs/TubeCAD.Viewer/src/Selection/SelectionArbitrator.cpp
#include <TubeCAD/Viewer/Selection/SelectionArbitrator.h>

#include <algorithm>
#include <cmath>

namespace TubeCAD::Viewer {

namespace {

bool compareCandidates(const PickCandidate& lhs, const PickCandidate& rhs) {
    const int lhsTier = SelectionArbitrator::priorityTier(lhs.category);
    const int rhsTier = SelectionArbitrator::priorityTier(rhs.category);
    if (lhsTier != rhsTier) {
        return lhsTier < rhsTier;
    }

    if (lhs.screenDistPx != rhs.screenDistPx) {
        return lhs.screenDistPx < rhs.screenDistPx;
    }

    if (lhs.rayDepth != rhs.rayDepth) {
        return lhs.rayDepth < rhs.rayDepth;
    }

    if (lhs.entityId != rhs.entityId) {
        return lhs.entityId < rhs.entityId;
    }

    if (lhs.subEntityIndex != rhs.subEntityIndex) {
        return lhs.subEntityIndex < rhs.subEntityIndex;
    }

    const uint32_t lhsCat = static_cast<uint32_t>(lhs.category);
    const uint32_t rhsCat = static_cast<uint32_t>(rhs.category);
    if (lhsCat != rhsCat) {
        return lhsCat < rhsCat;
    }

    return lhs.label < rhs.label;
}

} // namespace

void SelectionArbitrator::setSelectionMask(uint32_t mask) {
    m_selectionMask = mask;
}

void SelectionArbitrator::setStlLocked(bool locked) {
    m_stlLocked = locked;
}

void SelectionArbitrator::setSnapRadiusPx(double px) {
    if (!std::isfinite(px)) {
        return;
    }
    m_snapRadiusPx = std::max(0.0, px);
}

uint32_t SelectionArbitrator::effectiveSelectionMask() const {
    if (!m_stlLocked) {
        return m_selectionMask;
    }
    return m_selectionMask & ~selectionMaskBit(SelectionCategory::ScanMeshTriangle);
}

bool SelectionArbitrator::isCategoryEligible(SelectionCategory cat) const {
    const int tier = priorityTier(cat);
    if (tier < 1 || tier > 5) {
        return false;
    }
    return (selectionMaskBit(cat) & effectiveSelectionMask()) != 0u;
}

int SelectionArbitrator::priorityTier(SelectionCategory cat) {
    switch (cat) {
    case SelectionCategory::GizmoHandle:
        return 1;

    case SelectionCategory::Vertex:
    case SelectionCategory::DatumPoint:
    case SelectionCategory::HoleCenter:
    case SelectionCategory::TubeEndpoint:
    case SelectionCategory::SubDVertex:
        return 2;

    case SelectionCategory::DatumAxis:
    case SelectionCategory::SketchCurve:
    case SelectionCategory::BRepEdge:
    case SelectionCategory::TubeCenterline:
    case SelectionCategory::SubDEdge:
        return 3;

    case SelectionCategory::DatumPlane:
    case SelectionCategory::SketchProfile:
    case SelectionCategory::BRepFace:
    case SelectionCategory::TubeBody:
    case SelectionCategory::SubDFace:
        return 4;

    case SelectionCategory::ScanMeshTriangle:
        return 5;
    }
    return 6;
}

bool SelectionArbitrator::isCandidateEligible(
    const PickCandidate& candidate,
    uint32_t effectiveMask) const
{
    const int tier = priorityTier(candidate.category);
    if (tier < 1 || tier > 5) {
        return false;
    }
    if ((selectionMaskBit(candidate.category) & effectiveMask) == 0u) {
        return false;
    }
    if (!std::isfinite(candidate.screenDistPx) || !std::isfinite(candidate.rayDepth)) {
        return false;
    }
    if (candidate.screenDistPx < 0.0 || candidate.screenDistPx > m_snapRadiusPx) {
        return false;
    }
    return true;
}

std::optional<PickCandidate> SelectionArbitrator::resolveBest(
    const std::vector<PickCandidate>& candidates) const
{
    const uint32_t effectiveMask = effectiveSelectionMask();
    const PickCandidate* best = nullptr;

    for (const auto& candidate : candidates) {
        if (!isCandidateEligible(candidate, effectiveMask)) {
            continue;
        }
        if (best == nullptr || compareCandidates(candidate, *best)) {
            best = &candidate;
        }
    }

    if (best == nullptr) {
        return std::nullopt;
    }
    return *best;
}

std::vector<PickCandidate> SelectionArbitrator::selectOtherCandidates(
    const std::vector<PickCandidate>& candidates) const
{
    const uint32_t effectiveMask = effectiveSelectionMask();
    std::vector<PickCandidate> filtered;
    filtered.reserve(candidates.size());

    for (const auto& candidate : candidates) {
        if (isCandidateEligible(candidate, effectiveMask)) {
            filtered.push_back(candidate);
        }
    }

    std::stable_sort(filtered.begin(), filtered.end(), compareCandidates);
    return filtered;
}

std::vector<PickCandidate> SelectionArbitrator::selectOtherByRayDepth(
    const std::vector<PickCandidate>& candidates) const
{
    auto filtered = selectOtherCandidates(candidates);
    std::stable_sort(filtered.begin(), filtered.end(), [](const PickCandidate& a, const PickCandidate& b) {
        if (std::abs(a.rayDepth - b.rayDepth) > 1e-6) {
            return a.rayDepth < b.rayDepth;
        }
        return compareCandidates(a, b);
    });
    return filtered;
}

} // namespace TubeCAD::Viewer
