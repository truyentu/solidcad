/**
 * @file ProjectSessionStateBridge.cpp
 * @brief Implements .tcproj v2 capture & async-safe restore for TubeFrameAssembly, ScanSessionState, and 3D Datums
 */

#include "ProjectSessionStateBridge.h"

#include "core/datum/DatumManager.h"
#include "core/occt/RollCageProject.h"
#include "viewer/DatumPointOverlay.h"
#include "viewer/VtkStlLoader.h"

#include <QDir>
#include <QFileInfo>
#include <gp_Pnt.hxx>

#include <utility>

#ifdef TUBECAD_NEW_MODEL
#include <TubeCAD/Model/Documents/PartDocument.h>
#include <TubeCAD/Model/Features/ChamferFeature.h>
#include <TubeCAD/Model/Features/ExtrudeUpToStl.h>
#include <TubeCAD/Model/Features/FilletFeature.h>
#include <TubeCAD/TubeCore/TubeFrameCodec.h>
#if defined(TUBECAD_HAS_FUSION_SHELL)
#include <TubeCAD/UI/Shell/ViewportHudOverlay.h>
#include <scan/ScanDatumTools.h>
#endif
#endif

namespace {
bool scanPathsMatch(const QString& a, const QString& b)
{
    if (a.isEmpty() || b.isEmpty()) return true;
    const QFileInfo fa(a), fb(b);
    const QString ca = fa.canonicalFilePath();
    const QString cb = fb.canonicalFilePath();
    if (!ca.isEmpty() && !cb.isEmpty()) return ca.compare(cb, Qt::CaseInsensitive) == 0;
    return QDir::cleanPath(fa.absoluteFilePath()).compare(
               QDir::cleanPath(fb.absoluteFilePath()), Qt::CaseInsensitive) == 0;
}
} // namespace

ProjectSessionStateBridge::ProjectSessionStateBridge(Deps deps, QObject* parent)
    : QObject(parent)
    , m_deps(std::move(deps))
{
#ifdef TUBECAD_NEW_MODEL
    if (m_deps.stlLoader) {
        connect(m_deps.stlLoader.data(), &StlLoader::loadCompleteEx, this,
                [this](const StlLoader::LoadResult& res) {
                    onStlLoadComplete(res.loadedFilePath);
                });
        connect(m_deps.stlLoader.data(), &StlLoader::loadError, this, [this](const QString&) {
            cancelPendingAsyncScanRestore();
        });
    }
#endif
}

#ifdef TUBECAD_NEW_MODEL

void ProjectSessionStateBridge::captureIntoMetadata(TubeCAD::Model::ProjectMetadataV2& meta) const
{
    if (m_deps.partDocument && meta.topoRefs.empty()) {
        for (const auto* f : m_deps.partDocument->features()) {
            if (!f) continue;
            if (const auto* fil = dynamic_cast<const TubeCAD::Model::FilletFeature*>(f)) {
                for (const auto& r : fil->edgeRefs()) meta.topoRefs.push_back(r);
            } else if (const auto* ch = dynamic_cast<const TubeCAD::Model::ChamferFeature*>(f)) {
                for (const auto& r : ch->edgeRefs()) meta.topoRefs.push_back(r);
            }
        }
    }

#if defined(TUBECAD_HAS_FUSION_SHELL)
    if (m_deps.tubeSession) {
        const auto hiddenIds = m_deps.hiddenTubeIdsProvider ? m_deps.hiddenTubeIdsProvider() : std::vector<int>{};
        meta.tubeFrameData = TubeCAD::TubeCore::TubeFrameCodec::serializeAssembly(
            m_deps.tubeSession->assembly, hiddenIds);
    }

    if (m_deps.scanSession && m_deps.scanSession->hasRawMesh()) {
        const auto& st = *m_deps.scanSession;
        meta.scanState.hasState = true;
        meta.scanState.transform = st.transform;
        meta.scanState.cropActive = st.cropActive;
        meta.scanState.cropBox = st.cropBox;
        meta.scanState.hiddenTriangleFlags = st.hiddenTriangleFlags;
        meta.scanState.hiddenIslandCount = st.hiddenIslandCount;
        meta.scanState.hiddenTriangleCount = st.hiddenTriangleCount;
        meta.scanState.liveSectionActive = st.liveSection.active;
        meta.scanState.liveSectionAutoClip = st.liveSection.autoClip;
        meta.scanState.liveSectionOrigin = st.liveSection.planeOriginWorld;
        meta.scanState.liveSectionNormal = st.liveSection.planeNormalWorld;
    }

    if (m_deps.datumPointOverlay) {
        for (const auto& pt : m_deps.datumPointOverlay->points()) {
            meta.scanState.datumPoints.push_back({pt.name, pt.position, pt.isVisible});
        }
    }
#endif

    if (m_deps.rollCageProject && m_deps.rollCageProject->datumManager()) {
        for (const auto& ax : m_deps.rollCageProject->datumManager()->axes()) {
            const gp_Pnt a = ax.point1;
            const gp_Pnt b = ax.point2;
            meta.scanState.datumAxes.push_back({
                ax.name,
                Eigen::Vector3d(a.X(), a.Y(), a.Z()),
                Eigen::Vector3d(b.X(), b.Y(), b.Z()),
                ax.isVisible
            });
        }
    }
}

