// libs/TubeCAD.App/tools/tube/MirrorTubeTool.h
#pragma once

#include "TubeToolSession.h"

#include <TubeCAD/App/Commands/IInteractiveTool.h>
#include <TubeCAD/Geometry/Math/Plane.h>
#include <TubeCAD/TubeCore/CornerGussetAndTabSlot.h>

#include <QString>
#include <QStringList>

#include <memory>
#include <utility>
#include <vector>

namespace TubeCAD::App {

class MirrorTubeTool : public IInteractiveTool, public ITubeToolMetrics {
public:
    explicit MirrorTubeTool(std::shared_ptr<TubeToolSession> session);
    ~MirrorTubeTool() override = default;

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
    std::vector<std::pair<QString, PropertyValue>> syncedCardProperties() const override;
    void refreshFromAssembly() override;

private:
    void refreshMemberChoices();
    int memberIndexForId(int id) const;
    Geometry::Plane buildMirrorPlane() const;

    std::shared_ptr<TubeToolSession> m_session;
    ToolContext m_ctx;

    std::vector<int> m_memberIds;
    QStringList m_memberLabels;

    int m_sourceMemberId = -1;
    int m_planeIndex = 0;
    double m_planeOffsetMm = 0.0;
    bool m_offsetValid = true;
    QString m_lastError;
};

} // namespace TubeCAD::App
