// libs/TubeCAD.App/tools/tube/TubeToolSession.cpp
#include "TubeToolSession.h"

#include <cmath>
#include <variant>

namespace TubeCAD::App {

void TubeToolSession::notifyAssemblyChanged() const
{
    if (onAssemblyChanged) onAssemblyChanged();
}

void TubeToolSession::setViolationHighlights(std::vector<TubeHighlightSegment> highlights)
{
    violationHighlights = std::move(highlights);
    if (onHighlightsChanged) onHighlightsChanged();
}

void TubeToolSession::clearViolationHighlights()
{
    if (violationHighlights.empty()) return;
    violationHighlights.clear();
    if (onHighlightsChanged) onHighlightsChanged();
}

void TubeToolSession::notifyDfmVisualsChanged() const
{
    if (onDfmVisualsChanged) onDfmVisualsChanged();
}

void TubeToolSession::setDfmMarkers(std::vector<TubeDfmMarker> markers)
{
    dfmMarkers = std::move(markers);
    notifyDfmVisualsChanged();
}

void TubeToolSession::clearDfmMarkers()
{
    if (dfmMarkers.empty()) return;
    dfmMarkers.clear();
    notifyDfmVisualsChanged();
}

void TubeToolSession::setWeldingJigPreview(const TopoDS_Shape& shape)
{
    weldingJigPreviewShape = shape;
    notifyDfmVisualsChanged();
}

void TubeToolSession::clearWeldingJigPreview()
{
    if (weldingJigPreviewShape.IsNull()) return;
    weldingJigPreviewShape = TopoDS_Shape();
    notifyDfmVisualsChanged();
}

QString TubeToolSession::formatMemberChoiceLabel(const TubeCore::TubeFrameMember& member) const
{
    const QString kindTag = (member.kind == TubeCore::TubeMemberKind::BentTube)
        ? QStringLiteral("Bent") : QStringLiteral("CutWeld");
    return QStringLiteral("#%1 %2 (%3 OD%4)")
        .arg(member.id).arg(member.name(), kindTag).arg(member.outerDiameterMm(), 0, 'f', 1);
}

int TubeToolSession::resolveMemberIdFromChoice(
    const PropertyValue& value,
    const std::vector<int>& listedIds) const
{
    if (const auto* idx = std::get_if<int>(&value)) {
        if (*idx >= 0 && *idx < static_cast<int>(listedIds.size())) {
            return listedIds[static_cast<std::size_t>(*idx)];
        }
        return assembly.member(*idx) != nullptr ? *idx : -1;
    }

    if (const auto* text = std::get_if<QString>(&value)) {
        const QString trimmed = text->trimmed();
        if (trimmed.isEmpty()) return -1;

        bool okNum = false;
        const int directId = trimmed.toInt(&okNum);
        if (okNum && assembly.member(directId) != nullptr) return directId;

        if (trimmed.startsWith(QLatin1Char('#'))) {
            const int spaceIdx = trimmed.indexOf(QLatin1Char(' '));
            const QString idToken = (spaceIdx > 1) ? trimmed.mid(1, spaceIdx - 1) : trimmed.mid(1);
            const int parsedId = idToken.toInt(&okNum);
            if (okNum && assembly.member(parsedId) != nullptr) return parsedId;
        }

        for (int id : listedIds) {
            const TubeCore::TubeFrameMember* m = assembly.member(id);
            if (!m) continue;
            if (m->name().compare(trimmed, Qt::CaseInsensitive) == 0 ||
                formatMemberChoiceLabel(*m).compare(trimmed, Qt::CaseInsensitive) == 0) {
                return id;
            }
        }
    }
    return -1;
}

double TubeToolSession::parseNumeric(
    const PropertyValue& value,
    const QString& unit,
    bool& ok)
{
    ok = false;
    if (const auto* d = std::get_if<double>(&value)) {
        if (std::isfinite(*d)) { ok = true; return *d; }
        return 0.0;
    }
    if (const auto* i = std::get_if<int>(&value)) {
        ok = true;
        return static_cast<double>(*i);
    }
    if (const auto* s = std::get_if<QString>(&value)) {
        const auto parsed = NumericExprParser::evaluateInUnit(*s, unit);
        if (parsed.has_value() && std::isfinite(*parsed)) { ok = true; return *parsed; }
    }
    return 0.0;
}

int TubeToolSession::parseChoiceIndex(
    const PropertyValue& value,
    const QStringList& options)
{
    if (const auto* idx = std::get_if<int>(&value)) {
        return (*idx >= 0 && *idx < options.size()) ? *idx : -1;
    }
    if (const auto* text = std::get_if<QString>(&value)) {
        const QString trimmed = text->trimmed();
        for (int i = 0; i < options.size(); ++i) {
            if (options[i].compare(trimmed, Qt::CaseInsensitive) == 0) return i;
        }
        for (int i = 0; i < options.size(); ++i) {
            if (options[i].contains(trimmed, Qt::CaseInsensitive)) return i;
        }
    }
    return -1;
}

bool TubeToolSession::parseBool(const PropertyValue& value, bool fallback) noexcept
{
    if (const auto* b = std::get_if<bool>(&value)) return *b;
    if (const auto* i = std::get_if<int>(&value)) return (*i != 0);
    if (const auto* s = std::get_if<QString>(&value)) {
        const QString t = s->trimmed().toLower();
        if (t == QLatin1String("true") || t == QLatin1String("1") || t == QLatin1String("yes")) return true;
        if (t == QLatin1String("false") || t == QLatin1String("0") || t == QLatin1String("no")) return false;
    }
    return fallback;
}

TubeCore::TubeRole TubeToolSession::roleFromIndex(int index) noexcept
{
    switch (index) {
    case 0: return TubeCore::TubeRole::MainHoop;
    case 1: return TubeCore::TubeRole::APillarHalo;
    case 2: return TubeCore::TubeRole::DoorBar;
    case 3: return TubeCore::TubeRole::CrossBar;
    case 4: return TubeCore::TubeRole::GussetBrace;
    default: return TubeCore::TubeRole::Custom;
    }
}

int TubeToolSession::indexFromRole(TubeCore::TubeRole role) noexcept
{
    switch (role) {
    case TubeCore::TubeRole::MainHoop:    return 0;
    case TubeCore::TubeRole::APillarHalo: return 1;
    case TubeCore::TubeRole::DoorBar:     return 2;
    case TubeCore::TubeRole::CrossBar:    return 3;
    case TubeCore::TubeRole::GussetBrace: return 4;
    case TubeCore::TubeRole::Custom:      return 5;
    }
    return 5;
}

} // namespace TubeCAD::App
