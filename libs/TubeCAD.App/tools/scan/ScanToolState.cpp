// libs/TubeCAD.App/tools/scan/ScanToolState.cpp
// Out-of-line helpers & inlier highlight state for ScanSessionState (ZERO VTK / ZERO QtWidgets).
#include "ScanToolState.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace TubeCAD::App {

void ScanSessionState::setInlierHighlight(std::vector<uint32_t> triangleIndices)
{
    constexpr size_t kMaxHighlightTris = 60000ULL;
    if (triangleIndices.size() > kMaxHighlightTris) {
        std::vector<uint32_t> decimated;
        decimated.reserve(kMaxHighlightTris);
        const size_t stride = std::max<size_t>(1ULL, triangleIndices.size() / kMaxHighlightTris);
        for (size_t i = 0; i < triangleIndices.size() && decimated.size() < kMaxHighlightTris; i += stride) {
            decimated.push_back(triangleIndices[i]);
        }
        inlierTriangleIndices = std::move(decimated);
    } else {
        inlierTriangleIndices = std::move(triangleIndices);
    }
    if (onInlierHighlightChanged) onInlierHighlightChanged();
}

void ScanSessionState::clearInlierHighlight()
{
    if (!inlierTriangleIndices.empty()) {
        inlierTriangleIndices.clear();
        if (onInlierHighlightChanged) onInlierHighlightChanged();
    }
}

void ScanSessionState::resetForNewMesh(std::shared_ptr<const Scan::ImmutableRawMesh> mesh)
{
    const bool wasLive = liveSection.active || liveSection.autoClip || !liveSection.polylinesWorld.empty();
    const bool hadInliers = !inlierTriangleIndices.empty();
    rawMesh = std::move(mesh);
    bvh.reset();
    adjacency.reset();
    transform.reset();
    cropActive = false;
    cropBox = rawMesh ? rawMesh->bounds() : Scan::BoundingBox3f{};
    hiddenTriangleFlags.clear();
    hiddenIslandCount = 0;
    hiddenTriangleCount = 0;
    liveSection = LiveSectionState{};
    datumDraftPreview = DatumDraftPreview{};
    inlierTriangleIndices.clear();
    lastFittedPlane.reset();
    lastCameraOriginRaw.reset();
    lastCameraDirRaw.reset();
    lastPickedTriangle.reset();
    if (wasLive && onLiveSectionChanged) onLiveSectionChanged();
    if (onDatumDraftPreviewChanged) onDatumDraftPreviewChanged();
    if (hadInliers && onInlierHighlightChanged) onInlierHighlightChanged();
}

Scan::BoundingBox3f transformWorldBoundsToRaw(
    const double minW[3], const double maxW[3], const Scan::ScanTransform& xf) noexcept
{
    Scan::BoundingBox3f out;
    for (int c = 0; c < 8; ++c) {
        const Eigen::Vector3d r = xf.worldToRaw({
            (c & 1) ? maxW[0] : minW[0],
            (c & 2) ? maxW[1] : minW[1],
            (c & 4) ? maxW[2] : minW[2]});
        if (!r.allFinite()) continue;
        const float rx = float(r.x()), ry = float(r.y()), rz = float(r.z());
        if (!out.valid) {
            out.min[0] = out.max[0] = rx;
            out.min[1] = out.max[1] = ry;
            out.min[2] = out.max[2] = rz;
            out.valid = true;
        } else {
            out.min[0] = std::min(out.min[0], rx); out.max[0] = std::max(out.max[0], rx);
            out.min[1] = std::min(out.min[1], ry); out.max[1] = std::max(out.max[1], ry);
            out.min[2] = std::min(out.min[2], rz); out.max[2] = std::max(out.max[2], rz);
        }
    }
    return out;
}

Scan::BoundingBox3f makeInsetCropBox(const Scan::BoundingBox3f& rawBounds) noexcept
{
    Scan::BoundingBox3f box = rawBounds;
    if (!box.valid) return box;
    for (int axis = 0; axis < 3; ++axis) {
        const float ext = box.max[axis] - box.min[axis];
        const float delta = (ext > 1e-4f) ? (ext * 0.15f) : -1.0f;
        box.min[axis] += delta;
        box.max[axis] -= delta;
    }
    box.valid = true;
    return box;
}

UpdateScanTransformCommand::UpdateScanTransformCommand(
    std::weak_ptr<ScanSessionState> state,
    std::weak_ptr<const Scan::ImmutableRawMesh> expectedRaw,
    const Scan::ScanTransform& oldTransform,
    const Scan::ScanTransform& newTransform,
    const QString& text)
    : QUndoCommand(text)
    , m_state(std::move(state))
    , m_expectedRaw(std::move(expectedRaw))
    , m_oldTransform(oldTransform)
    , m_newTransform(newTransform)
{}

void UpdateScanTransformCommand::redo() { apply(m_newTransform); }
void UpdateScanTransformCommand::undo() { apply(m_oldTransform); }

void UpdateScanTransformCommand::apply(const Scan::ScanTransform& xf)
{
    auto s = m_state.lock();
    auto raw = m_expectedRaw.lock();
    if (!s || !raw || s->rawMesh != raw) return;
    s->transform = xf;
    s->notifyDisplayChanged();
}

} // namespace TubeCAD::App
