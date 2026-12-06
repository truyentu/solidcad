// libs/TubeCAD.Model/src/Documents/PartHistoryOps.cpp
#include <TubeCAD/Model/Documents/PartHistoryOps.h>

#include <TubeCAD/Model/Documents/PartDocument.h>
#include <TubeCAD/Model/Features/ChamferFeature.h>
#include <TubeCAD/Model/Features/FilletFeature.h>
#include <TubeCAD/Model/Features/IFeature.h>
#include <TubeCAD/Model/Features/OffsetFaceFeature.h>
#include <TubeCAD/Model/Features/ShellFeature.h>
#include <TubeCAD/Model/Features/SketchBasedFeature.h>
#include <TubeCAD/Model/Sketch/Sketch.h>

#include <algorithm>
#include <queue>
#include <unordered_set>

namespace TubeCAD::Model {

std::vector<int> PartHistoryOps::directParentsOf(const PartDocument& doc, int objectId)
{
    if (const IFeature* f = doc.feature(objectId)) {
        return f->dependencies();
    }
    if (const Sketch* s = doc.sketch(objectId)) {
        return s->dependencies();
    }
    return {};
}

std::vector<int> PartHistoryOps::allDownstreamDependentsOf(const PartDocument& doc, int objectId)
{
    std::vector<int> result;
    std::unordered_set<int> visited;
    std::queue<int> q;
    visited.insert(objectId);
    q.push(objectId);

    const auto allSketches = doc.sketches();
    const auto allFeats = doc.features();
    while (!q.empty()) {
        const int cur = q.front();
        q.pop();
        for (const Sketch* s : allSketches) {
            if (!s || visited.count(s->id())) continue;
            const auto deps = s->dependencies();
            if (std::find(deps.begin(), deps.end(), cur) != deps.end()) {
                visited.insert(s->id());
                result.push_back(s->id());
                q.push(s->id());
            }
        }
        for (const IFeature* f : allFeats) {
            if (!f || visited.count(f->id())) continue;
            const auto deps = f->dependencies();
            if (std::find(deps.begin(), deps.end(), cur) != deps.end()) {
                visited.insert(f->id());
                result.push_back(f->id());
                q.push(f->id());
            }
        }
    }
    return result;
}

bool PartHistoryOps::reattachSketchPlane(
    PartDocument& doc,
    int sketchId,
    const Geometry::Plane& newPlane,
    bool flipNormal,
    QString* outError)
{
    Sketch* sk = doc.sketch(sketchId);
    if (!sk) {
        if (outError) *outError = QStringLiteral("ERR_SKETCH_NOT_FOUND");
        return false;
    }
    if (newPlane.normal().length() <= 1e-6) {
        if (outError) *outError = QStringLiteral("ERR_DEGENERATE_PLANE");
        return false;
    }

    const Geometry::Vector3 n = flipNormal ? (newPlane.normal().normalized() * -1.0)
                                           : newPlane.normal().normalized();
    const Geometry::Vector3 x = flipNormal ? (newPlane.xAxis().normalized() * -1.0)
                                           : newPlane.xAxis().normalized();
    const Geometry::Plane finalPlane(newPlane.origin(), n, x);

    doc.clearSketchHostSupport(sketchId);
    sk->setPlane(finalPlane);
    sk->setDirty(true);
    doc.markDirty(sketchId);
    for (int childId : allDownstreamDependentsOf(doc, sketchId)) {
        if (IFeature* cf = doc.feature(childId)) cf->setDirty(true);
        if (Sketch* cs = doc.sketch(childId)) cs->setDirty(true);
        doc.markDirty(childId);
    }
    doc.recompute();
    doc.setModified(true);
    return true;
}

bool PartHistoryOps::reattachSketchToReferencePlane(
    PartDocument& doc,
    int sketchId,
    int referencePlaneId,
    bool flipNormal,
    QString* outError)
{
    Sketch* sk = doc.sketch(sketchId);
    if (!sk) {
        if (outError) *outError = QStringLiteral("ERR_SKETCH_NOT_FOUND");
        return false;
    }
    if (!doc.attachSketchToReferencePlane(sketchId, referencePlaneId, flipNormal)) {
        if (outError) *outError = QStringLiteral("ERR_REFERENCE_PLANE_NOT_FOUND");
        return false;
    }
    sk->setDirty(true);
    doc.markDirty(sketchId);
    for (int childId : allDownstreamDependentsOf(doc, sketchId)) {
        if (IFeature* cf = doc.feature(childId)) cf->setDirty(true);
        if (Sketch* cs = doc.sketch(childId)) cs->setDirty(true);
        doc.markDirty(childId);
    }
    doc.recompute();
    doc.setModified(true);
    return true;
}

bool PartHistoryOps::reattachSketchToSolidFace(
    PartDocument& doc,
    int sketchId,
    int hostFeatureId,
    const TopoRef& faceRef,
    bool flipNormal,
    QString* outError)
{
    Sketch* sk = doc.sketch(sketchId);
    if (!sk) {
        if (outError) *outError = QStringLiteral("ERR_SKETCH_NOT_FOUND");
        return false;
    }
    if (!doc.attachSketchToSolidFace(sketchId, hostFeatureId, faceRef, flipNormal)) {
        if (outError) *outError = QStringLiteral("ERR_INVALID_OR_CYCLIC_HOST_FACE");
        return false;
    }
    sk->setDirty(true);
    doc.markDirty(sketchId);
    for (int childId : allDownstreamDependentsOf(doc, sketchId)) {
        if (IFeature* cf = doc.feature(childId)) cf->setDirty(true);
        if (Sketch* cs = doc.sketch(childId)) cs->setDirty(true);
        doc.markDirty(childId);
    }
    doc.recompute();
    doc.setModified(true);
    return true;
}

std::vector<FeatureRebuildDiagnostic> PartHistoryOps::collectWhatIsWrongDiagnostics(
    const PartDocument& doc)
{
    std::vector<FeatureRebuildDiagnostic> out;
    for (const Sketch* sk : doc.sketches()) {
        if (!sk) continue;
        if (!sk->conflictingConstraintIds().empty()) {
            FeatureRebuildDiagnostic d;
            d.featureId = sk->id();
            d.featureName = sk->name();
            d.featureType = QStringLiteral("Sketch");
            d.severity = HistoryDiagSeverity::Error;
            d.code = QStringLiteral("ERR_SKETCH_CONFLICT");
            d.message = sk->errorMessage().isEmpty()
                ? QStringLiteral("Sketch contains conflicting constraints.")
                : sk->errorMessage();
            d.conflictingConstraintIds = sk->conflictingConstraintIds();
            out.push_back(std::move(d));
        } else if (sk->hostSupportState() != TopoRefState::Valid) {
            FeatureRebuildDiagnostic d;
            d.featureId = sk->id();
            d.featureName = sk->name();
            d.featureType = QStringLiteral("Sketch");
            d.severity = HistoryDiagSeverity::Error;
            d.code = (sk->hostSupportState() == TopoRefState::Ambiguous)
                ? QStringLiteral("WARN_AMBIGUOUS_TOPOREF")
                : QStringLiteral("WARN_MISSING_TOPOREF");
            d.message = sk->errorMessage();
            d.missingTopoRefCount = 1;
            out.push_back(std::move(d));
        }
    }

    const auto feats = doc.features();
    const int rbLimit = doc.rollbackIndex();

    for (size_t idx = 0; idx < feats.size(); ++idx) {
        if (rbLimit >= 0 && static_cast<int>(idx) >= rbLimit) break;
        const IFeature* f = feats[idx];
        if (!f || f->isSuppressed()) continue;

        if (!f->isValid()) {
            const QString errMsg = f->errorMessage().isEmpty()
                ? QStringLiteral("Feature failed to rebuild.")
                : f->errorMessage();
            const QString code = errMsg.contains(QLatin1String("WARN_AMBIGUOUS_TOPOREF"))
                ? QStringLiteral("WARN_AMBIGUOUS_TOPOREF")
                : (errMsg.contains(QLatin1String("WARN_MISSING_TOPOREF"))
                       ? QStringLiteral("WARN_MISSING_TOPOREF")
                       : QStringLiteral("ERR_REBUILD_FAILED"));
            int missingCnt = 0;
            if (const auto* fil = dynamic_cast<const FilletFeature*>(f)) missingCnt = fil->unresolvedEdgeRefCount();
            else if (const auto* ch = dynamic_cast<const ChamferFeature*>(f)) missingCnt = ch->unresolvedEdgeRefCount();
            else if (const auto* off = dynamic_cast<const OffsetFaceFeature*>(f)) missingCnt = off->unresolvedFaceRefCount();
            else if (const auto* sh = dynamic_cast<const ShellFeature*>(f)) missingCnt = sh->unresolvedFaceRefCount();
            out.push_back({
                f->id(),
                f->name(),
                f->typeName(),
                HistoryDiagSeverity::Error,
                code,
                errMsg,
                missingCnt
            });
            continue;
        }

        if (const auto* fil = dynamic_cast<const FilletFeature*>(f)) {
            if (fil->unresolvedEdgeRefCount() > 0) {
                out.push_back({
                    f->id(),
                    f->name(),
                    f->typeName(),
                    HistoryDiagSeverity::Warning,
                    QStringLiteral("WARN_MISSING_TOPOREF"),
                    QStringLiteral("%1 referenced edge(s) missing after upstream edit.")
                        .arg(fil->unresolvedEdgeRefCount()),
                    fil->unresolvedEdgeRefCount()
                });
            }
        } else if (const auto* ch = dynamic_cast<const ChamferFeature*>(f)) {
            if (ch->unresolvedEdgeRefCount() > 0) {
                out.push_back({
                    f->id(),
                    f->name(),
                    f->typeName(),
                    HistoryDiagSeverity::Warning,
                    QStringLiteral("WARN_MISSING_TOPOREF"),
                    QStringLiteral("%1 referenced edge(s) missing after upstream edit.")
                        .arg(ch->unresolvedEdgeRefCount()),
                    ch->unresolvedEdgeRefCount()
                });
            }
        }
    }
    return out;
}

} // namespace TubeCAD::Model
