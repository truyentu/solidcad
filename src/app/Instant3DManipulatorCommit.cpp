/**
 * @file Instant3DManipulatorCommit.cpp
 * @brief Transient preview generation (Push/Pull, Sketch->Extrude, Sharp-Edge Fillet/Chamfer),
 *        safe in-place feature updates, and QUndoCommand commits
 */

#include "Instant3DManipulatorOps.h"
#include "Instant3DManipulatorInternal.h"

#include <TubeCAD/Model/Documents/PartDocument.h>
#include <TubeCAD/Model/Features/ChamferFeature.h>
#include <TubeCAD/Model/Features/CutExtrudeFeature.h>
#include <TubeCAD/Model/Features/CutRevolveFeature.h>
#include <TubeCAD/Model/Features/ExtrudeFeature.h>
#include <TubeCAD/Model/Features/FilletFeature.h>
#include <TubeCAD/Model/Features/OffsetFaceFeature.h>
#include <TubeCAD/Model/Features/RevolveFeature.h>
#include <TubeCAD/Model/Sketch/Sketch.h>

#include <BRepBndLib.hxx>
#include <BRepClass3d_SolidClassifier.hxx>
#include <Bnd_Box.hxx>
#include <Standard_Failure.hxx>
#include <TopAbs_State.hxx>
#include <gp_Pnt.hxx>

#include <QPointer>
#include <QUndoCommand>
#include <QUndoStack>

#include <algorithm>
#include <cmath>
#include <memory>

