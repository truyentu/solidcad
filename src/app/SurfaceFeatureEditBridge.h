// src/app/SurfaceFeatureEditBridge.h
// Bridges ParametricHistoryController double-click / RMB edit for SubDSurfaceFeature (rollback k-1 -> SubDEditMode -> restore)
// and RMB "Re-attach Reference..." for WARN_MISSING_TOPOREF downstream features (INS-SF-01/F02 & INS-SF-04/F06).
#pragma once

#include <QObject>
#include <QPointer>
#include <QString>

class ParametricHistoryController;

namespace TubeCAD::Model { class PartDocument; }

namespace TubeCAD::AppShell {

class SurfaceSubDController;

class SurfaceFeatureEditBridge : public QObject {
    Q_OBJECT
public:
    explicit SurfaceFeatureEditBridge(
        TubeCAD::Model::PartDocument* partDoc,
        ParametricHistoryController* historyCtrl,
        SurfaceSubDController* surfaceCtrl,
        QObject* parent = nullptr);
    ~SurfaceFeatureEditBridge() override = default;

    // Returns true if featureId is a SubDSurfaceFeature and edit session was opened.
    bool handleEditFeatureIfSurface(int featureId);

    // Returns true if featureId has missing TopoRef warning needing Re-attach Reference.
    bool hasMissingTopoRef(int featureId) const;

    // Re-attaches broken downstream feature reference onto an active Sub-D/Solid face & recomputes.
    bool reattachMissingReference(int featureId);

signals:
    void statusMessage(const QString& message);

private:
    void restoreRollbackAfterEdit();

    QPointer<TubeCAD::Model::PartDocument> m_partDoc;
    QPointer<ParametricHistoryController> m_historyCtrl;
    QPointer<SurfaceSubDController> m_surfaceCtrl;
    bool m_hasSavedRollback = false;
    int m_savedRollbackIndex = -1;
};

} // namespace TubeCAD::AppShell
