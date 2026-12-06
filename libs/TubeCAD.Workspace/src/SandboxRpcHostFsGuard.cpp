// libs/TubeCAD.Workspace/src/SandboxRpcHostFsGuard.cpp
// Layer 2 Host Filesystem Sandbox Guard for SandboxRpcServer in --mode=web-ws (ZERO VTK/QtGui).

#include <TubeCAD/Workspace/SandboxRpcEngine.h>

#include <QJsonArray>

#include <filesystem>
#include <functional>

namespace TubeCAD::Workspace {

namespace {

std::filesystem::path qStringToFsPath(const QString& s)
{
#ifdef _WIN32
    return std::filesystem::path(s.toStdWString());
#else
    return std::filesystem::u8path(s.toUtf8().constData());
#endif
}

QString fsPathPartToQString(const std::filesystem::path& p)
{
#ifdef _WIN32
    return QString::fromStdWString(p.wstring());
#else
    return QString::fromStdString(p.u8string());
#endif
}

static const QLatin1String kBagPathKeys[] = {
    QLatin1String("sourceStepPath"),
    QLatin1String("stepFilePath"),
    QLatin1String("filePath"),
    QLatin1String("stlFilePath"),
    QLatin1String("outputDir"),
    QLatin1String("outputDirectory"),
    QLatin1String("zipOutputPath"),
    QLatin1String("exportPath"),
    QLatin1String("shopPackDir"),
    QLatin1String("stlOutputPath"),
    QLatin1String("outputPath")
};

bool checkParamBagHostPaths(const Model::ParamBag& bag,
                            const SandboxRpcServer& srv,
                            QString* outErrorCode,
                            QString* outErrorMsg,
                            bool (SandboxRpcServer::*validator)(const QString&, QString*) const)
{
    for (const auto& k : kBagPathKeys) {
        const QString v = bag.stringOr(k);
        if (!v.trimmed().isEmpty() && !(srv.*validator)(v, outErrorMsg)) {
            if (outErrorCode) *outErrorCode = QStringLiteral("ERR_WS_HOST_FS_DISABLED");
            return false;
        }
    }
    return true;
}

void resolveParamBagHostPaths(Model::ParamBag& bag,
                              const std::function<QString(const QString&)>& resolver)
{
    for (const auto& k : kBagPathKeys) {
        const QString v = bag.stringOr(k);
        if (!v.trimmed().isEmpty()) {
            const QString resolved = resolver(v);
            if (resolved != v) bag.setString(k, resolved);
        }
    }
}

} // namespace

void SandboxRpcServer::setHostFilesystemRestricted(bool restricted, const QString& allowedWorkspaceRoot)
{
    m_hostFsRestricted = restricted;
    m_allowedWorkspaceRoot = allowedWorkspaceRoot.trimmed();
}

QString SandboxRpcServer::resolveHostPath(const QString& requestedPath) const
{
    const QString trimmed = requestedPath.trimmed();
    if (trimmed.isEmpty() || m_allowedWorkspaceRoot.isEmpty()) return trimmed;
#ifndef _WIN32
    if ((trimmed.size() >= 2 && trimmed[0].isLetter() && trimmed[1] == QLatin1Char(':')) ||
        trimmed.contains(QLatin1Char('\\'))) {
        return trimmed;
    }
#endif
    const std::filesystem::path reqPath = qStringToFsPath(trimmed);
    if (reqPath.is_relative() && !reqPath.has_root_name()) {
        std::error_code ec;
        const std::filesystem::path joined =
            std::filesystem::weakly_canonical(qStringToFsPath(m_allowedWorkspaceRoot) / reqPath, ec);
        if (!ec && !joined.empty()) {
            return fsPathPartToQString(joined);
        }
    }
    return trimmed;
}

bool SandboxRpcServer::validateHostPathAccess(const QString& requestedPath, QString* outErrorMsg) const
{
    const QString trimmed = requestedPath.trimmed();
    if (!m_hostFsRestricted || trimmed.isEmpty()) return true;
    if (m_allowedWorkspaceRoot.isEmpty()) {
        if (outErrorMsg) {
            *outErrorMsg = QStringLiteral(
                "ERR_WS_HOST_FS_DISABLED: Host filesystem path '%1' is forbidden in web-ws sandbox mode.").arg(trimmed);
        }
        return false;
    }
#ifndef _WIN32
    if ((trimmed.size() >= 2 && trimmed[0].isLetter() && trimmed[1] == QLatin1Char(':')) ||
        trimmed.contains(QLatin1Char('\\'))) {
        if (outErrorMsg) {
            *outErrorMsg = QStringLiteral("ERR_WS_HOST_FS_DISABLED: Windows host path '%1' is forbidden in Wasm sandbox.").arg(trimmed);
        }
        return false;
    }
#endif

    std::error_code ec1, ec2;
    const std::filesystem::path rootCanon =
        std::filesystem::weakly_canonical(qStringToFsPath(m_allowedWorkspaceRoot), ec1);
    std::filesystem::path reqPath = qStringToFsPath(trimmed);
    if (reqPath.is_relative()) {
        if (reqPath.has_root_name()) {
            // Reject Windows drive-relative paths like "C:outside.tcproj"
            if (outErrorMsg) *outErrorMsg = QStringLiteral("ERR_WS_HOST_FS_DISABLED: Drive-relative path '%1' is forbidden.").arg(trimmed);
            return false;
        }
        reqPath = rootCanon / reqPath;
    }
    const std::filesystem::path targetCanon = std::filesystem::weakly_canonical(reqPath, ec2);
    if (ec1 || ec2 || rootCanon.empty() || targetCanon.empty()) {
        if (outErrorMsg) *outErrorMsg = QStringLiteral("ERR_WS_HOST_FS_DISABLED: Invalid host path '%1'.").arg(trimmed);
        return false;
    }

    auto rIt = rootCanon.begin();
    auto tIt = targetCanon.begin();
    for (; rIt != rootCanon.end(); ++rIt) {
        const QString rPart = fsPathPartToQString(*rIt);
        if (rPart.isEmpty()) {
            continue; // Trailing slash on --workspace-root produces an empty final path element
        }
        if (tIt == targetCanon.end()) {
            if (outErrorMsg) *outErrorMsg = QStringLiteral("ERR_WS_HOST_FS_DISABLED: Path '%1' escapes --workspace-root.").arg(trimmed);
            return false;
        }
        const QString tPart = fsPathPartToQString(*tIt);
#ifdef _WIN32
        const bool match = (rPart.compare(tPart, Qt::CaseInsensitive) == 0);
#else
        const bool match = (rPart == tPart);
#endif
        if (!match) {
            if (outErrorMsg) *outErrorMsg = QStringLiteral("ERR_WS_HOST_FS_DISABLED: Path '%1' escapes --workspace-root.").arg(trimmed);
            return false;
        }
        ++tIt;
    }
    return true;
}

bool SandboxRpcServer::checkMethodHostFsGuard(const QString& /*method*/,
                                              const QJsonObject& params,
                                              QString* outErrorCode,
                                              QString* outErrorMsg) const
{
    if (!m_hostFsRestricted) return true;

    static const QLatin1String kTopPathKeys[] = {
        QLatin1String("projectPath"),
        QLatin1String("stlFilePath"),
        QLatin1String("orthoQuadSheetPngPath"),
        QLatin1String("renderOrthoPngPath"),
        QLatin1String("hlrHiddenLineSvgPath"),
        QLatin1String("exportHlrSvgPath"),
        QLatin1String("stlClearanceOverlayPngPath"),
        QLatin1String("outputDir"),
        QLatin1String("outputDirectory"),
        QLatin1String("zipOutputPath"),
        QLatin1String("exportPath"),
        QLatin1String("shopPackDir"),
        QLatin1String("stlOutputPath"),
        QLatin1String("outputPath")
    };
    for (const auto& key : kTopPathKeys) {
        const QString val = params.value(key).toString();
        if (!val.trimmed().isEmpty() && !validateHostPathAccess(val, outErrorMsg)) {
            if (outErrorCode) *outErrorCode = QStringLiteral("ERR_WS_HOST_FS_DISABLED");
            return false;
        }
    }

    if (params.value(QStringLiteral("verifyOptions")).isObject()) {
        const QJsonObject vo = params.value(QStringLiteral("verifyOptions")).toObject();
        static const QLatin1String kVoPathKeys[] = {
            QLatin1String("visualOutputDir"),
            QLatin1String("contractPath"),
            QLatin1String("contractFilePath"),
            QLatin1String("orthoPngOutputPath"),
            QLatin1String("hlrSvgOutputPath")
        };
        for (const auto& key : kVoPathKeys) {
            const QString val = vo.value(key).toString();
            if (!val.trimmed().isEmpty() && !validateHostPathAccess(val, outErrorMsg)) {
                if (outErrorCode) *outErrorCode = QStringLiteral("ERR_WS_HOST_FS_DISABLED");
                return false;
            }
        }
    }
    return true;
}

bool SandboxRpcServer::sanitizeProjectJsonForHostFs(QJsonObject& ioProjectJson,
                                                    QString* outErrorCode,
                                                    QString* outErrorMsg) const
{
    if (!m_hostFsRestricted) return true;

    const auto validator = &SandboxRpcServer::validateHostPathAccess;
    if (ioProjectJson.value(QStringLiteral("features")).isArray()) {
        const QJsonArray feats = ioProjectJson.value(QStringLiteral("features")).toArray();
        QJsonArray sanitized;
        for (const QJsonValue& fv : feats) {
            if (!fv.isObject()) { sanitized.append(fv); continue; }
            QJsonObject fo = fv.toObject();
            const QString stepPath = fo.value(QStringLiteral("sourceStepPath")).toString();
            const QString inlineZ = fo.value(QStringLiteral("inlineBrepZ")).toString();
            if (!stepPath.trimmed().isEmpty() && !validateHostPathAccess(stepPath, outErrorMsg)) {
                if (!inlineZ.trimmed().isEmpty()) {
                    // Portable .tcproj saved from Desktop with inlineBrepZ: strip host path so it loads purely in RAM
                    fo[QStringLiteral("sourceStepPath")] = QString();
                } else {
                    if (outErrorCode) *outErrorCode = QStringLiteral("ERR_WS_HOST_FS_DISABLED");
                    return false;
                }
            }
            if (fo.contains(QStringLiteral("canonicalParams"))) {
                Model::ParamBag cBag;
                if (!fo.value(QStringLiteral("canonicalParams")).isObject() ||
                    !Model::ParamBag::fromJson(fo.value(QStringLiteral("canonicalParams")).toObject(), cBag, outErrorMsg)) {
                    if (outErrorCode) *outErrorCode = QStringLiteral("ERR_WS_HOST_FS_DISABLED");
                    return false;
                }
                const QString cStep = cBag.stringOr(QStringLiteral("sourceStepPath"));
                const QString cInlineZ = cBag.stringOr(QStringLiteral("inlineBrepZ"));
                if (!cStep.trimmed().isEmpty() && !validateHostPathAccess(cStep, outErrorMsg)) {
                    if ((!inlineZ.trimmed().isEmpty() || !cInlineZ.trimmed().isEmpty()) && cStep == stepPath) {
                        cBag.setString(QStringLiteral("sourceStepPath"), QString());
                        fo[QStringLiteral("canonicalParams")] = cBag.toJson();
                    } else {
                        if (outErrorCode) *outErrorCode = QStringLiteral("ERR_WS_HOST_FS_DISABLED");
                        return false;
                    }
                }
                if (!checkParamBagHostPaths(cBag, *this, outErrorCode, outErrorMsg, validator)) {
                    return false;
                }
            }
            sanitized.append(fo);
        }
        ioProjectJson[QStringLiteral("features")] = sanitized;
    }
    return true;
}

bool SandboxRpcServer::checkTransactionHostFsGuard(const Model::CadTransaction& tx,
                                                   QString* outErrorCode,
                                                   QString* outErrorMsg) const
{
    if (!m_hostFsRestricted) return true;
    const auto validator = &SandboxRpcServer::validateHostPathAccess;
    for (const auto& op : tx.ops) {
        if (const auto* cf = std::get_if<Model::CreateFeatureOp>(&op)) {
            if (!checkParamBagHostPaths(cf->params, *this, outErrorCode, outErrorMsg, validator)) return false;
        } else if (const auto* uf = std::get_if<Model::UpdateFeatureParamsOp>(&op)) {
            if (!checkParamBagHostPaths(uf->beforeParams, *this, outErrorCode, outErrorMsg, validator)) return false;
            if (!checkParamBagHostPaths(uf->afterParams, *this, outErrorCode, outErrorMsg, validator)) return false;
        } else if (const auto* wd = std::get_if<Model::WorkspaceDomainOp>(&op)) {
            if (!checkParamBagHostPaths(wd->params, *this, outErrorCode, outErrorMsg, validator)) return false;
        }
    }
    return true;
}

void SandboxRpcServer::resolveTransactionHostPaths(Model::CadTransaction& tx) const
{
    if (!m_hostFsRestricted || m_allowedWorkspaceRoot.isEmpty()) return;
    const auto resolver = [this](const QString& p) { return resolveHostPath(p); };
    for (auto& op : tx.ops) {
        if (auto* cf = std::get_if<Model::CreateFeatureOp>(&op)) {
            resolveParamBagHostPaths(cf->params, resolver);
        } else if (auto* uf = std::get_if<Model::UpdateFeatureParamsOp>(&op)) {
            resolveParamBagHostPaths(uf->beforeParams, resolver);
            resolveParamBagHostPaths(uf->afterParams, resolver);
        } else if (auto* wd = std::get_if<Model::WorkspaceDomainOp>(&op)) {
            resolveParamBagHostPaths(wd->params, resolver);
        }
    }
}

} // namespace TubeCAD::Workspace
