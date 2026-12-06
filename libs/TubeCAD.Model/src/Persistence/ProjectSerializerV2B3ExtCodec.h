// libs/TubeCAD.Model/src/Persistence/ProjectSerializerV2B3ExtCodec.h
#pragma once

#include <QJsonObject>
#include <QString>

#include <vector>

namespace TubeCAD::Model {

class BooleanFeature;
class Pattern3DFeature;
class TransformBodyFeature;

namespace detail {

void serializeBooleanExtFields(const BooleanFeature& feat, QJsonObject& obj);
bool deserializeBooleanExtFields(const QJsonObject& fo,
                                 BooleanFeature& feat,
                                 std::vector<int>& outExtraToolIds,
                                 QString* errorOut);

void serializePattern3DExtFields(const Pattern3DFeature& feat, QJsonObject& obj);
bool deserializePattern3DExtFields(const QJsonObject& fo,
                                   Pattern3DFeature& feat,
                                   std::vector<int>& outSeedFeatureIds,
                                   QString* errorOut);

void serializeTransformBodyExtFields(const TransformBodyFeature& feat, QJsonObject& obj);
bool deserializeTransformBodyExtFields(const QJsonObject& fo,
                                       TransformBodyFeature& feat,
                                       QString* errorOut);

} // namespace detail
} // namespace TubeCAD::Model
