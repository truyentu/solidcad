// src/app/SurfaceFeatureEditBridge.cpp
#include "SurfaceFeatureEditBridge.h"

#include "ParametricHistoryController.h"
#include "SurfaceSubDController.h"

#include <TubeCAD/Model/Documents/PartDocument.h>
#include <TubeCAD/Model/Features/SubDSurfaceFeature.h>

#include <TopExp_Explorer.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Face.hxx>

#include <algorithm>

namespace TubeCAD::AppShell {

SurfaceFeatureEditBridge::SurfaceFeatureEditBridge(
    TubeCAD::Model::PartDocument* partDoc,
    ParametricHistoryController* historyCtrl,
    SurfaceSubDController* surfaceCtrl,
    QObject* parent)
    : QObject(parent)
    , m_partDoc(partDoc)
    , m_historyCtrl(historyCtrl)
    , m_surfaceCtrl(surfaceCtrl)
{
    if (m_surfaceCtrl) {
        connect(m_surfaceCtrl, &SurfaceSubDController::subDFeatureCommitted,
                this, [this](int) { restoreRollbackAfterEdit(); });
        connect(m_surfaceCtrl, &SurfaceSubDController::subDSessionCancelled,
                this, [this]() { restoreRollbackAfterEdit(); });
    }
}

bool SurfaceFeatureEditBridge::handleEditFeatureIfSurface(int featureId)
{
    if (!m_partDoc || !m_surfaceCtrl) return false;
    auto* feat = dynamic_cast<TubeCAD::Model::SubDSurfaceFeature*>(m_partDoc->feature(featureId));
    if (!feat) return false;

    // Rollback to feature ordinal k so downstream bosses/trims stay paused while editing cage
    const auto feats = m_partDoc->features();
    int targetOrdinal = -1;
    for (int i = 0; i < static_cast<int>(feats.size()); ++i) {
        if (feats[static_cast<size_t>(i)] && feats[static_cast<size_t>(i)]->id() == featureId) {
            targetOrdinal = i + 1;
            break;
        }
    }
    if (m_historyCtrl && targetOrdinal > 0 && targetOrdinal < static_cast<int>(feats.size())) {
        m_savedRollbackIndex = m_partDoc->rollbackIndex();
        m_hasSavedRollback = true;
        m_historyCtrl->rollbackToOrdinal(targetOrdinal);
    } else {
        m_hasSavedRollback = false;
    }

    const bool entered = m_surfaceCtrl->enterSubDEditMode(featureId, feat->name());
    if (!entered) restoreRollbackAfterEdit();
    return entered;
}

bool SurfaceFeatureEditBridge::hasMissingTopoRef(int featureId) const
{
    if (!m_partDoc) return false;
    const auto missing = m_partDoc->missingTopoRefFeatures();
    return std::find(missing.begin(), missing.end(), featureId) != missing.end();
}

bool SurfaceFeatureEditBridge::reattachMissingReference(int featureId)
{
    if (!m_partDoc) return false;

    // Find best active host face (preferring a SubDSurfaceFeature, falling back to any active solid/shell body)
    int hostFeatureId = -1;
    TopoDS_Face hostFace;
    for (auto* f : m_partDoc->features()) {
        if (!f || f->id() == featureId || f->isSuppressed() || !f->hasShape()) continue;
        if (dynamic_cast<TubeCAD::Model::SubDSurfaceFeature*>(f)) {
            TopExp_Explorer exp(f->shape(), TopAbs_FACE);
            if (exp.More()) {
                hostFeatureId = f->id();
                hostFace = TopoDS::Face(exp.Current());
                break;
            }
        }
    }
    if (hostFace.IsNull()) {
        for (const auto& b : m_partDoc->bodyRegistry().activeBodies()) {
            if (b.sourceFeatureId == featureId || b.shape.IsNull()) continue;
            TopExp_Explorer exp(b.shape, TopAbs_FACE);
            if (exp.More()) {
                hostFeatureId = b.sourceFeatureId;
                hostFace = TopoDS::Face(exp.Current());
                break;
            }
        }
    }

    if (hostFeatureId < 0 || hostFace.IsNull()) {
        emit statusMessage(QStringLiteral("Re-attach Reference: no active valid host face available."));
        return false;
    }

    const bool ok = m_partDoc->reattachFeatureReference(featureId, hostFeatureId, hostFace);
    if (ok) {
        m_partDoc->recompute();
        if (m_historyCtrl) m_historyCtrl->syncTreeAndTimelineState();
        emit statusMessage(QStringLiteral("Re-attached feature #%1 reference onto host #%2 and recomputed.")
                               .arg(featureId).arg(hostFeatureId));
    } else {
        emit statusMessage(QStringLiteral("Re-attach Reference failed for feature #%1.").arg(featureId));
    }
    return ok;
}

void SurfaceFeatureEditBridge::restoreRollbackAfterEdit()
{
    if (!m_hasSavedRollback) return;
    m_hasSavedRollback = false;
    if (!m_historyCtrl) return;
    if (m_savedRollbackIndex < 0) m_historyCtrl->rollToEnd();
    else m_historyCtrl->rollbackToOrdinal(m_savedRollbackIndex);
}

} // namespace TubeCAD::AppShell
