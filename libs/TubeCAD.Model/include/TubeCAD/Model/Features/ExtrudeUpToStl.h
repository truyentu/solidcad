// libs/TubeCAD.Model/include/TubeCAD/Model/Features/ExtrudeUpToStl.h
#pragma once

#include <TubeCAD/Geometry/Math/Plane.h>
#include <TubeCAD/Scan/ImmutableRawMesh.h>
#include <TubeCAD/Scan/ScanBvh.h>
#include <TubeCAD/Scan/ScanTransform.h>

#include <QString>
#include <TopoDS_Face.hxx>
#include <TopoDS_Shape.hxx>

#include <cstdint>
#include <memory>
#include <optional>
#include <vector>

namespace TubeCAD::Model {

/**
 * @brief Shared read-only snapshot of scan context for Extrude Up-to-STL and wrench clearance queries.
 */
struct StlExtrudeTarget {
    std::shared_ptr<const Scan::ImmutableRawMesh> rawMesh;
    std::shared_ptr<const Scan::ScanBvh> bvh;
    Scan::ScanTransform transform;
    std::optional<Scan::BoundingBox3f> cropBox;
    std::shared_ptr<const std::vector<uint8_t>> hiddenFlags;

    bool isValid() const noexcept
    {
        return rawMesh && !rawMesh->empty() &&
               bvh && !bvh->empty() &&
               bvh->mesh().get() == rawMesh.get() &&
               transform.isValid();
    }
};

/**
 * @brief Result of Extrude Up-to-STL Surface + Weld Offset Gap (Spec 10 §3.2).
 */
struct UpToStlResult {
    bool success = false;
    QString errorCode;
    QString warningCode;
    TopoDS_Shape solid;
    double minClearanceDepthMm = 0.0;
    double maxClearanceDepthMm = 0.0;
    double missRatio = 0.0;
};

/**
 * @brief Extrude a planar sketch face up to an STL scan surface minus a weld gap.
 *
 * Samples a parallel ray grid along the extrusion axis through ScanBvh, fills local
 * scan holes via first-order detrended IDW (p = 2), fits a smooth C2 B-Spline
 * cutter surface, and splits an oversized prism with BOPAlgo_Splitter.
 */
UpToStlResult buildExtrudeUpToStl(
    const TopoDS_Face& profileFace,
    const Geometry::Plane& sketchPlane,
    bool flipDirection,
    double weldOffsetGapMm,
    const StlExtrudeTarget& target,
    int gridResolution = 27);

} // namespace TubeCAD::Model
