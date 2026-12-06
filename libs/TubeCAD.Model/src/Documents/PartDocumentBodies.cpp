// libs/TubeCAD.Model/src/Documents/PartDocumentBodies.cpp
#include <TubeCAD/Model/Documents/PartDocument.h>
#include "PartDocumentSurfaceOps.h"
#include <TubeCAD/Model/Features/BooleanFeature.h>
#include <TubeCAD/Model/Features/ChamferFeature.h>
#include <TubeCAD/Model/Features/CutExtrudeFeature.h>
#include <TubeCAD/Model/Features/CutRevolveFeature.h>
#include <TubeCAD/Model/Features/ExtrudeFeature.h>
#include <TubeCAD/Model/Features/FilletFeature.h>
#include <TubeCAD/Model/Features/HoleWizardFeature.h>
#include <TubeCAD/Model/Features/IFeature.h>
#include <TubeCAD/Model/Features/ImportedBodyFeature.h>
#include <TubeCAD/Model/Features/LoftFeature.h>
#include <TubeCAD/Model/Features/OffsetFaceFeature.h>
#include <TubeCAD/Model/Features/Pattern3DFeature.h>
#include <TubeCAD/Model/Features/RibFeature.h>
#include <TubeCAD/Model/Features/ShellFeature.h>
#include <TubeCAD/Model/Features/SketchBasedFeature.h>
#include <TubeCAD/Model/Features/SplitBodyFeature.h>
#include <TubeCAD/Model/Features/SweepFeature.h>
#include <TubeCAD/Model/Features/TransformBodyFeature.h>
#include <TubeCAD/Model/Sketch/Sketch.h>

#include <QDebug>
#include <QLoggingCategory>

#include <algorithm>
#include <unordered_set>
#include <vector>

Q_LOGGING_CATEGORY(lcPartDoc, "tubecad.model.partdoc", QtWarningMsg)

