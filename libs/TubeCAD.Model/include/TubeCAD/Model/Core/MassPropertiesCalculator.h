// libs/TubeCAD.Model/include/TubeCAD/Model/Core/MassPropertiesCalculator.h
// Layer 2 pure OCCT BRepGProp Mass Properties & Inertia calculator (INS-SW-08 F03 — ZERO VTK/QtWidgets/QtGui).
#pragma once

#include <Eigen/Core>
#include <QString>
#include <TopoDS_Shape.hxx>

#include <vector>

namespace TubeCAD::Model {

class PartDocument;

enum class ShopMaterialPreset {
    Steel_1020_SS400 = 0,
    Chromoly_4130 = 1,
    Stainless_304 = 2,
    Aluminum_6061_T6 = 3,
    Plastic_PETG_PLA = 4,
    Custom = 5
};

struct MassPropertiesReport {
    bool valid = false;
    int solidBodyCount = 0;
    double densityGCm3 = 7.85;
    double volumeMm3 = 0.0;
    double volumeCm3 = 0.0;
    double surfaceAreaMm2 = 0.0;
    double massGrams = 0.0;
    double massKg = 0.0;
    Eigen::Vector3d centerOfMassMm = Eigen::Vector3d::Zero();
    Eigen::Vector3d principalMomentsKgMm2 = Eigen::Vector3d::Zero();
    Eigen::Vector3d principalMomentsGCm2 = Eigen::Vector3d::Zero();
    Eigen::Matrix3d inertiaAtComKgMm2 = Eigen::Matrix3d::Zero();

    QString formatClipboardReport(const QString& materialLabel) const;
};

class MassPropertiesCalculator {
public:
    static double presetDensityGCm3(ShopMaterialPreset preset) noexcept;
    static QString presetDisplayName(ShopMaterialPreset preset);

    /**
     * @brief Computes exact B-Rep mass properties across solid shapes (strictly excluding STL scan meshes).
     */
    static MassPropertiesReport computeForShapes(
        const std::vector<TopoDS_Shape>& solidShapes,
        double densityGCm3 = 7.85);

    /**
     * @brief Computes exact mass properties for all Active bodies in PartDocument plus optional
     *        extra solid shapes (e.g. TubeFrameAssembly hollow tube solids).
     */
    static MassPropertiesReport computeForDocument(
        const PartDocument& doc,
        double densityGCm3 = 7.85,
        const std::vector<TopoDS_Shape>& extraSolidShapes = {});
};

} // namespace TubeCAD::Model
