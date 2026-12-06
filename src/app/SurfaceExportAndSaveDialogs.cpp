// src/app/SurfaceExportAndSaveDialogs.cpp
#include "SurfaceExportAndSaveDialogs.h"

#include <TubeCAD/Model/Documents/BodyRegistry.h>
#include <TubeCAD/Model/Documents/PartDocument.h>

#include <QCheckBox>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QVBoxLayout>

namespace TubeCAD::AppShell {

SurfaceExportStepDialog::SurfaceExportStepDialog(const TubeCAD::Model::PartDocument& doc,
                                                 bool darkSky,
                                                 QWidget* parent)
    : QDialog(parent)
{
    setObjectName(QStringLiteral("SurfaceExportStepDialog"));
    setWindowTitle(tr("Export Part STEP (AP214 / Q3 Surface Policy)"));
    setMinimumWidth(460);

    for (const auto& body : doc.bodyRegistry().activeBodies()) {
        if (body.kind == TubeCAD::Model::BodyKind::SurfaceShell) {
            ++m_shellCount;
        } else {
            ++m_solidCount;
        }
        if (body.panelUid > 0) {
            ++m_panelCount;
        }
    }

    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(16, 14, 16, 14);
    root->setSpacing(10);

    auto* title = new QLabel(tr("Export Active 3D Bodies to STEP (mm)"), this);
    title->setStyleSheet(QStringLiteral("font-size: 13px; font-weight: 700;"));
    root->addWidget(title);

    m_summaryLabel = new QLabel(
        tr("Active Solids: %1  |  Open Surface Shells: %2  |  Split Panels: %3")
            .arg(m_solidCount).arg(m_shellCount).arg(m_panelCount),
        this);
    m_summaryLabel->setObjectName(QStringLiteral("StepExportSummaryLabel"));
    root->addWidget(m_summaryLabel);

    m_shellWarningBanner = new QLabel(
        tr("WARN_STEP_CONTAINS_SURFACE_SHELL: Export includes %1 open Surface Shell(s). "
           "Ensure downstream CAD/CAM supports open NURBS shells, or check Solid-only.")
            .arg(m_shellCount),
        this);
    m_shellWarningBanner->setObjectName(QStringLiteral("StepShellWarningBanner"));
    m_shellWarningBanner->setWordWrap(true);
    root->addWidget(m_shellWarningBanner);

    m_blockErrorBanner = new QLabel(
        tr("ERR_STEP_SHELL_BLOCKED_SOLID_ONLY: Document has only open Surface Shell(s). "
           "Apply Diagnostic Thicken to create a Solid, or uncheck Solid-only to export shells."),
        this);
    m_blockErrorBanner->setObjectName(QStringLiteral("StepSolidOnlyBlockBanner"));
    m_blockErrorBanner->setWordWrap(true);
    root->addWidget(m_blockErrorBanner);

    m_solidOnlyCheck = new QCheckBox(
        tr("Solid-only (Recommended for CNC/Mold — blocks open Surface Shells)"), this);
    m_solidOnlyCheck->setObjectName(QStringLiteral("StepSolidOnlyCheck"));
    m_solidOnlyCheck->setChecked(true);
    connect(m_solidOnlyCheck, &QCheckBox::toggled, this, &SurfaceExportStepDialog::syncWarningState);
    root->addWidget(m_solidOnlyCheck);

    m_splitPanelsCheck = new QCheckBox(
        tr("Split Export by panelUid (write 1 STEP file per panel, %1 panels detected)").arg(m_panelCount),
        this);
    m_splitPanelsCheck->setObjectName(QStringLiteral("StepSplitPanelsCheck"));
    m_splitPanelsCheck->setChecked(false);
    m_splitPanelsCheck->setVisible(m_panelCount >= 2);
    root->addWidget(m_splitPanelsCheck);

    auto* btnRow = new QHBoxLayout();
    btnRow->addStretch(1);
    auto* cancelBtn = new QPushButton(tr("Cancel"), this);
    connect(cancelBtn, &QPushButton::clicked, this, &QDialog::reject);
    m_exportBtn = new QPushButton(tr("Continue Export STEP"), this);
    m_exportBtn->setObjectName(QStringLiteral("StepExportAcceptBtn"));
    m_exportBtn->setDefault(true);
    connect(m_exportBtn, &QPushButton::clicked, this, &QDialog::accept);
    btnRow->addWidget(cancelBtn);
    btnRow->addWidget(m_exportBtn);
    root->addLayout(btnRow);

    applyThemeStyle(darkSky);
    syncWarningState();
}

void SurfaceExportStepDialog::setSolidOnly(bool solidOnly)
{
    if (m_solidOnlyCheck) {
        m_solidOnlyCheck->setChecked(solidOnly);
    }
    syncWarningState();
}

bool SurfaceExportStepDialog::isSolidOnly() const
{
    return m_solidOnlyCheck ? m_solidOnlyCheck->isChecked() : true;
}

void SurfaceExportStepDialog::setSplitByPanelUid(bool split)
{
    if (m_splitPanelsCheck) {
        m_splitPanelsCheck->setChecked(split);
    }
}

bool SurfaceExportStepDialog::splitByPanelUid() const
{
    return m_splitPanelsCheck && m_splitPanelsCheck->isVisible() && m_splitPanelsCheck->isChecked();
}

bool SurfaceExportStepDialog::isShellWarningVisible() const
{
    return m_shellWarningBanner && !m_shellWarningBanner->isHidden();
}

bool SurfaceExportStepDialog::canExportCurrentSelection() const
{
    if (isSolidOnly()) {
        return m_solidCount > 0;
    }
    return (m_solidCount + m_shellCount) > 0;
}

void SurfaceExportStepDialog::syncWarningState()
{
    const bool solidOnly = isSolidOnly();
    const bool showShellWarn = (m_shellCount > 0 && !solidOnly);
    const bool showBlockErr = (solidOnly && m_solidCount == 0 && m_shellCount > 0);
    if (m_shellWarningBanner) m_shellWarningBanner->setVisible(showShellWarn);
    if (m_blockErrorBanner) m_blockErrorBanner->setVisible(showBlockErr);
    if (m_exportBtn) m_exportBtn->setEnabled(canExportCurrentSelection());
    adjustSize();
}

void SurfaceExportStepDialog::applyThemeStyle(bool darkSky)
{
    if (darkSky) {
        setStyleSheet(QStringLiteral(
            "QDialog { background: #1E242E; color: #E2E8F0; }"
            "QLabel, QCheckBox { color: #E2E8F0; background: transparent; }"
            "QLabel#StepShellWarningBanner { background: #451A03; color: #FCD34D; border: 1px solid #D97706; border-radius: 6px; padding: 8px 10px; font-size: 11px; font-weight: 600; }"
            "QLabel#StepSolidOnlyBlockBanner { background: #450A0A; color: #FCA5A5; border: 1px solid #EF4444; border-radius: 6px; padding: 8px 10px; font-size: 11px; font-weight: 600; }"
            "QPushButton { background: #2D3748; color: #F8FAFC; border: 1px solid #4A5568; border-radius: 5px; padding: 6px 12px; }"
            "QPushButton#StepExportAcceptBtn { background: #2563EB; color: #FFFFFF; border-color: #3B82F6; font-weight: 600; }"
            "QPushButton#StepExportAcceptBtn:disabled, QPushButton:disabled { background: #1F2937; color: #64748B; border-color: #334155; }"));
    } else {
        setStyleSheet(QStringLiteral(
            "QDialog { background: #F8FAFC; color: #0F172A; }"
            "QLabel, QCheckBox { color: #0F172A; background: transparent; }"
            "QLabel#StepShellWarningBanner { background: #FEF3C7; color: #92400E; border: 1px solid #F59E0B; border-radius: 6px; padding: 8px 10px; font-size: 11px; font-weight: 600; }"
            "QLabel#StepSolidOnlyBlockBanner { background: #FEE2E2; color: #991B1B; border: 1px solid #DC2626; border-radius: 6px; padding: 8px 10px; font-size: 11px; font-weight: 600; }"
            "QPushButton { background: #FFFFFF; color: #0F172A; border: 1px solid #CBD5E1; border-radius: 5px; padding: 6px 12px; }"
            "QPushButton#StepExportAcceptBtn { background: #2563EB; color: #FFFFFF; border-color: #1D4ED8; font-weight: 600; }"
            "QPushButton#StepExportAcceptBtn:disabled, QPushButton:disabled { background: #E2E8F0; color: #94A3B8; border-color: #CBD5E1; }"));
    }
}

// ============================================================================
// SurfaceSaveOptionsDialog (Q2: Embed cachedBrepZ default ON)
// ============================================================================

SurfaceSaveOptionsDialog::SurfaceSaveOptionsDialog(bool embedBrepDefault,
                                                   bool darkSky,
                                                   QWidget* parent)
    : QDialog(parent)
{
    setObjectName(QStringLiteral("SurfaceSaveOptionsDialog"));
    setWindowTitle(tr("Save .tcproj v3 Options (Sub-D Cache)"));
    setMinimumWidth(420);

    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(16, 14, 16, 14);
    root->setSpacing(10);

    auto* title = new QLabel(tr(".tcproj v3 Surface / Sub-D Storage Policy (Q2)"), this);
    title->setStyleSheet(QStringLiteral("font-size: 13px; font-weight: 700;"));
    root->addWidget(title);

    m_embedCacheCheck = new QCheckBox(tr("Embed cachedBrepZ (fast reload < 0.5 s)"), this);
    m_embedCacheCheck->setObjectName(QStringLiteral("EmbedCachedBrepZCheck"));
    m_embedCacheCheck->setChecked(embedBrepDefault);
    root->addWidget(m_embedCacheCheck);

    auto* hint = new QLabel(
        tr("When ON (default), verified zlib+base64 B-Rep + FaceProvenanceMap are stored alongside "
           "the authoritative Sub-D cage and checked via SHA-256 on reopen. Uncheck for minimal file size."),
        this);
    hint->setObjectName(QStringLiteral("SaveOptionsHintLabel"));
    hint->setWordWrap(true);
    root->addWidget(hint);

    auto* btnRow = new QHBoxLayout();
    btnRow->addStretch(1);
    auto* cancelBtn = new QPushButton(tr("Cancel"), this);
    connect(cancelBtn, &QPushButton::clicked, this, &QDialog::reject);
    auto* saveBtn = new QPushButton(tr("Save Project"), this);
    saveBtn->setObjectName(QStringLiteral("SaveOptionsAcceptBtn"));
    saveBtn->setDefault(true);
    connect(saveBtn, &QPushButton::clicked, this, &QDialog::accept);
    btnRow->addWidget(cancelBtn);
    btnRow->addWidget(saveBtn);
    root->addLayout(btnRow);

    applyThemeStyle(darkSky);
}

void SurfaceSaveOptionsDialog::setEmbedCachedBrepZ(bool enabled)
{
    if (m_embedCacheCheck) m_embedCacheCheck->setChecked(enabled);
}

bool SurfaceSaveOptionsDialog::embedCachedBrepZ() const
{
    return m_embedCacheCheck ? m_embedCacheCheck->isChecked() : true;
}

void SurfaceSaveOptionsDialog::applyThemeStyle(bool darkSky)
{
    if (darkSky) {
        setStyleSheet(QStringLiteral(
            "QDialog { background: #1E242E; color: #E2E8F0; }"
            "QLabel, QCheckBox { color: #E2E8F0; background: transparent; }"
            "QLabel#SaveOptionsHintLabel { font-size: 11px; color: #94A3B8; }"
            "QPushButton { background: #2D3748; color: #F8FAFC; border: 1px solid #4A5568; border-radius: 5px; padding: 6px 12px; }"
            "QPushButton#SaveOptionsAcceptBtn { background: #2563EB; color: #FFFFFF; border-color: #3B82F6; font-weight: 600; }"));
    } else {
        setStyleSheet(QStringLiteral(
            "QDialog { background: #F8FAFC; color: #0F172A; }"
            "QLabel, QCheckBox { color: #0F172A; background: transparent; }"
            "QLabel#SaveOptionsHintLabel { font-size: 11px; color: #64748B; }"
            "QPushButton { background: #FFFFFF; color: #0F172A; border: 1px solid #CBD5E1; border-radius: 5px; padding: 6px 12px; }"
            "QPushButton#SaveOptionsAcceptBtn { background: #2563EB; color: #FFFFFF; border-color: #1D4ED8; font-weight: 600; }"));
    }
}

} // namespace TubeCAD::AppShell
