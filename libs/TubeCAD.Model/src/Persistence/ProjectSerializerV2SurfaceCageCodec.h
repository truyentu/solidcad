// libs/TubeCAD.Model/src/Persistence/ProjectSerializerV2SurfaceCageCodec.h
// Internal Layer 2 helper: SubDCage, FaceProvenance, ProjectionCurves & zip-bomb guarded cachedBrepZ codec.
#pragma once

#include <TubeCAD/SubDCore/SubDCage.h>
#include <TubeCAD/SurfaceBRep/ISubDToBRepBridge.h>
#include <TubeCAD/SurfaceBRep/OcctSurfaceTrimSplitOps.h>

#include <QJsonArray>
#include <QJsonObject>
#include <QString>
#include <TopoDS_Shape.hxx>

#include <vector>

namespace TubeCAD::Model::detail {

bool encodeCachedBrepZ(const TopoDS_Shape& shape, QString& outBase64);
bool decodeCachedBrepZGuarded(const QString& b64, TopoDS_Shape& outShape, QString& outReason);

QJsonObject serializeSubDCage(const SubDCore::SubDCage& cage);
bool deserializeSubDCage(const QJsonObject& obj, SubDCore::SubDCage& outCage, QString* errorOut);

QJsonObject serializeProjPlane(const SurfaceBRep::ProjectionPlaneFrame& pf);
bool deserializeProjPlane(const QJsonObject& obj, SurfaceBRep::ProjectionPlaneFrame& out);

QJsonArray serializeCurves2D(const std::vector<SurfaceBRep::SketchCurve2D>& curves);
std::vector<SurfaceBRep::SketchCurve2D> deserializeCurves2D(const QJsonArray& arr);

QJsonArray serializeProvenance(const SurfaceBRep::FaceProvenanceMap& prov);
SurfaceBRep::FaceProvenanceMap deserializeProvenance(const QJsonArray& arr);

} // namespace TubeCAD::Model::detail
