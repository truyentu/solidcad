// libs/TubeCAD.Model/src/Core/MassPropertiesCalculator.cpp
#include <TubeCAD/Model/Core/MassPropertiesCalculator.h>

#include <TubeCAD/Model/Documents/BodyRegistry.h>
#include <TubeCAD/Model/Documents/PartDocument.h>

#include <BRepGProp.hxx>
#include <BRep_Builder.hxx>
#include <GProp_GProps.hxx>
#include <Standard_Failure.hxx>
#include <TopAbs_ShapeEnum.hxx>
#include <TopExp_Explorer.hxx>
#include <TopoDS_Compound.hxx>
#include <gp_Mat.hxx>
#include <gp_Pnt.hxx>

#include <Eigen/Eigenvalues>

#include <algorithm>
#include <cmath>

namespace TubeCAD::Model {

QString MassPropertiesReport::formatClipboardReport(const QString& materialLabel) const
{
    if (!valid) {
        return QStringLiteral("Mass Properties: No active CAD solid or tube bodies.");
    }
    return QStringLiteral(
        "=== TubeCAD Mass Properties Report ===\n"
        "Material: %1 (Density = %2 g/cm^3)\n"
        "Evaluated Solid Bodies: %3 (STL Reference Scan Excluded)\n"
        "Mass: %4 kg (%5 g)\n"
        "Volume: %6 mm^3 (%7 cm^3)\n"
        "Surface Area: %8 mm^2\n"
        "Center of Mass (mm): X = %9, Y = %10, Z = %11\n"
        "Principal Moments of Inertia at COM (g*cm^2): Px = %12, Py = %13, Pz = %14\n"
        "Principal Moments of Inertia at COM (kg*mm^2): Px = %15, Py = %16, Pz = %17")
        .arg(materialLabel)
        .arg(densityGCm3, 0, 'f', 3)
        .arg(solidBodyCount)
        .arg(massKg, 0, 'f', 4)
        .arg(massGrams, 0, 'f', 2)
        .arg(volumeMm3, 0, 'f', 2)
        .arg(volumeCm3, 0, 'f', 3)
        .arg(surfaceAreaMm2, 0, 'f', 2)
        .arg(centerOfMassMm.x(), 0, 'f', 3)
        .arg(centerOfMassMm.y(), 0, 'f', 3)
        .arg(centerOfMassMm.z(), 0, 'f', 3)
        .arg(principalMomentsGCm2.x(), 0, 'f', 2)
        .arg(principalMomentsGCm2.y(), 0, 'f', 2)
        .arg(principalMomentsGCm2.z(), 0, 'f', 2)
        .arg(principalMomentsKgMm2.x(), 0, 'f', 3)
        .arg(principalMomentsKgMm2.y(), 0, 'f', 3)
        .arg(principalMomentsKgMm2.z(), 0, 'f', 3);
}

double MassPropertiesCalculator::presetDensityGCm3(ShopMaterialPreset preset) noexcept
{
    switch (preset) {
        case ShopMaterialPreset::Steel_1020_SS400: return 7.85;
        case ShopMaterialPreset::Chromoly_4130:    return 7.85;
        case ShopMaterialPreset::Stainless_304:    return 8.00;
        case ShopMaterialPreset::Aluminum_6061_T6: return 2.70;
        case ShopMaterialPreset::Plastic_PETG_PLA: return 1.25;
        case ShopMaterialPreset::Custom:           return 7.85;
    }
    return 7.85;
}

QString MassPropertiesCalculator::presetDisplayName(ShopMaterialPreset preset)
{
    switch (preset) {
        case ShopMaterialPreset::Steel_1020_SS400: return QStringLiteral("1020 / SS400 Mild Steel (7.85 g/cm³)");
        case ShopMaterialPreset::Chromoly_4130:    return QStringLiteral("4130 Chromoly Tube (7.85 g/cm³)");
        case ShopMaterialPreset::Stainless_304:    return QStringLiteral("304 Stainless Steel (8.00 g/cm³)");
        case ShopMaterialPreset::Aluminum_6061_T6: return QStringLiteral("6061-T6 Aluminum (2.70 g/cm³)");
        case ShopMaterialPreset::Plastic_PETG_PLA: return QStringLiteral("3D Print PETG / PLA (1.25 g/cm³)");
        case ShopMaterialPreset::Custom:           return QStringLiteral("Custom Density");
    }
    return QStringLiteral("1020 / SS400 Mild Steel (7.85 g/cm³)");
}

MassPropertiesReport MassPropertiesCalculator::computeForShapes(
    const std::vector<TopoDS_Shape>& solidShapes,
    double densityGCm3)
{
    MassPropertiesReport rep;
    if (!std::isfinite(densityGCm3) || densityGCm3 <= 0.0) return rep;
    rep.densityGCm3 = densityGCm3;

    BRep_Builder builder;
    TopoDS_Compound compound;
    builder.MakeCompound(compound);
    int addedBodies = 0;

    for (const TopoDS_Shape& s : solidShapes) {
        if (s.IsNull()) continue;
        if (!TopExp_Explorer(s, TopAbs_SOLID).More()) continue;
        builder.Add(compound, s);
        ++addedBodies;
    }
    if (addedBodies == 0) return rep;

    try {
        GProp_GProps vProps;
        BRepGProp::VolumeProperties(compound, vProps);
        const double volMm3 = std::abs(vProps.Mass());
        if (!std::isfinite(volMm3) || volMm3 <= 1e-6) return rep;

        GProp_GProps sProps;
        BRepGProp::SurfaceProperties(compound, sProps);
        const double areaMm2 = std::max(0.0, sProps.Mass());

        const gp_Pnt com = vProps.CentreOfMass();
        const gp_Mat matGeom = vProps.MatrixOfInertia();

        // OCCT geometry is in mm -> MatrixOfInertia has units mm^5.
        // 1 g/cm^3 = 1e-6 kg/mm^3 => kg*mm^2 = mm^5 * (densityGCm3 * 1e-6)
        // 1 kg*mm^2 = 10 g*cm^2   => g*cm^2  = mm^5 * (densityGCm3 * 1e-5)
        const double scaleKgMm2 = densityGCm3 * 1e-6;
        Eigen::Matrix3d I_kgMm2;
        for (int r = 1; r <= 3; ++r) {
            for (int c = 1; c <= 3; ++c) {
                I_kgMm2(r - 1, c - 1) = matGeom.Value(r, c) * scaleKgMm2;
            }
        }

        Eigen::SelfAdjointEigenSolver<Eigen::Matrix3d> eig(I_kgMm2);
        Eigen::Vector3d princKgMm2 = (eig.info() == Eigen::Success)
            ? eig.eigenvalues()
            : I_kgMm2.diagonal();
        std::sort(princKgMm2.data(), princKgMm2.data() + 3);

        rep.valid = true;
        rep.solidBodyCount = addedBodies;
        rep.volumeMm3 = volMm3;
        rep.volumeCm3 = volMm3 * 1e-3;
        rep.surfaceAreaMm2 = areaMm2;
        rep.massGrams = rep.volumeCm3 * densityGCm3;
        rep.massKg = rep.massGrams * 1e-3;
        rep.centerOfMassMm = Eigen::Vector3d(com.X(), com.Y(), com.Z());
        rep.inertiaAtComKgMm2 = I_kgMm2;
        rep.principalMomentsKgMm2 = princKgMm2;
        rep.principalMomentsGCm2 = princKgMm2 * 10.0;
    } catch (const Standard_Failure&) {
        rep.valid = false;
    }
    return rep;
}

MassPropertiesReport MassPropertiesCalculator::computeForDocument(
    const PartDocument& doc,
    double densityGCm3,
    const std::vector<TopoDS_Shape>& extraSolidShapes)
{
    std::vector<TopoDS_Shape> shapes;
    const auto active = doc.bodyRegistry().activeBodies();
    shapes.reserve(active.size() + extraSolidShapes.size());
    for (const auto& b : active) {
        if (!b.shape.IsNull()) shapes.push_back(b.shape);
    }
    for (const TopoDS_Shape& s : extraSolidShapes) {
        if (!s.IsNull()) shapes.push_back(s);
    }
    return computeForShapes(shapes, densityGCm3);
}

} // namespace TubeCAD::Model
