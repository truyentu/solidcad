// libs/TubeCAD.App/tools/scan/ScanToolState.h
// Shared non-destructive scan session state and undo helpers (ZERO VTK / ZERO QtWidgets).
#pragma once

#include <TubeCAD/App/Commands/CommandDescriptor.h>
#include <TubeCAD/App/Commands/IInteractiveTool.h>
#include <TubeCAD/App/Commands/PropertySchema.h>
#include <TubeCAD/Geometry/Math/Plane.h>
#include <TubeCAD/Model/Documents/PartDocument.h>
#include <TubeCAD/Scan/ImmutableRawMesh.h>
#include <TubeCAD/Scan/ScanBvh.h>
#include <TubeCAD/Scan/ScanRegionGrowing.h>
#include <TubeCAD/Scan/ScanTransform.h>

#include <QPointer>
#include <QString>
#include <QUndoCommand>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <utility>
#include <variant>
#include <vector>

namespace TubeCAD::App {

inline constexpr uint32_t kScanMeshSelectionMask = 1u << 13;

struct SliderRangeSync {
    QString key;
    double minVal = 0.0, maxVal = 0.0, currentVal = 0.0;
};

class IScanToolMetrics {
public:
    virtual ~IScanToolMetrics() = default;
    virtual QString liveMetricKey() const { return QStringLiteral("metric"); }
    virtual QString liveMetricText() const = 0;
    virtual DiagnosticSeverity liveMetricSeverity() const = 0;
    virtual int livePickCount() const { return -1; }
    virtual std::vector<std::pair<QString, PropertyValue>> syncedCardProperties() const { return {}; }
    virtual std::vector<SliderRangeSync> syncedSliderRanges() const { return {}; }
};

struct LiveSectionState {
    bool active = false;
    bool autoClip = false;
    Eigen::Vector3d planeOriginWorld = Eigen::Vector3d::Zero();
    Eigen::Vector3d planeNormalWorld = Eigen::Vector3d::UnitZ();
    std::vector<std::vector<Eigen::Vector3d>> polylinesWorld;
    size_t segmentCount = 0;
    double sliceTimeMs = 0.0;
};

struct DatumDraftPoint { QString label; Eigen::Vector3d position = Eigen::Vector3d::Zero(); bool isResult = false; };
struct DatumDraftSegment { Eigen::Vector3d start = Eigen::Vector3d::Zero(); Eigen::Vector3d end = Eigen::Vector3d::Zero(); QString label; bool isConstruction = false; };
struct DatumDraftPreview {
    std::vector<DatumDraftPoint> points;
    std::vector<DatumDraftSegment> segments;
    std::optional<Geometry::Plane> plane;
    QString planeLabel;
    bool empty() const noexcept { return points.empty() && segments.empty() && !plane.has_value(); }
};

struct ScanSessionState {
    std::shared_ptr<const Scan::ImmutableRawMesh> rawMesh;
    std::shared_ptr<const Scan::ScanBvh> bvh;
    std::shared_ptr<const Scan::TriangleAdjacency> adjacency;
    Scan::ScanTransform transform;
    bool cropActive = false;
    Scan::BoundingBox3f cropBox;
    std::vector<uint8_t> hiddenTriangleFlags;
    std::uint64_t hiddenIslandCount = 0;
    std::uint64_t hiddenTriangleCount = 0;
    QPointer<Model::PartDocument> partDocument;
    LiveSectionState liveSection;
    std::optional<Geometry::Plane> lastFittedPlane;
    std::optional<Eigen::Vector3d> lastCameraOriginRaw;
    std::optional<Eigen::Vector3d> lastCameraDirRaw;
    std::optional<uint32_t> lastPickedTriangle;

    // Stage B-4 (B4-04): Live cyan highlight of fitted inlier triangles on STL mesh (capped <= 60,000).
    std::vector<uint32_t> inlierTriangleIndices;

    std::function<void()> onDisplayChanged;
    std::function<void(const QString&, const Geometry::Plane&)> onReferencePlaneCreated;
    std::function<void()> onReferencePlanesChanged;
    std::function<void()> onLiveSectionChanged;
    std::function<int(const QString& name, const Eigen::Vector3d& origin,
                      const Eigen::Vector3d& dir, double radiusMm, const QString& kind)> onDatumAxisAdded;
    std::function<void(int)> onDatumAxisRemoved;
    std::function<int(const QString& name, const Eigen::Vector3d& posWorld)> onDatumPointAdded;
    std::function<void(int)> onDatumPointRemoved;
    DatumDraftPreview datumDraftPreview;
    std::function<void()> onDatumDraftPreviewChanged;
    std::function<void()> onInlierHighlightChanged;

