// libs/TubeCAD.TubeCore/include/TubeCAD/TubeCore/TabAndSlotAutoFrame.h
// Layer-2 standalone multi-tab Tab & Slot contact frame inference & builder (Stage B-4 B4-03).
#pragma once

#include <Eigen/Core>
#include <QString>
#include <TopoDS_Shape.hxx>

namespace TubeCAD::TubeCore {

struct TabAndSlotAutoSpec {
    int tabCount = 2;             // 1..6 evenly spaced tabs
    double tabWidthMm = 18.0;
    double tabDepthMm = 3.0;
    double fitClearanceMm = 0.10; // [0.0, 0.5] mm
    double endInsetMm = 8.0;
};

struct TabAndSlotMultiResult {
    bool success = false;
    QString errorCode;
    QString message;
    TopoDS_Shape combinedTabToolShape;
    TopoDS_Shape combinedSlotToolShape;
    TopoDS_Shape previewTabbedPlate;
    TopoDS_Shape previewSlottedReceiver;
    int appliedTabCount = 0;
    double plateThicknessMm = 0.0;
    Eigen::Vector3d contactCenter = Eigen::Vector3d::Zero();
    Eigen::Vector3d protrudeDir = Eigen::Vector3d::UnitX();
    Eigen::Vector3d widthDir = Eigen::Vector3d::UnitY();
};

class TabAndSlotAutoFrame {
public:
    static TabAndSlotMultiResult buildAutoTabAndSlots(
        const TopoDS_Shape& plateShape,
        const TopoDS_Shape& receiverShape,
        const TabAndSlotAutoSpec& spec,
        const Eigen::Vector3d* optHintPoint = nullptr);
};

} // namespace TubeCAD::TubeCore