namespace TubeCAD::Model {

namespace {

void detachRemovedFeatureReferences(const std::vector<std::unique_ptr<IFeature>>& features,
                                    IFeature* removedPtr,
                                    Parametric::DependencyGraph* graph,
                                    std::vector<std::pair<int, int>>* outDetachedSlots = nullptr)
{
    auto rec = [&](int fid, int slot) {
        if (outDetachedSlots) outDetachedSlots->emplace_back(fid, slot);
    };
    for (const auto& other : features) {
        if (!other || other.get() == removedPtr) continue;
        bool detached = false;
        const int oid = other->id();
        if (auto* cut = dynamic_cast<CutExtrudeFeature*>(other.get())) {
            if (cut->targetBody() == removedPtr) { cut->setTargetBody(nullptr); rec(oid, 1); detached = true; }
        } else if (auto* cutRev = dynamic_cast<CutRevolveFeature*>(other.get())) {
            if (cutRev->targetBody() == removedPtr) { cutRev->setTargetBody(nullptr); rec(oid, 2); detached = true; }
        } else if (auto* fillet = dynamic_cast<FilletFeature*>(other.get())) {
            if (fillet->baseFeature() == removedPtr) { fillet->setBaseFeature(nullptr); rec(oid, 3); detached = true; }
        } else if (auto* chamfer = dynamic_cast<ChamferFeature*>(other.get())) {
            if (chamfer->baseFeature() == removedPtr) { chamfer->setBaseFeature(nullptr); rec(oid, 4); detached = true; }
        } else if (auto* boolean = dynamic_cast<BooleanFeature*>(other.get())) {
            if (boolean->firstShape() == removedPtr) { boolean->setFirstShape(nullptr); rec(oid, 5); detached = true; }
            if (boolean->secondShape() == removedPtr) { boolean->setSecondShape(nullptr); rec(oid, 6); detached = true; }
            if (boolean->removeExtraToolShape(removedPtr)) { rec(oid, 15); detached = true; }
        } else if (auto* hole = dynamic_cast<HoleWizardFeature*>(other.get())) {
            if (hole->targetBody() == removedPtr) { hole->setTargetBody(nullptr); rec(oid, 7); detached = true; }
        } else if (auto* offset = dynamic_cast<OffsetFaceFeature*>(other.get())) {
            if (offset->targetBody() == removedPtr) { offset->setTargetBody(nullptr); rec(oid, 8); detached = true; }
        } else if (auto* shell = dynamic_cast<ShellFeature*>(other.get())) {
            if (shell->targetBody() == removedPtr) { shell->setTargetBody(nullptr); rec(oid, 9); detached = true; }
        } else if (auto* split = dynamic_cast<SplitBodyFeature*>(other.get())) {
            if (split->targetBody() == removedPtr) { split->setTargetBody(nullptr); rec(oid, 10); detached = true; }
        } else if (auto* pat = dynamic_cast<Pattern3DFeature*>(other.get())) {
            if (pat->targetBody() == removedPtr) { pat->setTargetBody(nullptr); rec(oid, 11); detached = true; }
            if (pat->removeSeedFeature(removedPtr)) { rec(oid, 16); detached = true; }
        } else if (auto* xform = dynamic_cast<TransformBodyFeature*>(other.get())) {
            if (xform->targetBody() == removedPtr) { xform->setTargetBody(nullptr); rec(oid, 12); detached = true; }
        } else if (auto* rib = dynamic_cast<RibFeature*>(other.get())) {
            if (rib->targetBody() == removedPtr) { rib->setTargetBody(nullptr); rec(oid, 13); detached = true; }
        } else if (auto* ext = dynamic_cast<ExtrudeFeature*>(other.get())) {
            if (ext->mergeTargetFeature() == removedPtr) { ext->setMergeTargetFeature(nullptr); rec(oid, 14); detached = true; }
        } else if (PartDocumentSurfaceOps::detachRemovedSurfaceFeatureRef(other.get(), removedPtr, outDetachedSlots)) {
            detached = true;
        }
        if (detached && graph) {
            graph->markDirty(oid);
            graph->updateDependencies(oid);
        }
    }
}

void reattachRestoredFeatureReferences(const std::vector<std::unique_ptr<IFeature>>& features,
                                       IFeature* restoredPtr,
                                       const std::vector<std::pair<int, int>>& slotsToRestore,
                                       Parametric::DependencyGraph* graph)
{
    for (const auto& [oid, slot] : slotsToRestore) {
        IFeature* other = nullptr;
        for (const auto& f : features) if (f && f->id() == oid) { other = f.get(); break; }
        if (!other) continue;
        switch (slot) {
        case 1: if (auto* c = dynamic_cast<CutExtrudeFeature*>(other)) c->setTargetBody(restoredPtr); break;
        case 2: if (auto* c = dynamic_cast<CutRevolveFeature*>(other)) c->setTargetBody(restoredPtr); break;
        case 3: if (auto* c = dynamic_cast<FilletFeature*>(other)) c->setBaseFeature(restoredPtr); break;
        case 4: if (auto* c = dynamic_cast<ChamferFeature*>(other)) c->setBaseFeature(restoredPtr); break;
        case 5: if (auto* c = dynamic_cast<BooleanFeature*>(other)) c->setFirstShape(restoredPtr); break;
        case 6: if (auto* c = dynamic_cast<BooleanFeature*>(other)) c->setSecondShape(restoredPtr); break;
        case 7: if (auto* c = dynamic_cast<HoleWizardFeature*>(other)) c->setTargetBody(restoredPtr); break;
        case 8: if (auto* c = dynamic_cast<OffsetFaceFeature*>(other)) c->setTargetBody(restoredPtr); break;
        case 9: if (auto* c = dynamic_cast<ShellFeature*>(other)) c->setTargetBody(restoredPtr); break;
        case 10: if (auto* c = dynamic_cast<SplitBodyFeature*>(other)) c->setTargetBody(restoredPtr); break;
        case 11: if (auto* c = dynamic_cast<Pattern3DFeature*>(other)) c->setTargetBody(restoredPtr); break;
        case 12: if (auto* c = dynamic_cast<TransformBodyFeature*>(other)) c->setTargetBody(restoredPtr); break;
        case 13: if (auto* c = dynamic_cast<RibFeature*>(other)) c->setTargetBody(restoredPtr); break;
        case 14: if (auto* c = dynamic_cast<ExtrudeFeature*>(other)) c->setMergeTargetFeature(restoredPtr); break;
        case 15: if (auto* c = dynamic_cast<BooleanFeature*>(other)) c->addExtraToolShape(restoredPtr); break;
        case 16: if (auto* c = dynamic_cast<Pattern3DFeature*>(other)) c->addSeedFeature(restoredPtr); break;
        default: PartDocumentSurfaceOps::reattachRestoredSurfaceFeatureRef(other, restoredPtr, slot); break;
        }
        if (graph) {
            graph->updateDependencies(oid);
            graph->markDirty(oid);
        }
    }
}

bool hasInactiveRequiredParentFeature(const IFeature* f,
                                      const std::unordered_set<int>& inactiveFeatureIds)
{
    if (!f || inactiveFeatureIds.empty()) return false;
    auto isInactive = [&](const IFeature* p) {
        return p && inactiveFeatureIds.find(p->id()) != inactiveFeatureIds.end();
    };
    auto isSketchHostInactive = [&](const Sketch* sk) {
        return sk && sk->hostSupport().kind == SketchHostKind::SolidFace &&
               inactiveFeatureIds.find(sk->hostSupport().hostFeatureId) != inactiveFeatureIds.end();
    };
    if (const auto* sbf = dynamic_cast<const SketchBasedFeature*>(f)) {
        if (isSketchHostInactive(sbf->sketch())) return true;
    } else if (const auto* sw = dynamic_cast<const SweepFeature*>(f)) {
        if (isSketchHostInactive(sw->profileSketch()) || isSketchHostInactive(sw->pathSketch())) return true;
    } else if (const auto* lf = dynamic_cast<const LoftFeature*>(f)) {
        for (const Sketch* sk : lf->sectionSketches()) {
            if (isSketchHostInactive(sk)) return true;
        }
    }
    if (const auto* cut = dynamic_cast<const CutExtrudeFeature*>(f)) return isInactive(cut->targetBody());
    if (const auto* crev = dynamic_cast<const CutRevolveFeature*>(f)) return isInactive(crev->targetBody());
    if (const auto* fil = dynamic_cast<const FilletFeature*>(f)) return isInactive(fil->baseFeature());
    if (const auto* ch = dynamic_cast<const ChamferFeature*>(f)) return isInactive(ch->baseFeature());
    if (const auto* b = dynamic_cast<const BooleanFeature*>(f)) {
        if (isInactive(b->firstShape()) || isInactive(b->secondShape())) return true;
        for (const IFeature* extra : b->extraToolShapes()) {
            if (isInactive(extra)) return true;
        }
        return false;
    }
    if (const auto* hw = dynamic_cast<const HoleWizardFeature*>(f)) return isInactive(hw->targetBody());
    if (const auto* off = dynamic_cast<const OffsetFaceFeature*>(f)) return isInactive(off->targetBody());
    if (const auto* sh = dynamic_cast<const ShellFeature*>(f)) return isInactive(sh->targetBody());
    if (const auto* sp = dynamic_cast<const SplitBodyFeature*>(f)) return isInactive(sp->targetBody());
    if (const auto* pat = dynamic_cast<const Pattern3DFeature*>(f)) {
        if (isInactive(pat->targetBody())) return true;
        for (const IFeature* s : pat->seedFeatures()) if (isInactive(s)) return true;
        return false;
    }
    if (const auto* xf = dynamic_cast<const TransformBodyFeature*>(f)) return isInactive(xf->targetBody());
    if (const auto* rib = dynamic_cast<const RibFeature*>(f)) return isInactive(rib->targetBody());
    return PartDocumentSurfaceOps::hasInactiveSurfaceParent(f, inactiveFeatureIds);
}

} // namespace

DetachedFeatureRecord PartDocument::detachFeatureForUndo(int featureId)
{
    DetachedFeatureRecord rec;
    for (size_t i = 0; i < m_features.size(); ++i) {
        if (m_features[i] && m_features[i]->id() == featureId) {
            rec.originalIndex = static_cast<int>(i);
            rec.wasRolledBack = (m_rollbackIndex >= 0 && rec.originalIndex >= m_rollbackIndex);
            m_dependencyGraph->markDirty(featureId);
            detachRemovedFeatureReferences(m_features, m_features[i].get(), m_dependencyGraph.get(), &rec.detachedChildSlots);
            m_dependencyGraph->removeObject(featureId);
            rec.feature = std::move(m_features[i]);
            m_features.erase(m_features.begin() + static_cast<std::ptrdiff_t>(i));
            if (m_rollbackIndex > rec.originalIndex) --m_rollbackIndex;
            if (m_rollbackIndex >= static_cast<int>(m_features.size())) m_rollbackIndex = -1;
            syncDependencyOrderRanks();
            recompute();
            setModified(true);
            emit featureRemoved(featureId);
            break;
        }
    }
    return rec;
}

bool PartDocument::restoreDetachedFeature(DetachedFeatureRecord record)
{
    if (!record.feature) return false;
    IFeature* raw = record.feature.get();
    const int id = raw->id();
    if (id >= m_nextObjectId && id < INT_MAX) m_nextObjectId = id + 1;
    m_dependencyGraph->addObject(raw);
    const int idx = std::clamp(record.originalIndex, 0, static_cast<int>(m_features.size()));
    m_features.insert(m_features.begin() + idx, std::move(record.feature));
    if (m_rollbackIndex >= 0) {
        if (idx < m_rollbackIndex || (idx == m_rollbackIndex && !record.wasRolledBack)) {
            ++m_rollbackIndex;
        }
        if (m_rollbackIndex >= static_cast<int>(m_features.size())) {
            m_rollbackIndex = -1;
        }
    } else if (record.wasRolledBack && idx < static_cast<int>(m_features.size())) {
        m_rollbackIndex = idx;
    }
    syncDependencyOrderRanks();
    reattachRestoredFeatureReferences(m_features, raw, record.detachedChildSlots, m_dependencyGraph.get());
    for (const auto& s : m_sketches) {
        if (s && s->hostSupport().kind == SketchHostKind::SolidFace &&
            s->hostSupport().hostFeatureId == id) {
            m_dependencyGraph->updateDependencies(s->id());
            s->setDirty(true);
            m_dependencyGraph->markDirty(s->id());
        }
    }
    m_dependencyGraph->updateDependencies(id);
    raw->setDirty(true);
    m_dependencyGraph->markDirty(id);
    setModified(true);
    emit featureAdded(id);
    recompute();
    return true;
}

bool PartDocument::removeFeature(int featureId)
{
    return detachFeatureForUndo(featureId).feature != nullptr;
}

bool PartDocument::removeSketch(Sketch* sketch)
{
    if (!sketch || isSketchUsedByFeature(sketch)) return false;

    auto it = std::find_if(m_sketches.begin(), m_sketches.end(),
        [sketch](const std::unique_ptr<Sketch>& s) { return s.get() == sketch; });
    if (it == m_sketches.end()) return false;

    for (const auto& feature : m_features) {
        if (auto* sbf = dynamic_cast<SketchBasedFeature*>(feature.get())) {
            if (sbf->sketch() == sketch) sbf->setSketch(nullptr);
        } else if (auto* sw = dynamic_cast<SweepFeature*>(feature.get())) {
            if (sw->profileSketch() == sketch) sw->setProfileSketch(nullptr);
            if (sw->pathSketch() == sketch) sw->setPathSketch(nullptr);
        } else if (auto* loft = dynamic_cast<LoftFeature*>(feature.get())) {
            auto secs = loft->sectionSketches();
            secs.erase(std::remove(secs.begin(), secs.end(), sketch), secs.end());
            if (secs.size() != loft->sectionSketches().size()) loft->setSectionSketches(secs);
        } else {
            PartDocumentSurfaceOps::detachSketchFromSurfaceFeature(feature.get(), sketch);
        }
    }
    m_dependencyGraph->removeObject(sketch->id());
    emit sketchRemoved(sketch);
    m_sketches.erase(it);
    setModified(true);
    return true;
}

std::unique_ptr<Sketch> PartDocument::detachSketchForUndo(int sketchId)
{
    for (auto it = m_sketches.begin(); it != m_sketches.end(); ++it) {
        if (*it && (*it)->id() == sketchId) {
            Sketch* raw = it->get();
            if (m_dependencyGraph) m_dependencyGraph->removeObject(sketchId);
            emit sketchRemoved(raw);
            std::unique_ptr<Sketch> out = std::move(*it);
            m_sketches.erase(it);
            syncDependencyOrderRanks();
            recompute();
            setModified(true);
            return out;
        }
    }
    return nullptr;
}

bool PartDocument::restoreDetachedSketch(std::unique_ptr<Sketch> sketch)
{
    if (!sketch) return false;
    Sketch* raw = sketch.get();
    const int id = raw->id();
    if (id >= m_nextObjectId && id < INT_MAX) m_nextObjectId = id + 1;
    raw->setHostDocument(this);
    if (m_dependencyGraph) m_dependencyGraph->addObject(raw);
    m_sketches.push_back(std::move(sketch));
    if (m_dependencyGraph) m_dependencyGraph->updateDependencies(id);
    syncDependencyOrderRanks();
    raw->setDirty(true);
    if (m_dependencyGraph) m_dependencyGraph->markDirty(id);
    setModified(true);
    recompute();
    return true;
}

bool PartDocument::isSketchUsedByFeature(Sketch* sketch) const
{
    for (const auto& feature : m_features) {
        if (!feature || feature->isSuppressed()) continue;
        if (auto* sbf = dynamic_cast<SketchBasedFeature*>(feature.get())) {
            if (sbf->sketch() == sketch) return true;
        } else if (auto* sw = dynamic_cast<SweepFeature*>(feature.get())) {
            if (sw->profileSketch() == sketch || sw->pathSketch() == sketch) return true;
        } else if (auto* loft = dynamic_cast<LoftFeature*>(feature.get())) {
            const auto& secs = loft->sectionSketches();
            if (std::find(secs.begin(), secs.end(), sketch) != secs.end()) return true;
        } else if (PartDocumentSurfaceOps::isSketchUsedBySurfaceFeature(feature.get(), sketch)) {
            return true;
        }
    }
    return false;
}

void PartDocument::recompute()
{
    qCDebug(lcPartDoc) << "[PartDocument::recompute] Starting, features count:" << m_features.size();
    emit recomputeStarted();
    syncDependencyOrderRanks();

    const auto order = m_dependencyGraph->recomputeOrder();
    std::unordered_set<int> inactiveFeatureIds;
    for (int id : order) {
        auto* obj = m_dependencyGraph->object(id);
        if (auto* f = dynamic_cast<IFeature*>(obj)) {
            if (f->isSuppressed() || isFeatureRolledBack(f->id()) ||
                hasInactiveRequiredParentFeature(f, inactiveFeatureIds)) {
                inactiveFeatureIds.insert(f->id());
                f->setDirty(true);
                for (int depId : m_dependencyGraph->dependents(id)) {
                    if (auto* depObj = m_dependencyGraph->object(depId)) depObj->setDirty(true);
                }
                continue;
            }
        }
        if (obj && obj->isDirty()) {
            const bool result = obj->recompute();
            for (int depId : m_dependencyGraph->dependents(id)) {
                if (auto* depObj = m_dependencyGraph->object(depId)) depObj->setDirty(true);
            }
            qCDebug(lcPartDoc) << "[PartDocument::recompute] id:" << id << "recompute result:" << result;
            emit featureModified(id);
        }
    }

    for (const auto& f : m_features) {
        if (!f) continue;
        if (f->isSuppressed() || isFeatureRolledBack(f->id()) ||
            hasInactiveRequiredParentFeature(f.get(), inactiveFeatureIds)) {
            inactiveFeatureIds.insert(f->id());
            f->setDirty(true);
            continue;
        }
        if (f->isDirty()) {
            f->recompute();
            emit featureModified(f->id());
        }
    }

    updateCombinedShape();
    qCDebug(lcPartDoc) << "[PartDocument::recompute] Done, combined shape IsNull:" << m_combinedShape.IsNull();
    emit recomputeFinished();
}

void PartDocument::rebuild()
{
    for (const auto& s : m_sketches) {
        if (s) s->setDirty(true);
    }
    for (const auto& f : m_features) {
        if (f) f->setDirty(true);
    }
    recompute();
}

void PartDocument::markDirty(int objectId)
{
    m_dependencyGraph->markDirty(objectId);
}

int PartDocument::rebindUpToStlTargets(const StlExtrudeTarget& target)
{
    int rebound = 0;
    bool anyActiveRebound = false;
    for (const auto& f : m_features) {
        if (auto* ext = dynamic_cast<ExtrudeFeature*>(f.get());
            ext && ext->directionMode() == ExtrudeDirection::UpToStl) {
            ext->setStlTarget(target);
            m_dependencyGraph->markDirty(ext->id());
            ++rebound;
            if (!ext->isSuppressed() && !isFeatureRolledBack(ext->id())) {
                anyActiveRebound = true;
            }
        }
    }
    if (anyActiveRebound) recompute();
    return rebound;
}

void PartDocument::updateCombinedShape()
{
    m_bodyRegistry.clear();
    std::vector<IFeature*> ordered;
    ordered.reserve(m_features.size());
    std::unordered_set<int> seen;
    for (int id : m_dependencyGraph->recomputeOrder()) {
        if (auto* f = dynamic_cast<IFeature*>(m_dependencyGraph->object(id))) {
            ordered.push_back(f);
            seen.insert(f->id());
        }
    }
    for (const auto& f : m_features) {
        if (f && seen.insert(f->id()).second) ordered.push_back(f.get());
    }

    std::unordered_set<int> inactiveFeatureIds;
    for (IFeature* f : ordered) {
        if (!f) continue;
        if (f->isSuppressed() || isFeatureRolledBack(f->id()) ||
            hasInactiveRequiredParentFeature(f, inactiveFeatureIds)) {
            inactiveFeatureIds.insert(f->id());
            continue;
        }
        if (f->isDatumFeature()) continue;
        if (!f->hasShape()) continue;
        if (PartDocumentSurfaceOps::registerSurfaceFeatureBodies(f, m_bodyRegistry)) continue;

        if (auto* ext = dynamic_cast<ExtrudeFeature*>(f)) {
            if (ext->mergeResult() && ext->mergeTargetFeature() &&
                inactiveFeatureIds.find(ext->mergeTargetFeature()->id()) == inactiveFeatureIds.end()) {
                m_bodyRegistry.consumeBodyByFeature(ext->mergeTargetFeature()->id(), ext->id());
            }
        }

        if (auto* split = dynamic_cast<SplitBodyFeature*>(f)) {
            if (split->targetBody()) {
                m_bodyRegistry.consumeBodyByFeature(split->targetBody()->id(), split->id());
            }
            const auto& halves = split->resultBodies();
            if (!halves.empty()) {
                for (size_t i = 0; i < halves.size(); ++i) {
                    const QString partName = QStringLiteral("%1 (Part %2)")
                        .arg(split->name()).arg(static_cast<int>(i + 1));
                    m_bodyRegistry.registerBody(partName, halves[i], split->id());
                }
            } else {
                m_bodyRegistry.registerBody(split->name(), split->shape(), split->id());
            }
            continue;
        }

        if (auto* pat = dynamic_cast<Pattern3DFeature*>(f)) {
            if (pat->scope() == PatternScope::Features || pat->fuseWithParent()) {
                if (pat->targetBody()) {
                    m_bodyRegistry.consumeBodyByFeature(pat->targetBody()->id(), pat->id());
                }
                m_bodyRegistry.registerBody(pat->name(), pat->shape(), pat->id());
            } else {
                const auto& copies = pat->resultBodies();
                for (size_t i = 0; i < copies.size(); ++i) {
                    const QString copyName = QStringLiteral("%1 (Copy %2)")
                        .arg(pat->name()).arg(static_cast<int>(i + 1));
                    m_bodyRegistry.registerBody(copyName, copies[i], pat->id());
                }
            }
            continue;
        }

        if (auto* cut = dynamic_cast<CutExtrudeFeature*>(f)) {
            if (cut->targetBody()) m_bodyRegistry.consumeBodyByFeature(cut->targetBody()->id(), cut->id());
        } else if (auto* cutRev = dynamic_cast<CutRevolveFeature*>(f)) {
            if (cutRev->targetBody()) m_bodyRegistry.consumeBodyByFeature(cutRev->targetBody()->id(), cutRev->id());
        } else if (auto* fillet = dynamic_cast<FilletFeature*>(f)) {
            if (fillet->baseFeature()) m_bodyRegistry.consumeBodyByFeature(fillet->baseFeature()->id(), fillet->id());
        } else if (auto* chamfer = dynamic_cast<ChamferFeature*>(f)) {
            if (chamfer->baseFeature()) m_bodyRegistry.consumeBodyByFeature(chamfer->baseFeature()->id(), chamfer->id());
        } else if (auto* boolean = dynamic_cast<BooleanFeature*>(f)) {
            if (boolean->firstShape()) m_bodyRegistry.consumeBodyByFeature(boolean->firstShape()->id(), boolean->id());
            if (!boolean->keepToolBodies()) {
                if (boolean->secondShape()) m_bodyRegistry.consumeBodyByFeature(boolean->secondShape()->id(), boolean->id());
                for (const IFeature* extra : boolean->extraToolShapes()) {
                    if (extra) m_bodyRegistry.consumeBodyByFeature(extra->id(), boolean->id());
                }
            }
        } else if (auto* hole = dynamic_cast<HoleWizardFeature*>(f)) {
            if (hole->targetBody()) m_bodyRegistry.consumeBodyByFeature(hole->targetBody()->id(), hole->id());
        } else if (auto* offset = dynamic_cast<OffsetFaceFeature*>(f)) {
            if (offset->targetBody()) m_bodyRegistry.consumeBodyByFeature(offset->targetBody()->id(), offset->id());
        } else if (auto* shell = dynamic_cast<ShellFeature*>(f)) {
            if (shell->targetBody()) m_bodyRegistry.consumeBodyByFeature(shell->targetBody()->id(), shell->id());
        } else if (auto* xform = dynamic_cast<TransformBodyFeature*>(f)) {
            if (xform->createCopy()) {
                const auto& copies = xform->resultBodies();
                for (size_t i = 0; i < copies.size(); ++i) {
                    const QString copyName = QStringLiteral("%1 (Copy %2)")
                        .arg(xform->name()).arg(static_cast<int>(i + 1));
                    m_bodyRegistry.registerBody(copyName, copies[i], xform->id());
                }
                continue;
            }
            if (xform->targetBody()) m_bodyRegistry.consumeBodyByFeature(xform->targetBody()->id(), xform->id());
        } else if (auto* rib = dynamic_cast<RibFeature*>(f)) {
            if (rib->targetBody()) m_bodyRegistry.consumeBodyByFeature(rib->targetBody()->id(), rib->id());
        } else if (dynamic_cast<ImportedBodyFeature*>(f)) {
            // Imported hardware body registers directly as a new independent Active body.
        }

        m_bodyRegistry.registerBody(f->name(), f->shape(), f->id());
    }

    m_combinedShape = m_bodyRegistry.buildActiveCompound();
    qCDebug(lcPartDoc) << "[PartDocument::updateCombinedShape] Active bodies:" << m_bodyRegistry.activeCount()
                       << "Consumed:" << m_bodyRegistry.consumedCount()
                       << "Combined IsNull:" << m_combinedShape.IsNull();
}

} // namespace TubeCAD::Model
