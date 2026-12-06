// libs/TubeCAD.App/tools/sketch/SketchOffset2DTool.cpp
// SOLIDWORKS x Onshape 2D Offset Entities tool (direct chain pick, bi-directional, cap ends, progressive disclosure).
#include "SketchOffset2DTool.h"

#include <TubeCAD/Model/Sketch/ISketchEntity.h>
#include <TubeCAD/Model/Sketch/Sketch.h>

#include <algorithm>
#include <cmath>
#include <variant>

namespace TubeCAD::App {

namespace {

int parseCapEndsValue(const PropertyValue& val, int fallback)
{
    if (const auto* i = std::get_if<int>(&val)) return std::clamp(*i, 0, 2);
    if (const auto* d = std::get_if<double>(&val)) return std::clamp(static_cast<int>(std::llround(*d)), 0, 2);
    if (const auto* s = std::get_if<QString>(&val)) {
        const QString t = s->trimmed().toLower();
        if (t == QLatin1String("arcs") || t == QLatin1String("arc") || t == QLatin1String("1")) return 1;
        if (t == QLatin1String("lines") || t == QLatin1String("line") || t == QLatin1String("2")) return 2;
        if (t == QLatin1String("none") || t == QLatin1String("0")) return 0;
    }
    return fallback;
}

} // namespace

SketchOffsetTool::SketchOffsetTool(std::shared_ptr<SketchToolState> state)
    : SketchFabToolBase(std::move(state)) {}

CommandDescriptor SketchOffsetTool::descriptor() const
{
    CommandDescriptor d;
    d.id = QStringLiteral("sketch.offset");
    d.label = QStringLiteral("Offset 2D");
    d.tab = WorkflowTab::Sketch2D;
    d.ribbonGroup = QStringLiteral("Modify");
    d.iconPath = QStringLiteral("sk_offset");
    d.tooltip = QStringLiteral("Offset open chains, single curves, or closed loops with live yellow preview and Cap Ends");
    d.requiresSketchMode = true;
    return d;
}

PropertySchema SketchOffsetTool::propertySchema() const
{
    PropertySchema s;
    s.addField(PickSlotField{
        QStringLiteral("chain"),
        QStringLiteral("Curve / Chain"),
        1u, 1, 1, false
    });
    s.addField(NumericExprField{
        QStringLiteral("offset"),
        QStringLiteral("Offset Distance"),
        QStringLiteral("mm"),
        0.05, 500.0, 1.0, m_distanceMm
    });
    s.addField(CheckboxField{QStringLiteral("select_chain"), QStringLiteral("Select Chain"), m_selectChain});
    s.addField(CheckboxField{QStringLiteral("reverse"), QStringLiteral("Reverse Direction"), m_reverseDirection});
    s.addField(CheckboxField{QStringLiteral("bidirectional"), QStringLiteral("Bi-directional"), m_bidirectional});

    // Progressive Disclosure: Cap Ends ONLY applies to open chains / single open curves!
    if (!isCurrentSelectionClosedLoop()) {
        s.addField(SegmentedToggleField{
            QStringLiteral("cap_ends"),
            QStringLiteral("Cap Ends"),
            {QStringLiteral("None"), QStringLiteral("Arcs"), QStringLiteral("Lines")},
            static_cast<int>(m_capEnds)
        });
    }

    s.addField(CheckboxField{
        QStringLiteral("base_construction"),
        QStringLiteral("Make Base Construction"),
        m_makeBaseConstruction
    });
    s.addField(LiveMetricBanner{
        QStringLiteral("offset_status"),
        QStringLiteral("Offset"),
        liveMetricSeverity(),
        liveMetricText()
    });
    return s;
}

void SketchOffsetTool::onActivate(ToolContext& ctx)
{
    m_ctx = ctx;
    m_legacyProfileValid = true;
    m_reverseFromSignedOffset = false;

    if (auto* sk = activeSketch(); sk && m_state) {
        m_seedEntityId = -1;
        for (int id : m_state->selectedEntityIds) {
            if (isOffsettableCurve(*sk, id)) {
                m_seedEntityId = id;
                break;
            }
        }
    }

    if (m_ctx.setPromptText) {
        m_ctx.setPromptText(QStringLiteral(
            "Offset 2D: click any sketch curve or chain, drag yellow arrow or type distance, then click OK."));
    }
    if (m_ctx.setValidationSummary) m_ctx.setValidationSummary(validate());
}

void SketchOffsetTool::onPropertyChanged(const QString& key, const PropertyValue& value)
{
    if (key == QLatin1String("offset")) {
        bool ok = false;
        const double v = parseScanNumericProperty(value, QStringLiteral("mm"), ok);
        m_offsetValid = ok;
        if (ok) {
            if (v < 0.0) {
                m_distanceMm = -v;
                m_reverseDirection = true;
                m_reverseFromSignedOffset = true;
            } else {
                m_distanceMm = v;
                if (m_reverseFromSignedOffset) {
                    m_reverseDirection = false;
                    m_reverseFromSignedOffset = false;
                }
            }
        }
    } else if (key == QLatin1String("select_chain")) {
        if (const auto* b = std::get_if<bool>(&value)) m_selectChain = *b;
    } else if (key == QLatin1String("reverse")) {
        if (const auto* b = std::get_if<bool>(&value)) {
            m_reverseDirection = *b;
            m_reverseFromSignedOffset = false;
        }
    } else if (key == QLatin1String("bidirectional")) {
        if (const auto* b = std::get_if<bool>(&value)) m_bidirectional = *b;
    } else if (key == QLatin1String("cap_ends")) {
        m_capEnds = static_cast<Model::OffsetCapEnds>(parseCapEndsValue(value, static_cast<int>(m_capEnds)));
    } else if (key == QLatin1String("base_construction")) {
        if (const auto* b = std::get_if<bool>(&value)) m_makeBaseConstruction = *b;
    } else if (key == QLatin1String("profile_idx")) {
        // Backward-compatibility bridge for legacy headless scripts/tests (not exposed in UI schema)
        bool ok = false;
        const double rawIdx = parseScanNumericProperty(value, QString(), ok);
        m_legacyProfileValid = ok;
        auto* sk = activeSketch();
        if (ok && sk) {
            const auto profiles = sk->closedProfiles();
            const int idx = static_cast<int>(std::llround(rawIdx));
            if (idx >= 0 && static_cast<size_t>(idx) < profiles.size() && !profiles[static_cast<size_t>(idx)].outerEdges.empty()) {
                m_seedEntityId = profiles[static_cast<size_t>(idx)].outerEdges.front().sourceEntityId;
                m_selectChain = true;
            } else {
                m_legacyProfileValid = false;
                m_seedEntityId = -1;
            }
        }
    }
}

void SketchOffsetTool::setSeedEntity(int entityId)
{
    auto* sk = activeSketch();
    if (!sk || !isOffsettableCurve(*sk, entityId)) return;
    m_seedEntityId = entityId;
    m_legacyProfileValid = true;
    if (m_ctx.setValidationSummary) m_ctx.setValidationSummary(validate());
}

void SketchOffsetTool::clearSeedEntity()
{
    m_seedEntityId = -1;
    if (m_ctx.setValidationSummary) m_ctx.setValidationSummary(validate());
}

int SketchOffsetTool::seedEntityId() const
{
    return resolveSeedEntityId();
}

void SketchOffsetTool::setDistanceMm(double distMm)
{
    if (!std::isfinite(distMm)) return;
    m_distanceMm = std::clamp(std::abs(distMm), 0.05, 500.0);
    m_offsetValid = true;
    if (m_ctx.setValidationSummary) m_ctx.setValidationSummary(validate());
}

void SketchOffsetTool::setReverseDirection(bool rev)
{
    m_reverseDirection = rev;
    m_reverseFromSignedOffset = false;
    if (m_ctx.setValidationSummary) m_ctx.setValidationSummary(validate());
}

void SketchOffsetTool::flipDirection()
{
    setReverseDirection(!m_reverseDirection);
}

bool SketchOffsetTool::isOffsettableCurve(const Model::Sketch& sk, int entityId)
{
    const auto* ent = sk.entity(entityId);
    if (!ent) return false;
    const auto t = ent->type();
    return t == Model::SketchEntityType::Line ||
           t == Model::SketchEntityType::Arc ||
           t == Model::SketchEntityType::Circle;
}

int SketchOffsetTool::resolveSeedEntityId() const
{
    auto* sk = activeSketch();
    if (!sk) return -1;
    if (m_seedEntityId >= 0 && isOffsettableCurve(*sk, m_seedEntityId)) return m_seedEntityId;
    if (m_state) {
        for (int id : m_state->selectedEntityIds) {
            if (isOffsettableCurve(*sk, id)) return id;
        }
    }
    return -1;
}

bool SketchOffsetTool::isCurrentSelectionClosedLoop() const
{
    auto* sk = activeSketch();
    const int seed = resolveSeedEntityId();
    if (!sk || seed < 0) return false;
    const auto chain = Model::SketchChainOffsetOps::collectConnectedChain(*sk, seed, m_selectChain);
    return chain.isValid() && chain.isClosedLoop;
}

Model::OffsetChainOptions SketchOffsetTool::currentOptions() const
{
    Model::OffsetChainOptions opts;
    opts.distanceMm = m_distanceMm;
    opts.selectChain = m_selectChain;
    opts.reverseDirection = m_reverseDirection;
    opts.bidirectional = m_bidirectional;
    opts.capEnds = isCurrentSelectionClosedLoop() ? Model::OffsetCapEnds::None : m_capEnds;
    opts.makeBaseConstruction = m_makeBaseConstruction;
    return opts;
}

Model::OffsetPreviewResult SketchOffsetTool::currentPreview() const
{
    auto* sk = activeSketch();
    const int seed = resolveSeedEntityId();
    if (!sk || seed < 0) return {};
    return Model::SketchChainOffsetOps::computeOffsetPreview(*sk, seed, currentOptions());
}

QString SketchOffsetTool::selectionChipLabel() const
{
    auto* sk = activeSketch();
    const int seed = resolveSeedEntityId();
    if (!sk || seed < 0) return {};
    const auto chain = Model::SketchChainOffsetOps::collectConnectedChain(*sk, seed, m_selectChain);
    if (!chain.isValid()) return {};
    if (chain.elements.size() == 1 && chain.elements[0].kind == Model::ProfileEdgeKind::FullCircle) {
        return QStringLiteral("Circle #%1").arg(seed);
    }
    if (chain.elements.size() == 1) {
        return QStringLiteral("%1 #%2")
            .arg(chain.elements[0].kind == Model::ProfileEdgeKind::Arc ? QStringLiteral("Arc") : QStringLiteral("Line"))
            .arg(seed);
    }
    return chain.isClosedLoop
        ? QStringLiteral("Closed Loop (%1 curves)").arg(chain.elements.size())
        : QStringLiteral("Open Chain (%1 curves)").arg(chain.elements.size());
}

ValidationSummary SketchOffsetTool::validate() const
{
    auto* sk = activeSketch();
    if (!sk) return ValidationSummary::error(QStringLiteral("NO_ACTIVE_SKETCH"), QStringLiteral("No active sketch."));
    if (!m_legacyProfileValid || !m_offsetValid) {
        return ValidationSummary::error(QStringLiteral("INVALID_NUMBER"), QStringLiteral("Enter a valid offset distance."));
    }
    const int seed = resolveSeedEntityId();
    if (seed < 0) {
        return ValidationSummary::error(QStringLiteral("NO_CHAIN_SELECTED"),
                                        QStringLiteral("Click a sketch curve, chain, or loop in the viewport."));
    }
    if (!std::isfinite(m_distanceMm) || m_distanceMm <= 1e-3 || m_distanceMm > 500.0) {
        return ValidationSummary::error(QStringLiteral("INVALID_OFFSET"),
                                        QStringLiteral("Offset distance must be within (0, 500] mm."));
    }
    const auto prev = currentPreview();
    if (!prev.success) {
        const QString code = prev.errorCode.isEmpty() ? QStringLiteral("ERR_OFFSET_COLLAPSED") : prev.errorCode;
        const QString msg = (code == QLatin1String("ERR_OFFSET_COLLAPSED"))
            ? QStringLiteral("Offset collapses or self-intersects at %1 mm.").arg(m_distanceMm, 0, 'f', 1)
            : QStringLiteral("Cannot offset selected chain (%1).").arg(code);
        return ValidationSummary::error(code, msg);
    }
    return ValidationSummary::ok();
}

std::unique_ptr<QUndoCommand> SketchOffsetTool::commit()
{
    auto* sk = activeSketch();
    if (!sk || !validate().valid) return nullptr;
    const int seed = resolveSeedEntityId();
    if (seed < 0) return nullptr;

    SketchSnapshot before = captureSketchSnapshot(*sk);
    const auto opts = currentOptions();
    const auto res = Model::SketchChainOffsetOps::commitOffsetChain(*sk, seed, opts);
    if (!res.success) {
        restoreSketchSnapshot(*sk, before);
        if (m_ctx.setValidationSummary) {
            m_ctx.setValidationSummary(ValidationSummary::error(
                res.errorCode, QStringLiteral("Offset collapsed or failed (%1).").arg(res.errorCode)));
        }
        return nullptr;
    }

    SketchSnapshot after = captureSketchSnapshot(*sk);
    const QString label = opts.bidirectional
        ? QStringLiteral("Offset 2D Bi-dir ±%1 mm").arg(m_distanceMm, 0, 'f', 1)
        : QStringLiteral("Offset 2D (%1%2 mm)").arg(opts.reverseDirection ? QStringLiteral("-") : QStringLiteral("+")).arg(m_distanceMm, 0, 'f', 1);
    return std::make_unique<SketchEntitiesUndoCommand>(
        m_state, m_state->activeSketchId, std::move(before), std::move(after), label, true);
}

QString SketchOffsetTool::liveMetricText() const
{
    auto* sk = activeSketch();
    if (!sk) return QStringLiteral("No active sketch");
    const QString chip = selectionChipLabel();
    if (chip.isEmpty()) return QStringLiteral("Click any curve or chain");
    const QString dirStr = m_bidirectional
        ? QStringLiteral("±%1 mm").arg(m_distanceMm, 0, 'f', 1)
        : QStringLiteral("%1%2 mm").arg(m_reverseDirection ? QStringLiteral("-") : QStringLiteral("+")).arg(m_distanceMm, 0, 'f', 1);
    QString capStr;
    if (!isCurrentSelectionClosedLoop() && m_capEnds != Model::OffsetCapEnds::None) {
        capStr = (m_capEnds == Model::OffsetCapEnds::Arcs) ? QStringLiteral(" · Cap Arcs") : QStringLiteral(" · Cap Lines");
    }
    return QStringLiteral("%1 | %2%3").arg(chip, dirStr, capStr);
}

DiagnosticSeverity SketchOffsetTool::liveMetricSeverity() const
{
    return validate().valid ? DiagnosticSeverity::Info : DiagnosticSeverity::Error;
}

} // namespace TubeCAD::App
