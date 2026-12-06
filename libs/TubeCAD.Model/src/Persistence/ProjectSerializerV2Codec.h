// libs/TubeCAD.Model/src/Persistence/ProjectSerializerV2Codec.h
#pragma once

#include <TubeCAD/Geometry/Math/Plane.h>
#include <TubeCAD/Model/Core/TopoRef.h>
#include <TubeCAD/Model/Documents/BodyRegistry.h>
#include <TubeCAD/Model/Persistence/ProjectSerializerV2.h>

#include <TopoDS_Shape.hxx>

#include <QJsonArray>
#include <QJsonObject>
#include <QJsonValue>
#include <QString>

#include <memory>
#include <vector>

namespace TubeCAD::Model {

class CutExtrudeFeature;
class ExtrudeFeature;
class HoleWizardFeature;
class IFeature;
class PartDocument;
class RevolveFeature;
class Sketch;

namespace detail {

bool readFiniteDouble(const QJsonObject& obj, const QString& key, double& out,
                      bool required, double defaultVal, QString* errorOut);
bool readStrictInt(const QJsonObject& obj, const QString& key, int& out,
                   bool required, int defaultVal, QString* errorOut);
bool isValidPositiveId(int id);

QJsonArray vec3ToJson(double x, double y, double z);
bool jsonToVec3(const QJsonValue& val, double& x, double& y, double& z);

QJsonObject planeToJson(const Geometry::Plane& plane);
bool jsonToPlane(const QJsonObject& obj, Geometry::Plane& out);

QString topoRoleToString(TopoRole role);
bool parseTopoRole(const QString& text, TopoRole& out);
QJsonObject topoRefToJson(const TopoRef& ref);
bool jsonToTopoRef(const QJsonObject& obj, TopoRef& out, QString* errorOut);

QJsonArray intVectorToJson(const std::vector<int>& values);
bool jsonToNonNegIntVector(const QJsonValue& val, std::vector<int>& out, QString* errorOut);

bool encodeInlineBrepSolid(const TopoDS_Shape& shape, QString& outBase64);
bool decodeInlineBrepSolid(const QJsonValue& value, const QString& contextLabel,
                           TopoDS_Shape& outShape, QString* errorOut);

QJsonObject serializeScanState(const ProjectScanStateV2& state);
bool deserializeScanState(const QJsonObject& obj, ProjectScanStateV2& outState, QString* errorOut);

QString bodyStatusToString(BodyStatus status);
bool isKnownFeatureType(const QString& typeName);

QJsonObject serializeSketch(const Sketch& sketch);
bool deserializeSketch(const QJsonObject& obj, PartDocument& doc, QString* errorOut);

QJsonObject serializeFeature(const IFeature& feature, bool embedCachedBrepZ = true);
bool deserializeFeatures(const QJsonArray& featuresArray,
                         PartDocument& doc,
                         QString* errorOut,
                         std::vector<QString>* outWarnings = nullptr);

bool serializeAdvancedFeature(const IFeature& feature, QJsonObject& obj);
bool deserializeAdvancedFeature(
    const QString& ftype, int fid, const QJsonObject& fo, PartDocument& doc,
    std::unique_ptr<IFeature>& outFeat, int& outPendingTargetId, QString* errorOut);

bool serializeModifyFeature(const IFeature& feature, QJsonObject& obj);
bool deserializeModifyFeature(
    const QString& ftype, int fid, const QJsonObject& fo, PartDocument& doc,
    std::unique_ptr<IFeature>& outFeat, int& outPendingTargetId, QString* errorOut);
bool linkModifyFeatureTarget(IFeature* feat, IFeature* target);

void serializeCutExtrudeExtFields(const CutExtrudeFeature& cut, QJsonObject& obj);
bool deserializeCutExtrudeExtFields(const QJsonObject& fo, CutExtrudeFeature& cut, QString* errorOut);

void serializeExtrudeExtFields(const ExtrudeFeature& ext, QJsonObject& obj);
bool deserializeExtrudeExtFields(const QJsonObject& fo, ExtrudeFeature& ext, QString* errorOut);

void serializeRevolveExtFields(const RevolveFeature& rev, QJsonObject& obj);
bool deserializeRevolveExtFields(const QJsonObject& fo, RevolveFeature& rev, int& outMergeTargetId, QString* errorOut);

void serializeHoleWizardExtFields(const HoleWizardFeature& hole, QJsonObject& obj);
bool deserializeHoleWizardExtFields(const QJsonObject& fo, PartDocument& doc, HoleWizardFeature& hole, QString* errorOut);

bool serializeDatumFeature(const IFeature& feature, QJsonObject& obj);
bool deserializeDatumFeature(
    const QString& ftype, int fid, const QJsonObject& fo, PartDocument& doc,
    std::unique_ptr<IFeature>& outFeat, QString* errorOut);

} // namespace detail
} // namespace TubeCAD::Model
