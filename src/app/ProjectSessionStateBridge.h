/**
 * @file ProjectSessionStateBridge.h
 * @brief Captures, validates, and restores TubeFrameAssembly & ScanSessionState/Datums across .tcproj I/O
 */

#pragma once

#include <QObject>
#include <QPointer>
#include <QString>

#include <functional>
#include <memory>
#include <optional>
#include <vector>

class DatumPointOverlay;
class RollCageProject;
class StlLoader;

namespace TubeCAD::UI {
class ViewportHudOverlay;
}

#ifdef TUBECAD_NEW_MODEL
#include <TubeCAD/Model/Persistence/ProjectSerializerV2.h>
#include <TubeCAD/TubeCore/TubeFrameModel.h>
#if defined(TUBECAD_HAS_FUSION_SHELL)
#include <scan/ScanToolState.h>
#include <tube/TubeToolSession.h>
#endif
#endif

class ProjectSessionStateBridge : public QObject
{
    Q_OBJECT

public:
    struct Deps {
        QPointer<TubeCAD::Model::PartDocument> partDocument;
        QPointer<StlLoader> stlLoader;
        QPointer<RollCageProject> rollCageProject;
        QPointer<DatumPointOverlay> datumPointOverlay;
        QPointer<TubeCAD::UI::ViewportHudOverlay> viewportHud;
#if defined(TUBECAD_NEW_MODEL) && defined(TUBECAD_HAS_FUSION_SHELL)
        std::shared_ptr<TubeCAD::App::ScanSessionState> scanSession;
        std::shared_ptr<TubeCAD::App::TubeToolSession> tubeSession;
        std::function<std::vector<int>()> hiddenTubeIdsProvider;
        std::function<void(TubeCAD::TubeCore::TubeFrameAssembly, const std::vector<int>&)> restoreTubeAssemblyCallback;
        std::function<void()> appendDatumsToBrowserCallback;
#endif
    };

    explicit ProjectSessionStateBridge(Deps deps, QObject* parent = nullptr);
    ~ProjectSessionStateBridge() override = default;

#ifdef TUBECAD_NEW_MODEL
    void captureIntoMetadata(TubeCAD::Model::ProjectMetadataV2& meta) const;
    bool stageExtraMetadataForLoad(const TubeCAD::Model::ProjectMetadataV2& meta, QString* errorOut);
    void applyCommittedMetadata(const TubeCAD::Model::ProjectMetadataV2& meta,
                                bool asyncScanDispatched,
                                bool hasLegacyRollCageSidecar);
    void cancelPendingAsyncScanRestore();

public slots:
    void notifyScanBvhReady();
#endif

private:
#ifdef TUBECAD_NEW_MODEL
    void applyScanStateToSession(const TubeCAD::Model::ProjectScanStateV2& state, bool sliceImmediately);
    void onStlLoadComplete(const QString& loadedFilePath);

    Deps m_deps;
    TubeCAD::TubeCore::TubeFrameAssembly m_stagedTubeAssembly;
    std::vector<int> m_stagedHiddenTubeIds;
    QString m_pendingAsyncScanPath;
    std::optional<TubeCAD::Model::ProjectScanStateV2> m_pendingAsyncScanState;
    std::optional<TubeCAD::Model::ProjectScanStateV2> m_pendingLiveSectionState;
#else
    Deps m_deps;
#endif
};