    bool hasRawMesh() const noexcept { return rawMesh != nullptr && !rawMesh->empty(); }
    void setDatumDraftPreview(DatumDraftPreview preview)
    {
        datumDraftPreview = std::move(preview);
        if (onDatumDraftPreviewChanged) onDatumDraftPreviewChanged();
    }
    void clearDatumDraftPreview()
    {
        if (!datumDraftPreview.empty()) {
            datumDraftPreview = DatumDraftPreview{};
            if (onDatumDraftPreviewChanged) onDatumDraftPreviewChanged();
        }
    }
    void setInlierHighlight(std::vector<uint32_t> triangleIndices);
    void clearInlierHighlight();
    void resetForNewMesh(std::shared_ptr<const Scan::ImmutableRawMesh> mesh);

    void clear() { resetForNewMesh(nullptr); }
    void notifyDisplayChanged() const { if (onDisplayChanged) onDisplayChanged(); }
    void notifyLiveSectionChanged() const { if (onLiveSectionChanged) onLiveSectionChanged(); }
};

inline double parseScanNumericProperty(const PropertyValue& value, const QString& unit, bool& ok)
{
    ok = false;
    if (const auto* d = std::get_if<double>(&value)) { if (std::isfinite(*d)) { ok = true; return *d; } return 0.0; }
    if (const auto* i = std::get_if<int>(&value)) { ok = true; return static_cast<double>(*i); }
    if (const auto* s = std::get_if<QString>(&value)) {
        if (const auto parsed = NumericExprParser::evaluateInUnit(*s, unit); parsed.has_value() && std::isfinite(*parsed)) { ok = true; return *parsed; }
    }
    return 0.0;
}

inline double roundScanCoord2(double val) noexcept { return std::isfinite(val) ? (std::round(val * 100.0) / 100.0) : 0.0; }

inline Scan::BoundingBox3f transformBoundsToWorld(
    const Scan::BoundingBox3f& rawBox, const Scan::ScanTransform& xf) noexcept
{
    Scan::BoundingBox3f out;
    if (!rawBox.valid) return out;
    for (int c = 0; c < 8; ++c) {
        const Eigen::Vector3d w = xf.rawToWorld({
            (c & 1) ? double(rawBox.max[0]) : double(rawBox.min[0]),
            (c & 2) ? double(rawBox.max[1]) : double(rawBox.min[1]),
            (c & 4) ? double(rawBox.max[2]) : double(rawBox.min[2])});
        if (!w.allFinite()) continue;
        const float wx = float(w.x()), wy = float(w.y()), wz = float(w.z());
        if (!out.valid) { out.min[0] = out.max[0] = wx; out.min[1] = out.max[1] = wy; out.min[2] = out.max[2] = wz; out.valid = true; }
        else {
            out.min[0] = std::min(out.min[0], wx); out.max[0] = std::max(out.max[0], wx);
            out.min[1] = std::min(out.min[1], wy); out.max[1] = std::max(out.max[1], wy);
            out.min[2] = std::min(out.min[2], wz); out.max[2] = std::max(out.max[2], wz);
        }
    }
    return out;
}
Scan::BoundingBox3f transformWorldBoundsToRaw(const double minW[3], const double maxW[3], const Scan::ScanTransform& xf) noexcept;
Scan::BoundingBox3f makeInsetCropBox(const Scan::BoundingBox3f& rawBounds) noexcept;

class UpdateScanTransformCommand : public QUndoCommand {
public:
    UpdateScanTransformCommand(
        std::weak_ptr<ScanSessionState> state,
        std::weak_ptr<const Scan::ImmutableRawMesh> expectedRaw,
        const Scan::ScanTransform& oldTransform,
        const Scan::ScanTransform& newTransform,
        const QString& text);

    void redo() override;
    void undo() override;

private:
    void apply(const Scan::ScanTransform& xf);

    std::weak_ptr<ScanSessionState> m_state;
    std::weak_ptr<const Scan::ImmutableRawMesh> m_expectedRaw;
    Scan::ScanTransform m_oldTransform;
    Scan::ScanTransform m_newTransform;
};

} // namespace TubeCAD::App
