// libs/TubeCAD.Model/src/Persistence/ProjectSerializerV2SurfaceRecipesCodec.h
// Internal Layer 2 companion codec for SubDSurfaceFeature recipes (Roi, QuadRemesh, Symmetry, KeepOutRefs, ShrinkWrap).
#pragma once

#include <TubeCAD/SubDCore/SubDSymmetryOps.h>

#include <QJsonObject>
#include <QString>

namespace TubeCAD::Model {

class SubDSurfaceFeature;

namespace detail {

QJsonObject serializeSymmetrySpec(const SubDCore::SymmetryPlaneSpec& sp);
bool deserializeSymmetrySpec(const QJsonObject& obj, SubDCore::SymmetryPlaneSpec& out, QString* errorOut);

void serializeSurfaceRecipes(const SubDSurfaceFeature& subd, QJsonObject& obj);
bool deserializeSurfaceRecipes(const QJsonObject& fo, SubDSurfaceFeature& subd, QString* errorOut);

} // namespace detail
} // namespace TubeCAD::Model
