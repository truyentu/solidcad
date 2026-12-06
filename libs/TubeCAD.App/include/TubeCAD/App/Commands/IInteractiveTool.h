// libs/TubeCAD.App/include/TubeCAD/App/Commands/IInteractiveTool.h
#pragma once

#include <TubeCAD/App/Commands/CommandDescriptor.h>
#include <TubeCAD/App/Commands/PropertySchema.h>

#include <QString>
#include <QUndoCommand>

#include <cstdint>
#include <functional>
#include <memory>
#include <variant>
#include <vector>

namespace TubeCAD::App {

struct PickHit {
    uint32_t categoryMask = 0;
    int entityId = -1;
    int subEntityIndex = -1;
    double worldX = 0.0;
    double worldY = 0.0;
    double worldZ = 0.0;
    QString label;
};

using PropertyValue = std::variant<
    bool,
    int,
    double,
    QString,
    std::vector<PickHit>
>;

struct ToolContext {
    std::function<void(const QString&)> setPromptText;
    std::function<void(uint32_t)> setSelectionMask;
    std::function<void(const ValidationSummary&)> setValidationSummary;
    std::function<void(int)> setActivePickSlot;
    std::function<void()> requestViewportRefresh;
};

class IInteractiveTool {
public:
    virtual ~IInteractiveTool() = default;

    virtual CommandDescriptor descriptor() const = 0;
    virtual PropertySchema propertySchema() const = 0;

    virtual void onActivate(ToolContext& ctx) = 0;
    virtual void onEntityPicked(const PickHit& hit) = 0;
    virtual void onPropertyChanged(const QString& key, const PropertyValue& value) = 0;
    virtual ValidationSummary validate() const = 0;
    virtual bool isReadyToPreview() const = 0;
    virtual std::unique_ptr<QUndoCommand> commit() = 0;
    virtual void onCancel() = 0;

    virtual bool continuousRepeat() const { return false; }
};

using ToolFactory = std::function<std::unique_ptr<IInteractiveTool>()>;

} // namespace TubeCAD::App