bool ProjectSessionStateBridge::stageExtraMetadataForLoad(
    const TubeCAD::Model::ProjectMetadataV2& meta,
    QString* errorOut)
{
    m_stagedTubeAssembly.clear();
    m_stagedHiddenTubeIds.clear();
    return TubeCAD::TubeCore::TubeFrameCodec::deserializeAssembly(
        meta.tubeFrameData, m_stagedTubeAssembly, &m_stagedHiddenTubeIds, errorOut);
}

void ProjectSessionStateBridge::cancelPendingAsyncScanRestore()
{
    m_pendingAsyncScanPath.clear();
    m_pendingAsyncScanState.reset();
    m_pendingLiveSectionState.reset();
}

void ProjectSessionStateBridge::applyCommittedMetadata(
    const TubeCAD::Model::ProjectMetadataV2& meta,
    bool asyncScanDispatched,
    bool hasLegacyRollCageSidecar)
{
    cancelPendingAsyncScanRestore();

#if defined(TUBECAD_HAS_FUSION_SHELL)
    if (m_deps.restoreTubeAssemblyCallback) {
        m_deps.restoreTubeAssemblyCallback(std::move(m_stagedTubeAssembly), m_stagedHiddenTubeIds);
    }
#endif
    m_stagedTubeAssembly.clear();
    m_stagedHiddenTubeIds.clear();

#if defined(TUBECAD_HAS_FUSION_SHELL)
    if (m_deps.datumPointOverlay) {
        m_deps.datumPointOverlay->clearPoints();
        for (const auto& pt : meta.scanState.datumPoints) {
            const int pid = m_deps.datumPointOverlay->addPoint(pt.name, pt.position);
            if (pid >= 0 && !pt.visible) m_deps.datumPointOverlay->setPointVisible(pid, false);
        }
    }
#endif

    if (!hasLegacyRollCageSidecar && m_deps.rollCageProject && m_deps.rollCageProject->datumManager()) {
        DatumManager* dm = m_deps.rollCageProject->datumManager();
        dm->clearUserDatums();
        for (const auto& ax : meta.scanState.datumAxes) {
            const int aid = dm->createAxisFrom2Points(
                gp_Pnt(ax.p1.x(), ax.p1.y(), ax.p1.z()),
                gp_Pnt(ax.p2.x(), ax.p2.y(), ax.p2.z()),
                ax.name);
            if (aid >= 0 && !ax.visible) dm->setAxisVisible(aid, false);
        }
    }

#if defined(TUBECAD_HAS_FUSION_SHELL)
    if (m_deps.appendDatumsToBrowserCallback) {
        m_deps.appendDatumsToBrowserCallback();
    }
#endif

    if (!meta.scanState.hasState) {
#if defined(TUBECAD_HAS_FUSION_SHELL)
        if (!asyncScanDispatched && m_deps.viewportHud) {
            m_deps.viewportHud->setCropBoxEnabled(false);
            m_deps.viewportHud->setLiveSliceEnabled(false);
            m_deps.viewportHud->setAutoClipEnabled(false);
        }
#endif
        return;
    }
    if (asyncScanDispatched) {
        m_pendingAsyncScanPath = meta.scanRef.filePath;
        m_pendingAsyncScanState = meta.scanState;
    } else {
        applyScanStateToSession(meta.scanState, true);
    }
}

