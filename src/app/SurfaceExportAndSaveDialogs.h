// src/app/SurfaceExportAndSaveDialogs.h
// Layer 4 INS-SF-04/F06..F07 Dialogs:
//  - SurfaceExportStepDialog (Q3: WARN_STEP_CONTAINS_SURFACE_SHELL banner + Solid-only checkbox + per-panelUid option)
//  - SurfaceSaveOptionsDialog (Q2: .tcproj v3 "Embed cachedBrepZ (fast reload < 0.5 s)" checkbox, default ON)
#pragma once

#include <QDialog>
#include <QString>

class QCheckBox;
class QLabel;
class QPushButton;

namespace TubeCAD::Model {
class PartDocument;
}

namespace TubeCAD::AppShell {

class SurfaceExportStepDialog final : public QDialog {
    Q_OBJECT

public:
    explicit SurfaceExportStepDialog(const TubeCAD::Model::PartDocument& doc,
                                     bool darkSky = false,
                                     QWidget* parent = nullptr);

    void setSolidOnly(bool solidOnly);
    bool isSolidOnly() const;

    void setSplitByPanelUid(bool split);
    bool splitByPanelUid() const;

    bool isShellWarningVisible() const;
    bool canExportCurrentSelection() const;

    int activeSolidCount() const noexcept { return m_solidCount; }
    int activeShellCount() const noexcept { return m_shellCount; }
    int activePanelCount() const noexcept { return m_panelCount; }

private:
    void syncWarningState();
    void applyThemeStyle(bool darkSky);

    int m_solidCount = 0;
    int m_shellCount = 0;
    int m_panelCount = 0;

    QLabel* m_summaryLabel = nullptr;
    QLabel* m_shellWarningBanner = nullptr;
    QLabel* m_blockErrorBanner = nullptr;
    QCheckBox* m_solidOnlyCheck = nullptr;
    QCheckBox* m_splitPanelsCheck = nullptr;
    QPushButton* m_exportBtn = nullptr;
};

class SurfaceSaveOptionsDialog final : public QDialog {
    Q_OBJECT

public:
    explicit SurfaceSaveOptionsDialog(bool embedBrepDefault = true,
                                      bool darkSky = false,
                                      QWidget* parent = nullptr);

    void setEmbedCachedBrepZ(bool enabled);
    bool embedCachedBrepZ() const;

private:
    void applyThemeStyle(bool darkSky);

    QCheckBox* m_embedCacheCheck = nullptr;
};

} // namespace TubeCAD::AppShell
