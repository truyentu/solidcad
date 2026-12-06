// libs/TubeCAD.App/tools/sheetmetal/SheetToolSession.cpp
#include "SheetToolSession.h"

#include <TubeCAD/SheetMetalCore/BaseFlangeBuilder.h>
#include <TubeCAD/SheetMetalCore/SheetMetalCodec.h>

#include <algorithm>
#include <cmath>

namespace TubeCAD::App {

namespace {

class SheetAssemblySnapshotCommand final : public QUndoCommand {
public:
    SheetAssemblySnapshotCommand(SheetToolSession* session,
                                 QJsonObject beforeJson,
                                 QJsonObject afterJson,
                                 const QString& text)
        : QUndoCommand(text)
        , m_session(session)
        , m_before(std::move(beforeJson))
        , m_after(std::move(afterJson))
    {
    }

    void undo() override { applyJson(m_before); }
    void redo() override { applyJson(m_after); }

private:
    void applyJson(const QJsonObject& json)
    {
        if (!m_session) return;
        SheetMetalCore::SheetMetalAssembly restored;
        QString err;
        if (!SheetMetalCore::SheetMetalCodec::deserializeAssembly(json, restored, &err)) {
            return;
        }
        m_session->assembly = std::move(restored);
        if (!m_session->assembly.parts().empty()) {
            if (!m_session->assembly.findPartById(m_session->activePartId)) {
                m_session->activePartId = m_session->assembly.parts().back().id;
            }
        } else {
            m_session->activePartId = -1;
        }
        m_session->refreshMetricsAndDfm();
        m_session->notifyAssemblyChanged();
    }

    SheetToolSession* m_session = nullptr;
    QJsonObject m_before;
    QJsonObject m_after;
};

} // namespace

SheetMetalCore::SheetMetalPart* SheetToolSession::activePart()
{
    if (auto* p = assembly.findPartById(activePartId)) return p;
    if (!assembly.parts().empty()) {
        activePartId = assembly.parts().back().id;
        return assembly.findPartById(activePartId);
    }
    return nullptr;
}

const SheetMetalCore::SheetMetalPart* SheetToolSession::activePart() const
{
    if (const auto* p = assembly.findPartById(activePartId)) return p;
    if (!assembly.parts().empty()) return &assembly.parts().back();
    return nullptr;
}

int SheetToolSession::createPart(const QString& name, const SheetMetalCore::ShopRuleSpec& rule)
{
    SheetMetalCore::SheetMetalPart p;
    p.id = assembly.allocatePartId();
    p.name = name;
    p.activeRule = rule;
    assembly.addPart(std::move(p));
    activePartId = assembly.parts().back().id;
    return activePartId;
}

int SheetToolSession::recordPartOp(SheetMetalCore::SheetMetalPart& part,
                                   SheetMetalCore::SheetOpKind kind,
                                   const QString& name,
                                   const std::optional<SheetMetalCore::BaseFlangeSpec>& base)
{
    SheetMetalCore::SheetOpRecord rec;
    rec.id = assembly.allocateOpId();
    rec.kind = kind;
    rec.name = name;
    rec.baseFlange = base;
    part.operations.push_back(std::move(rec));
    return part.operations.back().id;
}

void SheetToolSession::refreshMetricsAndDfm()
{
    lastFlatPattern = {};
    lastDfmReport = {};
    const auto* part = activePart();
    if (!part) return;
    lastFlatPattern = SheetMetalCore::FlatPatternEngine::computeFlatPattern(*part);
    lastDfmReport = SheetMetalCore::PressBrakeDfmEngine::analyze(*part, &lastFlatPattern);
}

void SheetToolSession::notifyAssemblyChanged()
{
    if (onAssemblyChanged) onAssemblyChanged();
}

QStringList SheetToolSession::rulePresetLabels() const
{
    QStringList labels;
    for (const auto& r : assembly.ruleCatalog().rules()) {
        labels.push_back(r.name.isEmpty() ? r.id : r.name);
    }
    if (labels.isEmpty()) labels.push_back(QStringLiteral("SS400 2.0mm V16"));
    return labels;
}

QString SheetToolSession::ruleIdAt(int index) const
{
    const auto& rules = assembly.ruleCatalog().rules();
    if (rules.empty()) return QStringLiteral("SS400-2.0-V16");
    const int clamped = std::clamp(index, 0, static_cast<int>(rules.size()) - 1);
    return rules[static_cast<std::size_t>(clamped)].id;
}

int SheetToolSession::activeRuleIndex() const
{
    const QString activeId = assembly.ruleCatalog().activeRuleId();
    const auto& rules = assembly.ruleCatalog().rules();
    for (std::size_t i = 0; i < rules.size(); ++i) {
        if (rules[i].id == activeId) return static_cast<int>(i);
    }
    return 0;
}

QStringList SheetToolSession::flangeChoiceLabels(const SheetMetalCore::SheetMetalPart* part) const
{
    QStringList out;
    if (!part) return out;
    for (const auto& fl : part->flangeTree) {
        out.push_back(QStringLiteral("Flange #%1 (%2)").arg(fl.id).arg(fl.parentId < 0 ? QStringLiteral("Base") : QStringLiteral("Bent")));
    }
    if (out.isEmpty()) out.push_back(QStringLiteral("Base Flange #0"));
    return out;
}

int SheetToolSession::flangeIdFromChoice(const SheetMetalCore::SheetMetalPart* part, int choiceIdx) const
{
    if (!part || part->flangeTree.empty()) return 0;
    const int idx = std::clamp(choiceIdx, 0, static_cast<int>(part->flangeTree.size()) - 1);
    return part->flangeTree[static_cast<std::size_t>(idx)].id;
}

std::unique_ptr<QUndoCommand> SheetToolSession::makeSnapshotUndoCommand(
    const QString& label,
    const QJsonObject& beforeJson,
    const QJsonObject& afterJson)
{
    return std::make_unique<SheetAssemblySnapshotCommand>(this, beforeJson, afterJson, label);
}

double SheetToolSession::parseNumeric(const PropertyValue& value, const QString& unit, bool& ok)
{
    ok = false;
    if (const auto* d = std::get_if<double>(&value)) {
        ok = std::isfinite(*d);
        return ok ? *d : 0.0;
    }
    if (const auto* i = std::get_if<int>(&value)) {
        ok = true;
        return static_cast<double>(*i);
    }
    if (const auto* s = std::get_if<QString>(&value)) {
        if (const auto parsed = NumericExprParser::evaluateInUnit(*s, unit)) {
            ok = std::isfinite(*parsed);
            return ok ? *parsed : 0.0;
        }
        bool rawOk = false;
        const double v = s->trimmed().toDouble(&rawOk);
        ok = rawOk && std::isfinite(v);
        return ok ? v : 0.0;
    }
    return 0.0;
}

int SheetToolSession::parseChoiceIndex(const PropertyValue& value, const QStringList& options)
{
    if (const auto* i = std::get_if<int>(&value)) {
        return options.isEmpty() ? *i : std::clamp(*i, 0, static_cast<int>(options.size()) - 1);
    }
    if (const auto* s = std::get_if<QString>(&value)) {
        const int idx = options.indexOf(*s);
        if (idx >= 0) return idx;
    }
    return 0;
}

bool SheetToolSession::parseBool(const PropertyValue& value, bool fallback) noexcept
{
    if (const auto* b = std::get_if<bool>(&value)) return *b;
    if (const auto* i = std::get_if<int>(&value)) return (*i) != 0;
    return fallback;
}

} // namespace TubeCAD::App
