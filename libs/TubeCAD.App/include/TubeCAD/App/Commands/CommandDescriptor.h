// libs/TubeCAD.App/include/TubeCAD/App/Commands/CommandDescriptor.h
#pragma once

#include <QMetaType>
#include <QString>

#include <algorithm>
#include <utility>
#include <vector>

namespace TubeCAD::App {

enum class WorkflowTab {
    ScanPrep,
    DatumSTL,
    Sketch2D,
    Solid3D,
    TubeFrame,
    InspectExport,
    ViewportHud
};

enum class WorkspaceMode {
    Design,
    FabricateCAM
};

enum class DiagnosticSeverity {
    Info,
    Warning,
    Error
};

struct FeatureDiagnostic {
    DiagnosticSeverity severity = DiagnosticSeverity::Info;
    QString code;
    QString message;
};

struct ValidationSummary {
    bool valid = true;
    std::vector<FeatureDiagnostic> diagnostics;

    bool hasErrors() const {
        return std::any_of(diagnostics.begin(), diagnostics.end(),
            [](const FeatureDiagnostic& diag) {
                return diag.severity == DiagnosticSeverity::Error;
            });
    }

    bool hasWarnings() const {
        return std::any_of(diagnostics.begin(), diagnostics.end(),
            [](const FeatureDiagnostic& diag) {
                return diag.severity == DiagnosticSeverity::Warning;
            });
    }

    void addDiagnostic(DiagnosticSeverity severity, QString code, QString message) {
        if (severity == DiagnosticSeverity::Error) {
            valid = false;
        }
        diagnostics.push_back(FeatureDiagnostic{
            severity,
            std::move(code),
            std::move(message)
        });
    }

    static ValidationSummary ok() {
        return ValidationSummary{};
    }

    static ValidationSummary error(QString code, QString message) {
        ValidationSummary summary;
        summary.addDiagnostic(DiagnosticSeverity::Error, std::move(code), std::move(message));
        return summary;
    }
};

struct CommandDescriptor {
    QString id;
    QString label;
    WorkflowTab tab = WorkflowTab::Solid3D;
    QString ribbonGroup;
    QString iconPath;
    QString shortcut;
    QString tooltip;
    bool requiresSketchMode = false;
};

} // namespace TubeCAD::App

Q_DECLARE_METATYPE(TubeCAD::App::WorkflowTab)
Q_DECLARE_METATYPE(TubeCAD::App::WorkspaceMode)
Q_DECLARE_METATYPE(TubeCAD::App::DiagnosticSeverity)
Q_DECLARE_METATYPE(TubeCAD::App::FeatureDiagnostic)
Q_DECLARE_METATYPE(TubeCAD::App::ValidationSummary)
Q_DECLARE_METATYPE(TubeCAD::App::CommandDescriptor)
