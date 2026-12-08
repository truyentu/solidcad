// libs/TubeCAD.Model/src/Documents/PartDocumentSurfaceOps.cpp
#include "PartDocumentSurfaceOps.h"

#include <TubeCAD/Model/Documents/PartDocument.h>
#include <TubeCAD/Model/Features/CutExtrudeFeature.h>
#include <TubeCAD/Model/Features/CutRevolveFeature.h>
#include <TubeCAD/Model/Features/ExtrudeFeature.h>
#include <TubeCAD/Model/Features/HoleWizardFeature.h>
#include <TubeCAD/Model/Features/HoleWizardHostOps.h>
#include <TubeCAD/Model/Features/SketchBasedFeature.h>
#include <TubeCAD/Model/Features/SplitPanelsFeature.h>
#include <TubeCAD/Model/Features/SubD3DCurveFeature.h>
#include <TubeCAD/Model/Features/SubDSurfaceFeature.h>
#include <TubeCAD/Model/Features/SurfaceTrimFeature.h>
#include <TubeCAD/Model/Features/SweepFeature.h>
#include <TubeCAD/Model/Sketch/Sketch.h>

#include <QString>

namespace TubeCAD::Model::PartDocumentSurfaceOps {

namespace {

bool isSketchHostInactive(const Sketch* sk, const std::unordered_set<int>& inactiveFeatureIds)
{
    return sk && sk->hostSupport().kind == SketchHostKind::SolidFace &&
           inactiveFeatureIds.find(sk->hostSupport().hostFeatureId) != inactiveFeatureIds.end();
}

bool looksLikeMissingTopoRef(const QString& msg)
{
    if (msg.isEmpty()) return false;
    return msg.contains(QLatin1String("WARN_MISSING_TOPOREF"), Qt::CaseInsensitive) ||
           msg.contains(QLatin1String("MISSING_TOPOREF"), Qt::CaseInsensitive) ||
           msg.contains(QLatin1String("Referenced face"), Qt::CaseInsensitive) ||
           msg.contains(QLatin1String("host face"), Qt::CaseInsensitive);
}

} // namespace

bool detachRemovedSurfaceFeatureRef(
    IFeature* other,
    IFeature* removedPtr,
    std::vector<std::pair<int, int>>* outDetachedSlots)
{
    if (!other || !removedPtr) return false;
    const int oid = other->id();
    if (auto* trim = dynamic_cast<SurfaceTrimFeature*>(other)) {
        if (trim->targetBody() == removedPtr) {
            trim->setTargetBody(nullptr);
            if (outDetachedSlots) outDetachedSlots->emplace_back(oid, 17);
            return true;
        }
    } else if (auto* split = dynamic_cast<SplitPanelsFeature*>(other)) {
        if (split->targetBody() == removedPtr) {
            split->setTargetBody(nullptr);
            if (outDetachedSlots) outDetachedSlots->emplace_back(oid, 18);
            return true;
        }
    } else if (auto* crv = dynamic_cast<SubD3DCurveFeature*>(other)) {
        if (crv->sourceFeature() == removedPtr) {
            crv->setSourceFeature(nullptr);
            if (outDetachedSlots) outDetachedSlots->emplace_back(oid, 19);
            return true;
        }
    } else if (auto* sw = dynamic_cast<SweepFeature*>(other)) {
        if (sw->pathSourceBody() == removedPtr) {
            sw->setPathEdgeRefs(sw->pathEdgeRefs(), nullptr);
            if (outDetachedSlots) outDetachedSlots->emplace_back(oid, 20);
            return true;
        }
    }
    return false;
}

bool reattachRestoredSurfaceFeatureRef(
    IFeature* other,
    IFeature* restoredPtr,
    int slot)
{
    if (!other) return false;
    if (slot == 17) {
        if (auto* trim = dynamic_cast<SurfaceTrimFeature*>(other)) {
            trim->setTargetBody(restoredPtr);
            return true;
        }
    } else if (slot == 18) {
        if (auto* split = dynamic_cast<SplitPanelsFeature*>(other)) {
            split->setTargetBody(restoredPtr);
            return true;
        }
    } else if (slot == 19) {
        if (auto* crv = dynamic_cast<SubD3DCurveFeature*>(other)) {
            crv->setSourceFeature(dynamic_cast<SubDSurfaceFeature*>(restoredPtr));
            return true;
        }
    } else if (slot == 20) {
        if (auto* sw = dynamic_cast<SweepFeature*>(other)) {
            sw->setPathEdgeRefs(sw->pathEdgeRefs(), restoredPtr);
            return true;
        }
    }
    return false;
}

bool hasInactiveSurfaceParent(
    const IFeature* f,
    const std::unordered_set<int>& inactiveFeatureIds)
{
    if (!f || inactiveFeatureIds.empty()) return false;
    auto isInactive = [&](const IFeature* p) {
        return p && inactiveFeatureIds.find(p->id()) != inactiveFeatureIds.end();
    };
    if (const auto* trim = dynamic_cast<const SurfaceTrimFeature*>(f)) {
        return isInactive(trim->targetBody()) || isSketchHostInactive(trim->trimSketch(), inactiveFeatureIds);
    }
    if (const auto* split = dynamic_cast<const SplitPanelsFeature*>(f)) {
        return isInactive(split->targetBody()) || isSketchHostInactive(split->splitSketch(), inactiveFeatureIds);
    }
    if (const auto* crv = dynamic_cast<const SubD3DCurveFeature*>(f)) {
        return isInactive(crv->sourceFeature());
    }
    if (const auto* sw = dynamic_cast<const SweepFeature*>(f)) {
        if (isInactive(sw->pathSourceBody())) return true;
    }
    if (const auto* ext = dynamic_cast<const ExtrudeFeature*>(f)) {
        if (ext->directionMode() == ExtrudeDirection::UpToBody &&
            isInactive(ext->mergeTargetFeature()) &&
            (ext->enforceOuterSkinUntouched() || ext->upToBodyShape().IsNull())) {
            return true;
        }
    }
    return false;
}

bool isSketchUsedBySurfaceFeature(const IFeature* f, const Sketch* sketch)
{
    if (!f || !sketch) return false;
    if (const auto* trim = dynamic_cast<const SurfaceTrimFeature*>(f)) {
        return trim->trimSketch() == sketch;
    }
    if (const auto* split = dynamic_cast<const SplitPanelsFeature*>(f)) {
        return split->splitSketch() == sketch;
    }
    return false;
}

void detachSketchFromSurfaceFeature(IFeature* f, const Sketch* sketch)
{
    if (!f || !sketch) return;
    if (auto* trim = dynamic_cast<SurfaceTrimFeature*>(f)) {
        if (trim->trimSketch() == sketch) trim->setTrimSketch(nullptr);
    } else if (auto* split = dynamic_cast<SplitPanelsFeature*>(f)) {
        if (split->splitSketch() == sketch) split->setSplitSketch(nullptr);
    }
}

bool registerSurfaceFeatureBodies(IFeature* f, BodyRegistry& registry)
{
    if (!f) return false;

    if (dynamic_cast<SubD3DCurveFeature*>(f) != nullptr) {
        // Pure 3D TopoDS_Wire curve feature: intentionally NOT registered as Solid/SurfaceShell in BodyRegistry
        return true;
    }

    if (auto* subd = dynamic_cast<SubDSurfaceFeature*>(f)) {
        const BodyKind kind = subd->isOpenShell() ? BodyKind::SurfaceShell : BodyKind::Solid;
        registry.registerBody(subd->name(), subd->shape(), subd->id(), kind, -1);
        return true;
    }

    if (auto* trim = dynamic_cast<SurfaceTrimFeature*>(f)) {
        if (trim->targetBody()) {
            registry.consumeBodyByFeature(trim->targetBody()->id(), trim->id());
        }
        const BodyKind kind = trim->isOpenShell() ? BodyKind::SurfaceShell : BodyKind::Solid;
        registry.registerBody(trim->name(), trim->shape(), trim->id(), kind, -1);
        return true;
    }

    if (auto* split = dynamic_cast<SplitPanelsFeature*>(f)) {
        if (split->targetBody()) {
            registry.consumeBodyByFeature(split->targetBody()->id(), split->id());
        }
        const auto& panels = split->panels();
        if (!panels.empty()) {
            for (const auto& panel : panels) {
                const QString customName = split->panelCustomName(panel.panelUid);
                const QString pName = !customName.isEmpty()
                    ? customName
                    : QStringLiteral("%1 (Panel %2)").arg(split->name()).arg(static_cast<qulonglong>(panel.panelUid));
                const BodyKind kind = panel.isSolid ? BodyKind::Solid : BodyKind::SurfaceShell;
                registry.registerBody(pName, panel.shape, split->id(), kind,
                                      static_cast<int>(panel.panelUid));
            }
        } else {
            registry.registerBody(split->name(), split->shape(), split->id(), BodyKind::Solid, -1);
        }
        return true;
    }

    return false;
}

std::vector<int> collectMissingTopoRefFeatures(const PartDocument& doc)
{
    std::vector<int> out;
    for (const IFeature* f : doc.features()) {
        if (!f || f->isSuppressed() || doc.isFeatureRolledBack(f->id())) continue;
        bool missing = (!f->isValid() && looksLikeMissingTopoRef(f->errorMessage()));
        if (!missing) {
            if (const auto* sbf = dynamic_cast<const SketchBasedFeature*>(f)) {
                const Sketch* sk = sbf->sketch();
                if (sk && sk->hostSupport().kind == SketchHostKind::SolidFace &&
                    sk->hostSupportState() == TopoRefState::StaleMissingRef) {
                    missing = true;
                }
            }
        }
        if (missing) {
            out.push_back(f->id());
        }
    }
    return out;
}

bool reattachFeatureReference(
    PartDocument& doc,
    int featureId,
    int newHostFeatureId,
    const TopoDS_Face& newHostFace)
{
    IFeature* hostFeat = doc.feature(newHostFeatureId);
    if (!hostFeat || !hostFeat->hasShape() || newHostFace.IsNull()) return false;

    const SolidBodyRecord* hostRec = doc.bodyRegistry().findActiveBodyByFeature(newHostFeatureId);
    const int bodyId = hostRec ? hostRec->bodyId : 0;

    if (Sketch* sk = doc.sketch(featureId)) {
        const TopoRef ref = TopoRefResolver::captureFaceRef(
            bodyId, newHostFeatureId, TopoRole::GenericFace, -1,
            newHostFace, hostFeat->shape(), hostFeat->shapeHistory());
        if (!ref.isValidRef()) return false;
        if (!doc.attachSketchToSolidFace(sk->id(), newHostFeatureId, ref, sk->hostSupport().flipNormal)) {
            return false;
        }
        doc.recompute();
        return true;
    }

    IFeature* feat = doc.feature(featureId);
    if (!feat) return false;

    if (auto* hole = dynamic_cast<HoleWizardFeature*>(feat)) {
        HoleHostSupport newSupport;
        Geometry::Plane hostPlane;
        if (!HoleWizardHostOps::captureHostSupport(*hostFeat, bodyId, newHostFace, newSupport, hostPlane)) {
            return false;
        }
        hole->setTargetBody(hostFeat);
        hole->setHostSupport(newSupport);
        doc.syncSketchDependencies();
        doc.markDirty(hole->id());
        doc.recompute();
        return hole->isValid() && hole->hasShape();
    }

    if (auto* sbf = dynamic_cast<SketchBasedFeature*>(feat)) {
        Sketch* sk = sbf->sketch();
        if (!sk) return false;
        const TopoRef ref = TopoRefResolver::captureFaceRef(
            bodyId, newHostFeatureId, TopoRole::GenericFace, -1,
            newHostFace, hostFeat->shape(), hostFeat->shapeHistory());
        if (!ref.isValidRef()) return false;
        if (!doc.attachSketchToSolidFace(sk->id(), newHostFeatureId, ref, sk->hostSupport().flipNormal)) {
            return false;
        }
        if (auto* ext = dynamic_cast<ExtrudeFeature*>(feat)) {
            if (ext->mergeResult() || ext->directionMode() == ExtrudeDirection::UpToBody) {
                ext->setMergeTargetFeature(hostFeat);
            }
        } else if (auto* cut = dynamic_cast<CutExtrudeFeature*>(feat)) {
            cut->setTargetBody(hostFeat);
        } else if (auto* cutRev = dynamic_cast<CutRevolveFeature*>(feat)) {
            cutRev->setTargetBody(hostFeat);
        }
        doc.syncSketchDependencies();
        doc.markDirty(feat->id());
        doc.recompute();
        return feat->isValid() && feat->hasShape();
    }

    if (auto* trim = dynamic_cast<SurfaceTrimFeature*>(feat)) {
        trim->setTargetBody(hostFeat);
        doc.syncSketchDependencies();
        doc.markDirty(trim->id());
        doc.recompute();
        return trim->isValid() && trim->hasShape();
    }

    if (auto* split = dynamic_cast<SplitPanelsFeature*>(feat)) {
        split->setTargetBody(hostFeat);
        doc.syncSketchDependencies();
        doc.markDirty(split->id());
        doc.recompute();
        return split->isValid() && split->hasShape();
    }

    return false;
}

} // namespace TubeCAD::Model::PartDocumentSurfaceOps
