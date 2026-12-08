// libs/TubeCAD.Workspace/src/WorkspaceSheetMetalWebExtOps.cpp
// Layer 2 Web-P4 Sheet Metal RAM extensions: sheet.convert_solid & RAM sheet.unfold_step (ZERO VTK/QtGui).
#include "WorkspaceSheetMetalWebExtOps.h"

#include <TubeCAD/Model/Features/ImportedBodyFeature.h>
#include <TubeCAD/SheetMetalCore/BendGraphUnfolder.h>
#include <TubeCAD/Workspace/CadWorkspaceDocument.h>

#include <QByteArray>

#include <cmath>

namespace TubeCAD::Workspace::detail {

namespace {

using namespace SheetMetalCore;

int parseBodyRefId(const Model::ParamBag& bag, const QString& key)
{
    const auto* pv = bag.find(key);
    if (!pv) return -1;
    if ((pv->kind == Model::ParamKind::ObjectIdRef || pv->kind == Model::ParamKind::Integer) && pv->intVal > 0) {
        return pv->intVal;
    }
    QString s = pv->stringVal.trimmed();
    if (s.startsWith(QLatin1String("Feature_"), Qt::CaseInsensitive)) s = s.mid(8);
    else if (s.startsWith(QLatin1Char('B'), Qt::CaseInsensitive)) s = s.mid(1);
    bool ok = false;
    const int parsed = s.toInt(&ok);
    return ok ? parsed : -1;
}

TopoDS_Shape resolveSolidShape(const CadWorkspaceDocument& ws,
                               const Model::ParamBag& bag,
                               QString* errorOut,
                               int* outFeatureId = nullptr)
{
    if (outFeatureId) *outFeatureId = -1;
    const auto& doc = ws.partDocument();
    const auto actives = doc.bodyRegistry().activeBodies();
    const bool hasExplicit = bag.contains(QStringLiteral("bodyId"));
    if (hasExplicit) {
        const int bid = parseBodyRefId(bag, QStringLiteral("bodyId"));
        if (bid > 0) {
            for (const auto& b : actives) {
                if (b.bodyId == bid && !b.shape.IsNull()) {
                    if (outFeatureId) *outFeatureId = (b.lastFeatureId > 0) ? b.lastFeatureId : b.sourceFeatureId;
                    return b.shape;
                }
            }
            for (const auto& b : actives) {
                if ((b.lastFeatureId == bid || b.sourceFeatureId == bid) && !b.shape.IsNull()) {
                    if (outFeatureId) *outFeatureId = (b.lastFeatureId > 0) ? b.lastFeatureId : b.sourceFeatureId;
                    return b.shape;
                }
            }
            if (const auto* f = doc.feature(bid);
                f && !f->isSuppressed() && !doc.isFeatureRolledBack(f->id()) && f->hasShape()) {
                if (outFeatureId) *outFeatureId = f->id();
                return f->shape();
            }
        }
        if (errorOut) *errorOut = QStringLiteral("ERR_SM_BODY_NOT_FOUND: Solid bodyId '%1' not found.").arg(bid);
        return {};
    }
    for (auto it = actives.rbegin(); it != actives.rend(); ++it) {
        if (it->kind == Model::BodyKind::Solid && !it->shape.IsNull()) {
            if (outFeatureId) *outFeatureId = (it->lastFeatureId > 0) ? it->lastFeatureId : it->sourceFeatureId;
            return it->shape;
        }
    }
    if (errorOut) *errorOut = QStringLiteral("ERR_SM_BODY_NOT_FOUND: No active solid body available in workspace.");
    return {};
}

QByteArray stripAsciiWhitespace(const QString& s)
{
    QByteArray out;
    out.reserve(s.size());
    for (const QChar ch : s) {
        const ushort u = ch.unicode();
        if (u == ' ' || u == '\t' || u == '\r' || u == '\n') continue;
        if (u > 0x7F) return {};
        out.append(static_cast<char>(u));
    }
    return out;
}

StepUnfoldOptions buildUnfoldOptions(const SheetMetalAssembly& sm, const Model::ParamBag& bag)
{
    StepUnfoldOptions uo;
    const QString ruleId = bag.stringOr(QStringLiteral("ruleId"), sm.ruleCatalog().activeRuleId());
    const ShopRuleSpec* rulePtr = sm.ruleCatalog().findById(ruleId);
    uo.fallbackRule = rulePtr ? *rulePtr : sm.ruleCatalog().activeRule();
    uo.preferredFixedFaceIndex = bag.intOr(QStringLiteral("fixedFaceIndex"), -1);
    uo.ripGapMm = bag.lengthOr(QStringLiteral("ripGapMm"), uo.fallbackRule.defaultCornerGapMm);
    uo.keepOriginalBody = bag.boolOr(QStringLiteral("keepOriginalBody"), true);
    uo.thicknessTolMm = bag.lengthOr(QStringLiteral("thicknessTolMm"), 0.05);
    uo.maxSheetThicknessMm = bag.lengthOr(QStringLiteral("maxSheetThicknessMm"), 25.0);
    uo.excludedFaceIndices = bag.objectListOr(QStringLiteral("excludedFaceIndices"));
    return uo;
}

bool commitUnfoldResult(SheetMetalAssembly& sm,
                        const StepUnfoldResult& res,
                        const QString& name,
                        const QString& fallbackPrefix,
                        Model::ParamBag& bag,
                        QString* errorOut)
{
    if (!res.valid) {
        if (errorOut) *errorOut = res.errorCode + QStringLiteral(": ") + res.errorMessage;
        return false;
    }
    SheetMetalPart rec = res.recognizedPart;
    rec.id = sm.allocatePartId();
    const QString explicitName = !name.isEmpty() ? name : bag.stringOr(QStringLiteral("name"));
    rec.name = explicitName.isEmpty() ? QStringLiteral("%1_%2").arg(fallbackPrefix).arg(rec.id) : explicitName;
    sm.addPart(std::move(rec));
    bag.setInt(QStringLiteral("assignedPartId"), sm.parts().back().id);
    return true;
}

} // namespace

bool executeSheetMetalWebExtDomainOp(CadWorkspaceDocument& ws,
                                     const QString& domainTypeId,
                                     const QString& name,
                                     Model::ParamBag& bag,
                                     QString* errorOut,
                                     bool& outHandled)
{
    outHandled = true;
    auto& sm = ws.sheetMetalAssembly();

    if (domainTypeId == QLatin1String("sheet.convert_solid")) {
        int srcFeatId = -1;
        const TopoDS_Shape solid = resolveSolidShape(ws, bag, errorOut, &srcFeatId);
        if (solid.IsNull()) return false;
        const StepUnfoldOptions uo = buildUnfoldOptions(sm, bag);
        const double thickMm = bag.lengthOr(QStringLiteral("thicknessMm"), uo.fallbackRule.thicknessMm);
        const double radMm = bag.lengthOr(QStringLiteral("insideRadiusMm"), uo.fallbackRule.insideRadiusMm);
        if (!std::isfinite(thickMm) || !std::isfinite(radMm) || !std::isfinite(uo.ripGapMm) || uo.ripGapMm < 0.0) {
            if (errorOut) *errorOut = QStringLiteral("ERR_SM_CONVERT_INVALID: thicknessMm, insideRadiusMm and ripGapMm must be finite (ripGapMm >= 0).");
            return false;
        }
        const StepUnfoldResult r = BendGraphUnfolder::convertSolidToSheetMetal(solid, thickMm, radMm, uo);
        if (!commitUnfoldResult(sm, r, name, QStringLiteral("ConvertedSheet"), bag, errorOut)) return false;
        if (srcFeatId > 0) bag.setInt(QStringLiteral("sourceBodyFeatureId"), srcFeatId);
        return true;
    }

    if (domainTypeId == QLatin1String("sheet.unfold_step")) {
        const StepUnfoldOptions uo = buildUnfoldOptions(sm, bag);
        const QString stepB64 = bag.stringOr(QStringLiteral("stepBase64")).trimmed();
        if (!stepB64.isEmpty()) {
            constexpr qsizetype kMaxStepB64Bytes = 64 * 1024 * 1024;
            const QByteArray cleanB64 = stripAsciiWhitespace(stepB64);
            if (cleanB64.isEmpty() || cleanB64.size() > kMaxStepB64Bytes) {
                if (errorOut) *errorOut = QStringLiteral("ERR_STEP_IMPORT_FAILED: Invalid or oversized stepBase64 payload.");
                return false;
            }
            const auto dec = QByteArray::fromBase64Encoding(
                cleanB64, QByteArray::Base64Option::AbortOnBase64DecodingErrors);
            TopoDS_Shape imported;
            QString stepErr;
            if (dec.decodingStatus != QByteArray::Base64DecodingStatus::Ok ||
                !Model::StepHardwareImporter::importStepBytes(dec.decoded, imported, stepErr)) {
                if (errorOut) {
                    *errorOut = QStringLiteral("ERR_STEP_IMPORT_FAILED: ") +
                                (stepErr.isEmpty() ? QStringLiteral("Invalid or unreadable stepBase64 payload.") : stepErr);
                }
                return false;
            }
            const StepUnfoldResult r = BendGraphUnfolder::recognizeAndUnfoldShape(imported, uo);
            return commitUnfoldResult(sm, r, name, QStringLiteral("RecognizedStep"), bag, errorOut);
        }

        if (bag.contains(QStringLiteral("bodyId"))) {
            const TopoDS_Shape solid = resolveSolidShape(ws, bag, errorOut);
            if (solid.IsNull()) return false;
            const StepUnfoldResult r = BendGraphUnfolder::recognizeAndUnfoldShape(solid, uo);
            return commitUnfoldResult(sm, r, name, QStringLiteral("RecognizedBody"), bag, errorOut);
        }

        const QString stepPath = bag.stringOr(QStringLiteral("stepFilePath")).trimmed();
        if (stepPath.isEmpty()) {
            if (errorOut) *errorOut = QStringLiteral("ERR_STEP_IMPORT_FAILED: sheet.unfold_step requires stepBase64, bodyId, or stepFilePath.");
            return false;
        }
#if defined(__EMSCRIPTEN__)
        if (errorOut) *errorOut = QStringLiteral("ERR_WS_HOST_FS_DISABLED: Host STEP file path is forbidden in WASM; pass stepBase64 or bodyId.");
        return false;
#else
        const StepUnfoldResult r = BendGraphUnfolder::recognizeAndUnfoldStepFile(stepPath, uo);
        return commitUnfoldResult(sm, r, name, QStringLiteral("RecognizedStep"), bag, errorOut);
#endif
    }

    outHandled = false;
    return false;
}

} // namespace TubeCAD::Workspace::detail
