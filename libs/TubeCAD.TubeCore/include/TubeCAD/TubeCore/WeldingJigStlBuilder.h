// libs/TubeCAD.TubeCore/include/TubeCAD/TubeCore/WeldingJigStlBuilder.h
// Layer 2 pure headless 3D-printable FDM welding alignment jig generator & atomic STL exporter (Spec 10 §4.4).
// STRICT LAYER PURITY: ZERO VTK, ZERO QtWidgets, ZERO QtGui.
#pragma once

#include <TubeCAD/TubeCore/TubeFrameModel.h>

#include <QString>
#include <Eigen/Core>
#include <TopoDS_Shape.hxx>

#include <vector>

namespace TubeCAD::TubeCore {

struct WeldingJigRequest {
    double armLengthMm = 40.0;
    double wallThicknessMm = 8.0;
    double fdmClearanceMm = 0.30;
    double openSlotAngleDeg = 110.0;
    double meshDeflectionMm = 0.05;
    // Stage B-4 (appended at end for aggregate-init compatibility F7)
    bool avoidAdjacentSolids = true;
    std::vector<TopoDS_Shape> obstacleShapes;
};

struct WeldingJigResult {
    bool success = false;
    QString errorCode;
    QString message;
    TopoDS_Shape jigShape;
    int triangleCount = 0;
    double volumeMm3 = 0.0;
    Eigen::Vector3d bboxMin = Eigen::Vector3d::Zero();
    Eigen::Vector3d bboxMax = Eigen::Vector3d::Zero();
};

/**
 * @brief Generates a 3D-printable FDM welding alignment jig wrapping a 2-tube junction
 *        with configurable arm length, wall thickness, FDM bore clearance, and top release slot.
 */
class WeldingJigStlBuilder {
public:
    static WeldingJigResult buildJunctionJig(
        const TubeFrameMember& tubeA,
        const TubeFrameMember& tubeB,
        const WeldingJigRequest& req = WeldingJigRequest{});

    /**
     * @brief Tessellates jigShape at deflectionMm and atomically writes a binary STL file.
     */
    static bool exportJigStl(
        const TopoDS_Shape& jigShape,
        const QString& stlPath,
        double deflectionMm,
        QString& err);
};

} // namespace TubeCAD::TubeCore