namespace TubeCAD::AppShell {

namespace Detail {

bool applyParamToExistingFeature(TubeCAD::Model::PartDocument* doc,
                                 const Instant3DHandleSpec& spec,
                                 double val,
                                 bool flipOverride,
                                 bool useFlipOverride)
{
    if (!doc || spec.featureId < 0) return false;
    auto* feat = doc->feature(spec.featureId);
    if (!feat) return false;

    switch (spec.kind) {
    case Instant3DTargetKind::ExtrudeDepth1: {
        double d = 1.0;
        bool flip = false;
        if (useFlipOverride) {
            d = std::max(0.5, std::abs(val));
            flip = flipOverride;
        } else {
            resolveDepth1AndFlip(spec, val, d, flip);
        }
        if (auto* ext = dynamic_cast<TubeCAD::Model::ExtrudeFeature*>(feat)) {
            ext->setFlipDirection(flip);
            ext->setDepth(d);
        } else if (auto* cut = dynamic_cast<TubeCAD::Model::CutExtrudeFeature*>(feat)) {
            cut->setFlipDirection(flip);
            cut->setDepth(d);
        } else {
            return false;
        }
        break;
    }
    case Instant3DTargetKind::ExtrudeDepth2: {
        auto* ext = dynamic_cast<TubeCAD::Model::ExtrudeFeature*>(feat);
        if (!ext) return false;
        ext->setDepth2(std::max(0.5, val));
        break;
    }
    case Instant3DTargetKind::ExtrudeSymmetric: {
        auto* ext = dynamic_cast<TubeCAD::Model::ExtrudeFeature*>(feat);
        if (!ext) return false;
        ext->setDepth(std::max(1.0, val));
        break;
    }
    case Instant3DTargetKind::OffsetFaceNormal: {
        auto* off = dynamic_cast<TubeCAD::Model::OffsetFaceFeature*>(feat);
        if (!off || std::abs(val) < 0.1) return false;
        const double prev = off->offsetMm();
        off->setOffsetMm(val);
        doc->markDirty(spec.featureId);
        doc->recompute();
        if (!off->hasShape()) {
            off->setOffsetMm(prev);
            doc->markDirty(spec.featureId);
            doc->recompute();
            return false;
        }
        return true;
    }
    case Instant3DTargetKind::FilletRadius: {
        auto* fil = dynamic_cast<TubeCAD::Model::FilletFeature*>(feat);
        if (!fil || val < 0.05) return false;
        const double prev = fil->radius();
        fil->setRadius(val);
        doc->markDirty(spec.featureId);
        doc->recompute();
        if (!fil->hasShape()) {
            fil->setRadius(prev);
            doc->markDirty(spec.featureId);
            doc->recompute();
            return false;
        }
        return true;
    }
    case Instant3DTargetKind::ChamferDistance: {
        auto* ch = dynamic_cast<TubeCAD::Model::ChamferFeature*>(feat);
        if (!ch || val < 0.05) return false;
        const double prev = ch->distance();
        ch->setDistance(val);
        doc->markDirty(spec.featureId);
        doc->recompute();
        if (!ch->hasShape()) {
            ch->setDistance(prev);
            doc->markDirty(spec.featureId);
            doc->recompute();
            return false;
        }
        return true;
    }
    case Instant3DTargetKind::ChamferDistance2: {
        auto* ch = dynamic_cast<TubeCAD::Model::ChamferFeature*>(feat);
        if (!ch || val < 0.05) return false;
        const double prev = ch->distance2();
        ch->setDistance2(val);
        doc->markDirty(spec.featureId);
        doc->recompute();
        if (!ch->hasShape()) {
            ch->setDistance2(prev);
            doc->markDirty(spec.featureId);
            doc->recompute();
            return false;
        }
        return true;
    }
    case Instant3DTargetKind::RevolveAngle: {
        const double clampedDeg = std::clamp(val, 5.0, 360.0);
        if (auto* rev = dynamic_cast<TubeCAD::Model::RevolveFeature*>(feat)) {
            const double prev = rev->angle();
            rev->setAngle(clampedDeg);
            doc->markDirty(spec.featureId);
            doc->recompute();
            if (!rev->hasShape()) {
                rev->setAngle(prev);
                doc->markDirty(spec.featureId);
                doc->recompute();
                return false;
            }
            return true;
        }
        if (auto* crev = dynamic_cast<TubeCAD::Model::CutRevolveFeature*>(feat)) {
            const double prev = crev->angle();
            crev->setAngle(clampedDeg);
            doc->markDirty(spec.featureId);
            doc->recompute();
            if (!crev->hasShape()) {
                crev->setAngle(prev);
                doc->markDirty(spec.featureId);
                doc->recompute();
                return false;
            }
            return true;
        }
        return false;
    }
    default:
        return false;
    }

    doc->markDirty(spec.featureId);
    doc->recompute();
    return feat->hasShape();
}

} // namespace Detail

namespace {

std::unique_ptr<TubeCAD::Model::IFeature> buildSketchToExtrudeCandidate(
    TubeCAD::Model::PartDocument* doc, int sketchId, double snappedVal, int newFeatureId, bool& outIsCut)
{
    outIsCut = false;
    if (!doc || std::abs(snappedVal) < 0.5) return nullptr;
    auto* sk = doc->sketch(sketchId);
    if (!sk || !sk->isClosed()) return nullptr;

    const double depth = std::abs(snappedVal);
    const bool flip = (snappedVal < 0.0);
    const auto n = sk->plane().normal().normalized();
    const Eigen::Vector3d skNorm(n.x(), n.y(), n.z());
    const Eigen::Vector3d dragDir = flip ? -skNorm : skNorm;
    const Eigen::Vector3d anchor = Detail::sketchProfileAnchor3D(*sk);
    const Eigen::Vector3d probe = anchor + dragDir * std::min(1.5, 0.25 * depth);

    for (const auto& b : doc->bodyRegistry().activeBodies()) {
        if (b.shape.IsNull()) continue;
        try {
            BRepClass3d_SolidClassifier cls(b.shape, gp_Pnt(probe.x(), probe.y(), probe.z()), 1e-4);
            if (cls.State() == TopAbs_IN) {
                auto* targetBody = doc->feature(b.sourceFeatureId);
                if (!targetBody || !targetBody->hasShape()) continue;
                auto cut = std::make_unique<TubeCAD::Model::CutExtrudeFeature>(newFeatureId);
                cut->setSketch(sk); cut->setTargetBody(targetBody); cut->setDepth(depth); cut->setFlipDirection(flip);
                if (cut->recompute() && cut->hasShape()) { outIsCut = true; return cut; }
            }
        } catch (const Standard_Failure&) {}
    }

    auto ext = std::make_unique<TubeCAD::Model::ExtrudeFeature>(newFeatureId);
    ext->setSketch(sk); ext->setDepth(depth); ext->setFlipDirection(flip); ext->setMergeResult(false);
    if (!ext->recompute() || !ext->hasShape()) return nullptr;

    Bnd_Box prismBox; BRepBndLib::Add(ext->shape(), prismBox); prismBox.Enlarge(0.25);
    const auto activeBodies = doc->bodyRegistry().activeBodies();
    for (auto it = activeBodies.rbegin(); it != activeBodies.rend(); ++it) {
        if (it->shape.IsNull()) continue;
        Bnd_Box bodyBox; BRepBndLib::Add(it->shape, bodyBox);
        if (prismBox.IsOut(bodyBox)) continue;
        auto* targetBody = doc->feature(it->sourceFeatureId);
        if (!targetBody || !targetBody->hasShape()) continue;

        ext->setMergeResult(true); ext->setMergeTargetFeature(targetBody);
        if (ext->recompute() && ext->hasShape()) { outIsCut = false; return ext; }
        ext->setMergeResult(false); ext->setMergeTargetFeature(nullptr); ext->recompute();
    }
    outIsCut = false;
    return ext->hasShape() ? std::move(ext) : nullptr;
}

std::unique_ptr<TubeCAD::Model::IFeature> buildSharpEdgeModifierCandidate(
    TubeCAD::Model::PartDocument* doc, const Instant3DHandleSpec& spec, double val, int newId)
{
    if (!doc || val < 0.05 || !spec.edgeRef.has_value()) return nullptr;
    auto* target = doc->feature(spec.featureId);
    if (!target || !target->hasShape()) return nullptr;

    if (spec.kind == Instant3DTargetKind::SharpEdgeFillet) {
        auto fil = std::make_unique<TubeCAD::Model::FilletFeature>(newId);
        fil->setBaseFeature(target);
        fil->setRadius(val);
        fil->setEdgeRefs({*spec.edgeRef});
        fil->setTangentPropagation(true);
        return (fil->recompute() && fil->hasShape()) ? std::move(fil) : nullptr;
    }

    auto ch = std::make_unique<TubeCAD::Model::ChamferFeature>(newId);
    ch->setBaseFeature(target);
    ch->setEdgeRefs({*spec.edgeRef});
    ch->setTangentPropagation(true);
    if (spec.kind == Instant3DTargetKind::SharpEdgeChamferSym) {
        ch->setDistance(val);
    } else if (spec.kind == Instant3DTargetKind::SharpEdgeChamferD1) {
        ch->setDistance(val);
        ch->setDistance2(val); // Exposes explicit D2 handle immediately after creation
    } else if (spec.kind == Instant3DTargetKind::SharpEdgeChamferD2) {
        ch->setDistance(std::min(2.0, val));
        ch->setDistance2(val);
    } else {
        return nullptr;
    }
    return (ch->recompute() && ch->hasShape()) ? std::move(ch) : nullptr;
}

class Instant3DParamUndoCommand : public QUndoCommand {
public:
    Instant3DParamUndoCommand(QPointer<TubeCAD::Model::PartDocument> doc, Instant3DHandleSpec startSpec,
                              double finalSnappedVal, Instant3DManipulatorOps::RefreshCallback onChanged)
        : QUndoCommand(QStringLiteral("Instant3D %1").arg(startSpec.label))
        , m_doc(doc), m_spec(std::move(startSpec)), m_finalVal(finalSnappedVal), m_onChanged(std::move(onChanged)) {}

