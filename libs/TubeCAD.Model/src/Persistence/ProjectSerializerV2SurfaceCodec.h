// libs/TubeCAD.Model/src/Persistence/ProjectSerializerV2SurfaceCodec.h
// Internal Layer 2 companion codec for Native Path A Surface features (.tcproj v3 + zip-bomb guarded cache).
#pragma once

#include <QJsonObject>
#include <QString>

#include <memory>
#include <vector>

namespace TubeCAD::Model {

class IFeature;
class PartDocument;

namespace detail {

bool serializeSurfaceFeature(const IFeature& feature, bool embedCachedBrepZ, QJsonObject& obj);

bool deserializeSurfaceFeature(
    const QString& ftype,
    int fid,
    const QJsonObject& fo,
    PartDocument& doc,
    std::unique_ptr<IFeature>& outFeat,
    int& outPendingTargetId,
    std::vector<QString>& outWarnings,
    QString* errorOut);

bool linkSurfaceFeatureTarget(IFeature* feat, IFeature* target,
                              bool* outHandled = nullptr, QString* errorOut = nullptr);

} // namespace detail
} // namespace TubeCAD::Model
