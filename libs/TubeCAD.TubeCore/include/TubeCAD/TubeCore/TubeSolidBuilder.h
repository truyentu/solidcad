// libs/TubeCAD.TubeCore/include/TubeCAD/TubeCore/TubeSolidBuilder.h
#pragma once

#include <TubeCAD/TubeCore/TubeFrameModel.h>

#include <QString>
#include <TopoDS_Shape.hxx>

namespace TubeCAD::TubeCore {

class TubeSolidBuilder {
public:
    static bool buildCutWeldHollowSolid(
        const CutWeldMemberSpec& spec,
        TopoDS_Shape& outShape,
        QString& err,
        Model::FeatureShapeHistory* outHistory = nullptr);

    static bool buildBentTubeHollowSolid(
        const BentTubeSpec& spec,
        const BentTubeValidationReport& report,
        TopoDS_Shape& outShape,
        QString& err,
        Model::FeatureShapeHistory* outHistory = nullptr);

    // Builds a SOLID (non-hollow) cutter along the header centerline extended
    // tangentially at both ends by extensionMm with radius = radiusMm.
    static bool buildExtendedSolidCutter(
        const TubeFrameMember& member,
        double radiusMm,
        double extensionMm,
        TopoDS_Shape& outCutter,
        QString& err);

    static double computeSolidVolumeMm3(const TopoDS_Shape& shape);
};

} // namespace TubeCAD::TubeCore