void ProjectSessionStateBridge::applyScanStateToSession(
    const TubeCAD::Model::ProjectScanStateV2& state,
    bool sliceImmediately)
{
#if defined(TUBECAD_HAS_FUSION_SHELL)
    if (!m_deps.scanSession || !m_deps.scanSession->hasRawMesh()) return;
    auto& session = *m_deps.scanSession;

    if (state.transform.isValid()) {
        session.transform = state.transform;
    }
    session.cropActive = state.cropActive && state.cropBox.valid;
    if (state.cropBox.valid) {
        session.cropBox = state.cropBox;
    }
    if (!state.hiddenTriangleFlags.empty() &&
        state.hiddenTriangleFlags.size() == session.rawMesh->triangleCount()) {
        session.hiddenTriangleFlags = state.hiddenTriangleFlags;
        session.hiddenIslandCount = state.hiddenIslandCount;
        session.hiddenTriangleCount = state.hiddenTriangleCount;
    }
    session.notifyDisplayChanged();

    if (m_deps.viewportHud) {
        m_deps.viewportHud->setCropBoxEnabled(session.cropActive);
        if (!state.liveSectionActive) {
            m_deps.viewportHud->setLiveSliceEnabled(false);
            m_deps.viewportHud->setAutoClipEnabled(false);
        }
    }

    if (sliceImmediately && session.bvh && !session.bvh->empty() &&
        session.transform.isValid() && m_deps.partDocument) {
        TubeCAD::Model::StlExtrudeTarget target{session.rawMesh, session.bvh, session.transform, {}, nullptr};
        if (session.cropActive && session.cropBox.valid) target.cropBox = session.cropBox;
        if (!session.hiddenTriangleFlags.empty()) {
            target.hiddenFlags = std::make_shared<const std::vector<uint8_t>>(session.hiddenTriangleFlags);
        }
        m_deps.partDocument->rebindUpToStlTargets(target);
    }

    if (state.liveSectionActive) {
        if (sliceImmediately && session.bvh && !session.bvh->empty()) {
            TubeCAD::App::sliceScanSessionWithPlane(
                session, state.liveSectionOrigin, state.liveSectionNormal, state.liveSectionAutoClip);
        } else {
            m_pendingLiveSectionState = state;
        }
    }
#else
    Q_UNUSED(state);
    Q_UNUSED(sliceImmediately);
#endif
}

void ProjectSessionStateBridge::onStlLoadComplete(const QString& loadedFilePath)
{
    if (!m_pendingAsyncScanState.has_value()) return;
    if (!scanPathsMatch(m_pendingAsyncScanPath, loadedFilePath)) return;
    const auto state = std::move(*m_pendingAsyncScanState);
    m_pendingAsyncScanPath.clear();
    m_pendingAsyncScanState.reset();
    applyScanStateToSession(state, false);
}

void ProjectSessionStateBridge::notifyScanBvhReady()
{
#if defined(TUBECAD_HAS_FUSION_SHELL)
    if (!m_pendingLiveSectionState.has_value()) return;
    const auto state = std::move(*m_pendingLiveSectionState);
    m_pendingLiveSectionState.reset();
    if (!m_deps.scanSession) return;
    auto& session = *m_deps.scanSession;
    if (session.hasRawMesh() && session.bvh && !session.bvh->empty()) {
        TubeCAD::App::sliceScanSessionWithPlane(
            session, state.liveSectionOrigin, state.liveSectionNormal, state.liveSectionAutoClip);
    }
#endif
}

#endif