    void redo() override {
        if (Detail::applyParamToExistingFeature(m_doc, m_spec, m_finalVal, false, false) && m_onChanged) m_onChanged();
    }
    void undo() override {
        if (Detail::applyParamToExistingFeature(m_doc, m_spec, m_spec.currentValue, m_spec.startFlipped, true) && m_onChanged) m_onChanged();
    }

private:
    QPointer<TubeCAD::Model::PartDocument> m_doc;
    Instant3DHandleSpec m_spec;
    double m_finalVal = 0.0;
    Instant3DManipulatorOps::RefreshCallback m_onChanged;
};

class Instant3DAddFeatureUndoCommand : public QUndoCommand {
public:
    Instant3DAddFeatureUndoCommand(QPointer<TubeCAD::Model::PartDocument> doc,
                                   std::unique_ptr<TubeCAD::Model::IFeature> feature,
                                   const QString& label, Instant3DManipulatorOps::RefreshCallback onChanged)
        : QUndoCommand(label), m_doc(doc), m_initialFeature(std::move(feature))
        , m_featureId(m_initialFeature ? m_initialFeature->id() : -1), m_onChanged(std::move(onChanged)) {}

    void redo() override {
        if (!m_doc) return;
        if (m_initialFeature) { m_doc->addFeature(std::move(m_initialFeature)); m_doc->recompute(); }
        else if (m_detached.feature) { m_doc->restoreDetachedFeature(std::move(m_detached)); m_doc->recompute(); }
        if (m_onChanged) m_onChanged();
    }
    void undo() override {
        if (!m_doc || m_featureId < 0) return;
        m_detached = m_doc->detachFeatureForUndo(m_featureId);
        m_doc->recompute();
        if (m_onChanged) m_onChanged();
    }

private:
    QPointer<TubeCAD::Model::PartDocument> m_doc;
    std::unique_ptr<TubeCAD::Model::IFeature> m_initialFeature;
    TubeCAD::Model::DetachedFeatureRecord m_detached;
    int m_featureId = -1;
    Instant3DManipulatorOps::RefreshCallback m_onChanged;
};

} // namespace

TopoDS_Shape Instant3DManipulatorOps::buildTransientDragPreview(
    TubeCAD::Model::PartDocument* doc, const Instant3DHandleSpec& startSpec, double snappedValue, bool& outIsCut)
{
    outIsCut = false;
    if (!doc) return TopoDS_Shape();

    if (startSpec.kind == Instant3DTargetKind::SideFacePushPull) {
        if (std::abs(snappedValue) < 0.25) return TopoDS_Shape();
        auto* target = doc->feature(startSpec.featureId);
        if (!target || !target->hasShape()) return TopoDS_Shape();
        outIsCut = (snappedValue < 0.0);
        TubeCAD::Model::OffsetFaceFeature previewOff(999991);
        previewOff.setTargetBody(target);
        previewOff.setFaceIndex(startSpec.faceIndex);
        if (startSpec.faceRef.has_value() && startSpec.faceRef->isValidRef()) previewOff.setFaceRef(*startSpec.faceRef);
        previewOff.setOffsetMm(snappedValue);
        if (previewOff.recompute() && previewOff.hasShape()) return previewOff.shape();
    } else if (startSpec.kind == Instant3DTargetKind::SketchToExtrude) {
        auto cand = buildSketchToExtrudeCandidate(doc, startSpec.sketchId, snappedValue, 999992, outIsCut);
        if (cand && cand->hasShape()) return cand->shape();
    } else if (startSpec.kind == Instant3DTargetKind::SharpEdgeFillet ||
               startSpec.kind == Instant3DTargetKind::SharpEdgeChamferSym ||
               startSpec.kind == Instant3DTargetKind::SharpEdgeChamferD1 ||
               startSpec.kind == Instant3DTargetKind::SharpEdgeChamferD2) {
        auto cand = buildSharpEdgeModifierCandidate(doc, startSpec, std::abs(snappedValue), 999993);
        if (auto* fil = dynamic_cast<TubeCAD::Model::FilletFeature*>(cand.get())) {
            return !fil->generatedFacesCompound().IsNull() ? fil->generatedFacesCompound() : fil->shape();
        }
        if (auto* ch = dynamic_cast<TubeCAD::Model::ChamferFeature*>(cand.get())) {
            return !ch->generatedFacesCompound().IsNull() ? ch->generatedFacesCompound() : ch->shape();
        }
    }
    return TopoDS_Shape();
}

bool Instant3DManipulatorOps::applyLiveInPlaceDrag(
    TubeCAD::Model::PartDocument* doc, const Instant3DHandleSpec& startSpec,
    double snappedValue, RefreshCallback onViewsChanged)
{
    const bool ok = Detail::applyParamToExistingFeature(doc, startSpec, snappedValue, false, false);
    if (ok && onViewsChanged) onViewsChanged();
    return ok;
}

void Instant3DManipulatorOps::restoreCancelledInPlaceDrag(
    TubeCAD::Model::PartDocument* doc, const Instant3DHandleSpec& startSpec, RefreshCallback onViewsChanged)
{
    if (Detail::applyParamToExistingFeature(doc, startSpec, startSpec.currentValue, startSpec.startFlipped, true) && onViewsChanged) {
        onViewsChanged();
    }
}

int Instant3DManipulatorOps::commitDragWithUndo(
    TubeCAD::Model::PartDocument* doc, QUndoStack* undoStack,
    const Instant3DHandleSpec& startSpec, double finalSnappedValue, RefreshCallback onViewsChanged)
{
    if (!doc) return -1;

    if (startSpec.kind == Instant3DTargetKind::SideFacePushPull) {
        if (std::abs(finalSnappedValue) < 0.25) return -1;
        auto* target = doc->feature(startSpec.featureId);
        if (!target || !target->hasShape()) return -1;

        auto offOwned = std::make_unique<TubeCAD::Model::OffsetFaceFeature>(doc->nextObjectId());
        const int newId = offOwned->id();
        offOwned->setTargetBody(target);
        offOwned->setFaceIndex(startSpec.faceIndex);
        if (startSpec.faceRef.has_value() && startSpec.faceRef->isValidRef()) offOwned->setFaceRef(*startSpec.faceRef);
        else {
            const TopoDS_Face pf = faceAtIndex(target->shape(), startSpec.faceIndex);
            if (!pf.IsNull()) {
                offOwned->setFaceRef(TubeCAD::Model::TopoRefResolver::captureFaceRef(
                    0, target->id(), TubeCAD::Model::TopoRole::GenericFace, -1,
                    pf, target->shape(), target->shapeHistory()));
            }
        }
        offOwned->setOffsetMm(finalSnappedValue);
        if (!offOwned->recompute() || !offOwned->hasShape()) return -1;

        if (undoStack) {
            undoStack->push(new Instant3DAddFeatureUndoCommand(
                doc, std::move(offOwned),
                QStringLiteral("Instant3D Push/Pull (%1 mm)").arg(finalSnappedValue, 0, 'f', 1),
                std::move(onViewsChanged)));
        } else {
            doc->addFeature(std::move(offOwned)); doc->recompute();
            if (onViewsChanged) onViewsChanged();
        }
        return doc->feature(newId) ? newId : -1;
    }

    if (startSpec.kind == Instant3DTargetKind::SketchToExtrude) {
        bool isCut = false;
        const int newId = doc->nextObjectId();
        auto featOwned = buildSketchToExtrudeCandidate(doc, startSpec.sketchId, finalSnappedValue, newId, isCut);
        if (!featOwned || !featOwned->hasShape()) return -1;

        const QString cmdLabel = QStringLiteral("Instant3D %1 (%2 mm)")
            .arg(isCut ? QStringLiteral("Cut-Extrude") : QStringLiteral("Boss-Extrude"))
            .arg(std::abs(finalSnappedValue), 0, 'f', 1);
        if (undoStack) {
            undoStack->push(new Instant3DAddFeatureUndoCommand(doc, std::move(featOwned), cmdLabel, std::move(onViewsChanged)));
        } else {
            doc->addFeature(std::move(featOwned)); doc->recompute();
            if (onViewsChanged) onViewsChanged();
        }
        return doc->feature(newId) ? newId : -1;
    }

    if (startSpec.kind == Instant3DTargetKind::SharpEdgeFillet ||
        startSpec.kind == Instant3DTargetKind::SharpEdgeChamferSym ||
        startSpec.kind == Instant3DTargetKind::SharpEdgeChamferD1 ||
        startSpec.kind == Instant3DTargetKind::SharpEdgeChamferD2) {
        const double posVal = std::abs(finalSnappedValue);
        if (posVal < 0.05) return -1;
        const int newId = doc->nextObjectId();
        auto featOwned = buildSharpEdgeModifierCandidate(doc, startSpec, posVal, newId);
        if (!featOwned || !featOwned->hasShape()) return -1;

        const QString cmdLabel = (startSpec.kind == Instant3DTargetKind::SharpEdgeFillet)
            ? QStringLiteral("Instant3D Fillet (R%1 mm)").arg(posVal, 0, 'f', 1)
            : QStringLiteral("Instant3D Chamfer (%1 mm)").arg(posVal, 0, 'f', 1);
        if (undoStack) {
            undoStack->push(new Instant3DAddFeatureUndoCommand(doc, std::move(featOwned), cmdLabel, std::move(onViewsChanged)));
        } else {
            doc->addFeature(std::move(featOwned)); doc->recompute();
            if (onViewsChanged) onViewsChanged();
        }
        return doc->feature(newId) ? newId : -1;
    }

    if (startSpec.featureId < 0) return -1;
    bool changed = std::abs(finalSnappedValue - startSpec.currentValue) > 1e-4;
    if (startSpec.kind == Instant3DTargetKind::ExtrudeDepth1) {
        double d = 0.0; bool f = false;
        Detail::resolveDepth1AndFlip(startSpec, finalSnappedValue, d, f);
        changed = (f != startSpec.startFlipped) || (std::abs(d - startSpec.currentValue) > 1e-4);
    }
    if (!changed) return startSpec.featureId;

    if (undoStack) {
        undoStack->push(new Instant3DParamUndoCommand(doc, startSpec, finalSnappedValue, std::move(onViewsChanged)));
    } else {
        Detail::applyParamToExistingFeature(doc, startSpec, finalSnappedValue, false, false);
        if (onViewsChanged) onViewsChanged();
    }
    return startSpec.featureId;
}

} // namespace TubeCAD::AppShell
