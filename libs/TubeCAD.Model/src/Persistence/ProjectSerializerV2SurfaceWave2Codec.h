// libs/TubeCAD.Model/src/Persistence/ProjectSerializerV2SurfaceWave2Codec.h
// Internal Layer 2 .tcproj v3 Wave 2 codec: SubDWave2ExtState ("wave2Ext") & SubD3DCurveFeature.
#pragma once

#include <TubeCAD/Model/Features/SubDSurfaceFeature.h>

#include <QJsonObject>
#include <QString>

#include <memory>

namespace TubeCAD::Model {

class IFeature;
class SubD3DCurveFeature;

namespace detail {

// Writes optional "wave2Ext" object only when ext.hasAnyWave2Data() is true (100% Wave 1 compatible).
void serializeSurfaceWave2Ext(const SubDWave2ExtState& ext, QJsonObject& obj);

// Strictly parses and validates optional "wave2Ext" object; rejects corrupt types/ranges/NaN cleanly.
bool deserializeSurfaceWave2Ext(const QJsonObject& fo, SubDWave2ExtState& outExt, QString* errorOut);

void serializeSubD3DCurveFeature(const SubD3DCurveFeature& crv, QJsonObject& obj);

bool deserializeSubD3DCurveFeature(
    int fid,
    const QJsonObject& fo,
    std::unique_ptr<IFeature>& outFeat,
    int& outPendingSourceId,
    QString* errorOut);

} // namespace detail
} // namespace TubeCAD::Model
