// libs/TubeCAD.App/tools/tube/AutoNotchAllTool.h
#pragma once

#include "TubeToolSession.h"

#include <TubeCAD/App/Commands/IInteractiveTool.h>
#include <TubeCAD/TubeCore/AutoNotchSolver.h>
#include <TubeCAD/TubeCore/TubeNotchEngine.h>

#include <QString>

#include <memory>

namespace TubeCAD::App {

class AutoNotchAllTool : public IInteractiveTool, public ITubeToolMetrics {
public:
    explicit AutoNotchAllTool(std::shared_ptr<TubeToolSession> session);
    ~AutoNotchAllTool() override = default;

    CommandDescriptor descriptor() const override;
    PropertySchema propertySchema() const override;

    void onActivate(ToolContext& ctx) override;
    void onEntityPicked(const PickHit& hit) override;
    void onPropertyChanged(const QString& key, const PropertyValue& value) override;
    ValidationSummary validate() const override;
    bool isReadyToPreview() const override;
    std::unique_ptr<QUndoCommand> commit() override;
    void onCancel() override;

    QString liveMetricText() const override;
    DiagnosticSeverity liveMetricSeverity() const override;
    void refreshFromAssembly() override;

private:
    void scanJunctionPreview();

    std::shared_ptr<TubeToolSession> m_session;
    ToolContext m_ctx;

    TubeCore::LaserWallMode m_wallMode = TubeCore::LaserWallMode::InnerDiameter;
    double m_weldGapMm = 0.0;
    bool m_weldGapValid = true;

    int m_tubeCount = 0;
    int m_detectedJunctions = 0;
    QString m_lastError;
};

} // namespace TubeCAD::App
