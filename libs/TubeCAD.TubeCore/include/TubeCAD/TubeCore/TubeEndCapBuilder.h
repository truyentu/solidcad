// libs/TubeCAD.TubeCore/include/TubeCAD/TubeCore/TubeEndCapBuilder.h
// Layer 2 pure headless Weldment Tube End Cap kernel (INS-SW-07 F04 — ZERO VTK/QtWidgets/QtGui).
#pragma once

#include <TubeCAD/TubeCore/TubeFrameModel.h>

#include <Eigen/Core>
#include <QString>
#include <TopoDS_Shape.hxx>

namespace TubeCAD::TubeCore {

enum class TubeEndSelect {
    StartEnd = 0,
    FinishEnd = 1
};

enum class TubeCapDirection {
    Outward = 0,   // Extends past tube end face (adds overall length by thicknessMm)
    Inward = 1,    // Flush with tube end face, extending inward
    Internal = 2   // Recessed inside tube ID bore by insetDistanceMm
};

struct TubeEndCapRequest {
    TubeEndSelect endSelect = TubeEndSelect::StartEnd;
    TubeCapDirection direction = TubeCapDirection::Outward;
    double thicknessMm = 3.0;
    double insetDistanceMm = 3.0;
    bool useThicknessRatio = true;
    double thicknessRatio = 0.5;
    double explicitOffsetMm = 1.5;
};

struct TubeEndCapResult {
    bool success = false;
    QString errorCode;
    QString message;
    TopoDS_Shape capShape;
    Eigen::Vector3d endCenterWorld = Eigen::Vector3d::Zero();
    Eigen::Vector3d outwardAxis = Eigen::Vector3d::UnitX();
    double capDiameterMm = 0.0;
};

/**
 * @brief Builds a flat laser-cuttable Weldment End Cap plate on a BentTube or CutWeldMember.
 *
 * Compatible 1:1 with FlatPlateDxfExporter (exact parallel planar faces & perpendicular side wall).
 */
class TubeEndCapBuilder {
public:
    // Stage B-4 (B4-03): Auto-select nearest end if clicked, or open (un-notched / unjoined) end.
    static TubeEndSelect detectBestOpenEnd(
        const TubeFrameMember& tube,
        const TubeFrameAssembly& assembly,
        const Eigen::Vector3d* optClickPoint = nullptr);

    static TubeEndCapResult buildEndCap(
        const TubeFrameMember& tube,
        const TubeEndCapRequest& req = TubeEndCapRequest{});
};

} // namespace TubeCAD::TubeCore
