// tests/Unit/test_sf_s3_persistence_step_lifecycle.cpp
// Layer 2 Headless TDD Suite for SF-S3:
//   --persistence -> SurfacePersistenceAndStepTest (GB-SF-11, Q2, Q3, FeatureRegistry==17, GB-SF-NEG-06 Cache)
//   --lifecycle   -> SurfaceSessionLifecycleTest (GB-SF-09, GB-SF-NEG-05, Undo slots 17-18, Re-attach, 5 VerifierLoop Oracles)
#include "../Support/RequireAssertions.h"

#include <TubeCAD/Geometry/Math/Plane.h>
#include <TubeCAD/Model/Core/TopoRef.h>
#include <TubeCAD/Model/Documents/PartDocument.h>
#include <TubeCAD/Model/Features/ExtrudeFeature.h>
#include <TubeCAD/Model/Features/HoleWizardFeature.h>
#include <TubeCAD/Model/Features/HoleWizardHostOps.h>
#include <TubeCAD/Model/Features/SplitPanelsFeature.h>
#include <TubeCAD/Model/Features/SubDSurfaceFeature.h>
#include <TubeCAD/Model/Features/SurfaceTrimFeature.h>
#include <TubeCAD/Model/Parametric/IFeatureDefinition.h>
#include <TubeCAD/Model/Persistence/StepPartExporter.h>
#include <TubeCAD/Model/Sketch/Sketch.h>
#include <TubeCAD/SubDCore/SubDCage.h>
#include <TubeCAD/SubDCore/SubDCageThickener.h>
#include <TubeCAD/SubDCore/SubDTopologyOps.h>
#include <TubeCAD/SubDCore/WheelArchEnvelopeBuilder.h>
#include <TubeCAD/SurfaceBRep/OcctPatchBridge.h>
#include <TubeCAD/SurfaceBRep/SurfaceBRepOps.h>
#include <TubeCAD/Workspace/CadWorkspaceDocument.h>
#include <TubeCAD/Workspace/VerifierLoop.h>

#include <BRepCheck_Analyzer.hxx>
#include <STEPControl_Reader.hxx>
#include <TopExp.hxx>
#include <TopExp_Explorer.hxx>
#include <TopTools_IndexedMapOfShape.hxx>
#include <TopoDS.hxx>

#include <QByteArray>
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>
#include <QtZlib/zlib.h>

#include <algorithm>
#include <cassert>
#include <chrono>
#include <cmath>
#include <cstring>
#include <iostream>
#include <string>
#include <vector>

using namespace TubeCAD::SubDCore;
using namespace TubeCAD::SurfaceBRep;
using namespace TubeCAD::Model;
using namespace TubeCAD::Workspace;

namespace {

bool hasDiagCode(const SandboxVerifyReport& rep, const QString& code)
{
    for (const auto& d : rep.diagnostics) {
        if (d.code == code) return true;
    }
    return false;
}

bool hasWarningContaining(const std::vector<QString>& warnings, const QString& token)
{
    for (const auto& w : warnings) {
        if (w.contains(token)) return true;
    }
    return false;
}

// Crafts a real zlib stream that expands to 70 MiB of zeroes (> 64 MiB & > 100x ratio)
// WITH a forged 4-byte qCompress length header claiming only 1024 bytes!
QString makeCraftedZipBombBase64(size_t uncompressedBytes)
{
    z_stream zs{};
    assert(deflateInit(&zs, Z_BEST_COMPRESSION) == Z_OK);
    std::vector<unsigned char> zeros(65536, 0U);
    std::vector<unsigned char> outBuf;
    unsigned char chunk[16384];

    size_t remaining = uncompressedBytes;
    while (remaining > 0) {
        const size_t n = std::min(remaining, zeros.size());
        zs.next_in = zeros.data();
        zs.avail_in = static_cast<uInt>(n);
        remaining -= n;
        const int flush = (remaining == 0) ? Z_FINISH : Z_NO_FLUSH;
        do {
            zs.next_out = chunk;
            zs.avail_out = static_cast<uInt>(sizeof(chunk));
            const int ret = deflate(&zs, flush);
            assert(ret != Z_STREAM_ERROR);
            const size_t produced = sizeof(chunk) - zs.avail_out;
            outBuf.insert(outBuf.end(), chunk, chunk + produced);
        } while (zs.avail_out == 0);
    }
    deflateEnd(&zs);

    // Prepend a FORGED 4-byte big-endian Qt qCompress length header claiming 1024 bytes!
    QByteArray payload;
    payload.reserve(static_cast<qsizetype>(4 + outBuf.size()));
    const uint32_t forgedLen = 1024U;
    payload.append(static_cast<char>((forgedLen >> 24) & 0xFF));
    payload.append(static_cast<char>((forgedLen >> 16) & 0xFF));
    payload.append(static_cast<char>((forgedLen >> 8) & 0xFF));
    payload.append(static_cast<char>(forgedLen & 0xFF));
    payload.append(reinterpret_cast<const char*>(outBuf.data()), static_cast<qsizetype>(outBuf.size()));
    return QString::fromLatin1(payload.toBase64());
}

bool stepContainsSixPoleQuasiUniformEdge(const QByteArray& stepBytes)
{
    const QString text = QString::fromLatin1(stepBytes);
    const QStringList lines = text.split(QLatin1Char('\n'));
    for (const QString& line : lines) {
        if (line.contains(QLatin1String("B_SPLINE_CURVE_WITH_KNOTS")) &&
            line.contains(QLatin1String(".QUASI_UNIFORM_KNOTS."))) {
            // Check 6 control points in the pole list
            const int firstParen = line.indexOf(QLatin1Char('('));
            const int poleStart = line.indexOf(QLatin1Char('('), firstParen + 1);
            const int poleEnd = line.indexOf(QLatin1Char(')'), poleStart + 1);
            if (poleStart >= 0 && poleEnd > poleStart) {
                const QString poles = line.mid(poleStart + 1, poleEnd - poleStart - 1);
                if (poles.count(QLatin1Char('#')) == 6) return true;
            }
        }
    }
    return false;
}

void runPersistenceAndStepTests()
{
    std::cout << "[SF-S3-5] FeatureRegistry == 17 invariant + GB-SF-11 .tcproj v3 + STEP Q3 + GB-SF-NEG-06 Cache..." << std::endl;

    // 1. Hard invariant: FeatureRegistry::allDefinitions().size() == 17, plus 4 Surface definitions (Wave 1 + Wave 2 SubD3DCurveFeature)
    const auto& reg = FeatureRegistry::instance();
    std::cout << "  FeatureRegistry: allDefinitions=" << reg.allDefinitions().size()
              << " surfaceDefinitions=" << reg.surfaceDefinitions().size() << std::endl;
    assert(reg.allDefinitions().size() == 17);
    assert(reg.surfaceDefinitions().size() == 4);
    assert(reg.findByTypeId(QStringLiteral("surface.subd")) != nullptr);
    assert(reg.findByTypeId(QStringLiteral("surface.overbuild_trim")) != nullptr);
    assert(reg.findByTypeId(QStringLiteral("surface.split_panels")) != nullptr);
    assert(reg.findByTypeId(QStringLiteral("surface.subd_3d_curve")) != nullptr);

    // 2. Build a realistic fairing (12x12 -> 288+ thickened patches) with SubDFlatPad
    //    Test A: .tcproj v3 Cache ON reload < 500 ms preserving 100% TopoRef v2 from cachedFaceProvenance!
    CadWorkspaceDocument ws;
    PartDocument& doc = ws.partDocument();
    SubDCage cage = SubDCage::makeCurvedOpenPatch(240.0, 240.0, 12, 12, 20.0);
    const std::vector<int> padFaces = {5 * 12 + 5, 5 * 12 + 6, 6 * 12 + 5, 6 * 12 + 6};
    FlattenOptions fOpts;
    fOpts.tagAsSubDFlatPad = true;
    fOpts.includeOneRingForLimitFlatness = true;
    assert(SubDTopologyOps::flattenToPlane(cage, padFaces, fOpts).ok);

    ThickenOptions tOpts;
    tOpts.thicknessMm = 2.5;
    tOpts.inward = true;
    tOpts.rimProfile = RimProfile::SoftBevel;
    tOpts.clampWarnRatio = 0.75;

    // Populate ALL 6 GB-SF-11 recipes to prove ZERO silent recipe loss in .tcproj v3!
    SmartRoiOptions roiOpts;
    roiOpts.mode = SmartRoiMode::CurvedSurfaceFlood;
    roiOpts.curvedFlood.seedPoint = {10.0, -5.0, 20.0};
    roiOpts.curvedFlood.maxDihedralDeg = 22.5;
    roiOpts.curvedFlood.maxRadiusMm = 350.0;
    roiOpts.cleanOpts.maxPinholeBoundaryEdges = 24;
    roiOpts.keepHoleLoopIds = {2, 5};
    roiOpts.keepHoleNearPoints = {{12.0, 34.0, 56.0}};
    roiOpts.keepHoleMatchRadiusMm = 9.5;

    QuadRemeshOptions qrOpts;
    qrOpts.targetFaces = 500;
    qrOpts.creaseAngleDeg = 32.0;
    qrOpts.useSymmetryGuide = true;
    qrOpts.symOrigin = {0.0, 1.0, 2.0};
    qrOpts.symNormal = {1.0, 0.0, 0.0};

    ShrinkWrapOptions swOpts;
    swOpts.maxIterations = 6;
    swOpts.smoothFitRatio = 0.65;
    swOpts.pinWeight = 2.4;
    swOpts.respectPinFreePull = true;
    swOpts.interiorHoleRimPoints = {{1.0, 2.0, 3.0}};
    swOpts.useSymmetryPlane = true;
    swOpts.symmetryPlane.softClampCenterline = false;

    WheelArchParams waOpts;
    waOpts.tireOdMm = 650.0;
    waOpts.bumpMm = 85.0;
    waOpts.frontSteerDeg = 32.0;

    std::vector<SurfaceKeepOutRef> koRefs = {
        {101, QStringLiteral("MainHoop"), 12.5, true},
        {-1, QStringLiteral("ChassisScan"), 8.0, false}
    };

    auto subd = std::make_unique<SubDSurfaceFeature>(doc.nextObjectId());
    subd->setName(QStringLiteral("MainFairing"));
    subd->setCage(cage);
    subd->setRoiOptions(roiOpts);
    subd->setQuadRemeshOptions(qrOpts);
    subd->setKeepOutRefs(koRefs);
    subd->setWheelArchParams(waOpts);
    subd->setShrinkWrapOptions(swOpts);
    subd->setThickenEnabled(true);
    subd->setThickenOptions(tOpts);
    SubDSurfaceFeature* subdPtr = subd.get();
    doc.addFeature(std::move(subd));
    doc.recompute();
    assert(subdPtr->isValid() && subdPtr->hasShape() && subdPtr->isSolid());
    const double fairingVol = SurfaceBRepOps::computeVolumeMm3(subdPtr->shape());

    // Capture TopoRef v2 to SubDFlatPad before save
    TopoDS_Face flatPad;
    TopTools_IndexedMapOfShape fMap;
    TopExp::MapShapes(subdPtr->shape(), TopAbs_FACE, fMap);
    for (int i = 1; i <= fMap.Extent(); ++i) {
        const TopoDS_Face f = TopoDS::Face(fMap(i));
        SemanticFaceKey k;
        if (subdPtr->shapeHistory()->findFaceKey(f, k) && k.role == TopoRole::SubDFlatPad) {
            flatPad = f;
            break;
        }
    }
    assert(!flatPad.IsNull());
    const int bodyId = doc.bodyRegistry().activeBodies().front().bodyId;
    const TopoRef padRefBefore = TopoRefResolver::captureFaceRef(
        bodyId, subdPtr->id(), TopoRole::SubDFlatPad, -1, flatPad, subdPtr->shape(), subdPtr->shapeHistory());
    assert(padRefBefore.isValidRef() && padRefBefore.role == TopoRole::SubDFlatPad);
    ws.rootTopoRefs().push_back(padRefBefore);

    // 3. .tcproj v3 with embedCachedBrepZ = ON (default): reload < 0.5 s & preserves 100% TopoRef v2!
    assert(ws.embedCachedBrepZ() == true);
    const QJsonObject jsonOn = ws.serializeToJson(CadWorkspaceDocument::kSchemaVersionV3);
    assert(jsonOn.value(QStringLiteral("schemaVersion")).toInt() == 3);

    CadWorkspaceDocument wsReloadOn;
    const auto t0 = std::chrono::steady_clock::now();
    QString err;
    assert(wsReloadOn.deserializeFromJson(jsonOn, QString(), &err));
    const double reloadMs = std::chrono::duration<double, std::milli>(
        std::chrono::steady_clock::now() - t0).count();
    const auto* rSubd = dynamic_cast<const SubDSurfaceFeature*>(wsReloadOn.partDocument().feature(subdPtr->id()));
    assert(rSubd != nullptr && rSubd->isValid() && rSubd->lastRecomputeUsedCache());
    // Assert 0 recipe loss across ALL 6 SubDSurfaceFeature recipes (GB-SF-11)!
    assert(rSubd->roiOptions().has_value() && rSubd->roiOptions()->mode == SmartRoiMode::CurvedSurfaceFlood);
    assert(std::abs(rSubd->roiOptions()->curvedFlood.maxDihedralDeg - 22.5) < 1e-9);
    assert(std::abs(rSubd->roiOptions()->curvedFlood.maxRadiusMm - 350.0) < 1e-9);
    assert(rSubd->roiOptions()->keepHoleLoopIds == std::vector<int>({2, 5}));
    assert(rSubd->roiOptions()->keepHoleNearPoints.size() == 1ULL);
    assert(rSubd->quadRemeshOptions().has_value() && rSubd->quadRemeshOptions()->targetFaces == 500);
    assert(rSubd->quadRemeshOptions()->useSymmetryGuide == true);
    assert(rSubd->keepOutRefs().size() == 2ULL && rSubd->keepOutRefs()[0].sourceObjectId == 101);
    assert(std::abs(rSubd->keepOutRefs()[0].minClearanceMm - 12.5) < 1e-9 && rSubd->keepOutRefs()[1].enabled == false);
    assert(rSubd->wheelArchParams().has_value() && std::abs(rSubd->wheelArchParams()->tireOdMm - 650.0) < 1e-9);
    assert(rSubd->shrinkWrapOptions().has_value() && std::abs(rSubd->shrinkWrapOptions()->smoothFitRatio - 0.65) < 1e-9);
    assert(std::abs(rSubd->shrinkWrapOptions()->pinWeight - 2.4) < 1e-9);
    assert(rSubd->shrinkWrapOptions()->useSymmetryPlane == true && rSubd->shrinkWrapOptions()->symmetryPlane.softClampCenterline == false);
    assert(std::abs(rSubd->thickenOptions().clampWarnRatio - 0.75) < 1e-9);
    assert(wsReloadOn.partDocument().missingTopoRefFeatures().empty());
    assert(wsReloadOn.lastLoadWarnings().empty());
    assert(!wsReloadOn.rootTopoRefs().empty() && wsReloadOn.rootTopoRefs().front().role == TopoRole::SubDFlatPad);
    const TopoResolveResult padResolved = TopoRefResolver::resolveFace(
        wsReloadOn.rootTopoRefs().front(), rSubd->shape(), rSubd->id(), rSubd->shapeHistory());
    assert(padResolved.isValid());
    const double reloadVol = SurfaceBRepOps::computeVolumeMm3(rSubd->shape());
    std::cout << "  .tcproj v3 Cache ON reload = " << reloadMs << " ms (< 500 ms), volRelErr="
              << (std::abs(reloadVol - fairingVol) / fairingVol) << std::endl;
    assert(reloadMs < 500.0);
    assert(std::abs(reloadVol - fairingVol) / fairingVol < 1e-6);

    // Verify downstream Hole Wizard M8 attaches & round-trips on SubDFlatPad with 0 WARN_MISSING_TOPOREF
    HoleHostSupport hSup;
    TubeCAD::Geometry::Plane hPln;
    assert(HoleWizardHostOps::captureHostSupport(*subdPtr, bodyId, flatPad, hSup, hPln));
    auto hole = std::make_unique<HoleWizardFeature>(doc.nextObjectId());
    hole->setName(QStringLiteral("FairingHoleM8"));
    hole->setTargetBody(subdPtr);
    hole->setBoltSize(QStringLiteral("M8"));
    hole->setCustomDiameter(8.5);
    hole->setThroughAll(true);
    hole->setPositionMode(HolePositionMode::FaceUV);
    hole->setHostSupport(hSup);
    hole->setLocalUVPositions({Eigen::Vector2d(0.0, 0.0)});
    HoleWizardFeature* holePtr = hole.get();
    doc.addFeature(std::move(hole));
    doc.recompute();
    assert(holePtr->isValid() && holePtr->hasShape());
    const double origSolidVol = SurfaceBRepOps::computeVolumeMm3(holePtr->shape());

    const QJsonObject jsonWithHole = ws.serializeToJson(CadWorkspaceDocument::kSchemaVersionV3);
    CadWorkspaceDocument wsReloadHole;
    assert(wsReloadHole.deserializeFromJson(jsonWithHole, QString(), &err));
    const auto* rHole = dynamic_cast<const HoleWizardFeature*>(wsReloadHole.partDocument().feature(holePtr->id()));
    assert(rHole != nullptr && rHole->isValid() && rHole->hasShape());
    assert(wsReloadHole.partDocument().missingTopoRefFeatures().empty());
    assert(std::abs(SurfaceBRepOps::computeVolumeMm3(rHole->shape()) - origSolidVol) / origSolidVol < 1e-5);

    // Edit 1 vertex on reloaded SubDSurfaceFeature -> MUST invalidate cache & rebuild cleanly!
    auto* mutSubd = dynamic_cast<SubDSurfaceFeature*>(wsReloadOn.partDocument().feature(subdPtr->id()));
    mutSubd->mutableCage().vertices()[0].z() += 3.0;
    assert(!mutSubd->hasValidCachedBrep());
    wsReloadOn.partDocument().markDirty(mutSubd->id());
    wsReloadOn.partDocument().recompute();
    assert(mutSubd->isValid() && !mutSubd->lastRecomputeUsedCache());

    // 4. .tcproj v3 with embedCachedBrepZ = OFF -> JSON < 200 KB & rebuilds cleanly from SubDCage!
    ws.setEmbedCachedBrepZ(false);
    const QJsonObject jsonOff = ws.serializeToJson(CadWorkspaceDocument::kSchemaVersionV3);
    const QByteArray compactBytes = QJsonDocument(jsonOff).toJson(QJsonDocument::Compact);
    std::cout << "  .tcproj v3 Cache OFF JSON size = " << compactBytes.size() << " bytes (< 204800)" << std::endl;
    assert(compactBytes.size() < 200 * 1024);

    CadWorkspaceDocument wsReloadOff;
    assert(wsReloadOff.deserializeFromJson(jsonOff, QString(), &err));
    const auto* rSubdOff = dynamic_cast<const SubDSurfaceFeature*>(wsReloadOff.partDocument().feature(subdPtr->id()));
    assert(rSubdOff != nullptr && rSubdOff->isValid() && !rSubdOff->lastRecomputeUsedCache());
    assert(wsReloadOff.partDocument().missingTopoRefFeatures().empty());

    // 5. Backward compatibility: read .tcproj v2
    CadWorkspaceDocument wsV2Src;
    Sketch* skV2 = wsV2Src.partDocument().addSketch(TubeCAD::Geometry::Plane::XY());
    skV2->addCircle(0.0, 0.0, 15.0);
    auto extV2 = std::make_unique<ExtrudeFeature>(wsV2Src.partDocument().nextObjectId());
    extV2->setSketch(skV2);
    extV2->setDepth(10.0);
    wsV2Src.partDocument().addFeature(std::move(extV2));
    wsV2Src.partDocument().recompute();
    const QJsonObject jsonV2 = wsV2Src.serializeToJson(CadWorkspaceDocument::kSchemaVersionV2);
    CadWorkspaceDocument wsV2Dst;
    assert(wsV2Dst.deserializeFromJson(jsonV2, QString(), &err));
    assert(wsV2Dst.lastLoadedSchemaVersion() == 2);
    assert(wsV2Dst.partDocument().bodyRegistry().activeCount() == 1);

    // 6. STEP AP214 Solid Export: relVolErr < 1e-6 & 0 6-pole .QUASI_UNIFORM_KNOTS. edges
    QByteArray stepBytes;
    const StepExportResult solidStep = StepPartExporter::exportDocumentToBytes(doc, StepExportOptions{}, &stepBytes);
    assert(solidStep.ok && !stepBytes.isEmpty());
    assert(!stepContainsSixPoleQuasiUniformEdge(stepBytes));

    QTemporaryDir tmpDir;
    assert(tmpDir.isValid());
    const QString stepPath = tmpDir.filePath(QStringLiteral("fairing_solid.step"));
    QFile sf(stepPath);
    assert(sf.open(QIODevice::WriteOnly));
    sf.write(stepBytes);
    sf.close();

    STEPControl_Reader reader;
    assert(reader.ReadFile(stepPath.toLocal8Bit().constData()) == IFSelect_RetDone);
    assert(reader.TransferRoots() > 0);
    const TopoDS_Shape reimported = reader.OneShape();
    assert(!reimported.IsNull() && BRepCheck_Analyzer(reimported).IsValid() == Standard_True);
    const double reimpVol = SurfaceBRepOps::computeVolumeMm3(reimported);
    const double stepRelVolErr = std::abs(reimpVol - origSolidVol) / origSolidVol;
    std::cout << "  STEP Solid round-trip relVolErr = " << stepRelVolErr << " (< 1e-6)" << std::endl;
    assert(stepRelVolErr < 1e-6);

    // 7. STEP Q3 SurfaceShell: Solid-only blocks with ERR_STEP_SHELL_BLOCKED_SOLID_ONLY; allowSurfaceShells emits WARN_STEP_CONTAINS_SURFACE_SHELL
    PartDocument shellDoc;
    auto openSubd = std::make_unique<SubDSurfaceFeature>(shellDoc.nextObjectId());
    openSubd->setName(QStringLiteral("OpenFairingShell"));
    openSubd->setCage(SubDCage::makeCurvedOpenPatch(120.0, 120.0, 4, 4, 15.0));
    openSubd->setKeepOpenShell(true);
    shellDoc.addFeature(std::move(openSubd));
    shellDoc.recompute();
    assert(shellDoc.bodyRegistry().activeCount() == 1);
    assert(shellDoc.bodyRegistry().activeBodies().front().kind == BodyKind::SurfaceShell);

    StepExportOptions solidOnlyOpts;
    solidOnlyOpts.allowSurfaceShells = false;
    const StepExportResult blockedShell = StepPartExporter::exportDocumentToBytes(shellDoc, solidOnlyOpts);
    assert(!blockedShell.ok);
    assert(blockedShell.errorCode == QLatin1String("ERR_STEP_SHELL_BLOCKED_SOLID_ONLY"));

    StepExportOptions allowShellOpts;
    allowShellOpts.allowSurfaceShells = true;
    QByteArray shellStepBytes;
    const StepExportResult okShell = StepPartExporter::exportDocumentToBytes(shellDoc, allowShellOpts, &shellStepBytes);
    assert(okShell.ok && okShell.exportedShellCount == 1);
    assert(okShell.warningCode == QLatin1String("WARN_STEP_CONTAINS_SURFACE_SHELL"));
    assert(!shellStepBytes.isEmpty());
    // Re-import exported SurfaceShell STEP via STEPControl_Reader to prove TopAbs_SHELL + BRepCheck Valid!
    {
        const QString shellStepPath = tmpDir.filePath(QStringLiteral("fairing_open_shell.step"));
        QFile ssf(shellStepPath);
        assert(ssf.open(QIODevice::WriteOnly));
        ssf.write(shellStepBytes);
        ssf.close();
        STEPControl_Reader shellReader;
        assert(shellReader.ReadFile(shellStepPath.toLocal8Bit().constData()) == IFSelect_RetDone);
        assert(shellReader.TransferRoots() > 0);
        const TopoDS_Shape reimpShell = shellReader.OneShape();
        assert(!reimpShell.IsNull() && BRepCheck_Analyzer(reimpShell).IsValid() == Standard_True);
        TopExp_Explorer shExp(reimpShell, TopAbs_SHELL);
        assert(shExp.More() == Standard_True);
    }
    std::cout << "  STEP Q3 Shell: blocked=" << blockedShell.errorCode.toStdString()
              << " allowedWarn=" << okShell.warningCode.toStdString() << " (STEPControl_Reader shell valid)" << std::endl;

    // 8. GB-SF-NEG-06 Cache: crafted 70 MiB zip-bomb (forged 4-byte header) + 1-byte SHA tamper
    {
        QJsonObject bombJson = jsonOn;
        QJsonArray feats = bombJson.value(QStringLiteral("features")).toArray();
        for (int i = 0; i < feats.size(); ++i) {
            QJsonObject fo = feats[i].toObject();
            if (fo.value(QStringLiteral("type")).toString() == QLatin1String("SubDSurfaceFeature")) {
                fo[QStringLiteral("cachedBrepZ")] = makeCraftedZipBombBase64(70ULL * 1024ULL * 1024ULL);
                feats[i] = fo;
            }
        }
        bombJson[QStringLiteral("features")] = feats;

        CadWorkspaceDocument bombWs;
        QString bErr;
        assert(bombWs.deserializeFromJson(bombJson, QString(), &bErr));
        assert(hasWarningContaining(bombWs.lastLoadWarnings(), QStringLiteral("ERR_CACHE_CORRUPT_OR_ZIPBOMB")));
        const auto* bSubd = dynamic_cast<const SubDSurfaceFeature*>(bombWs.partDocument().feature(subdPtr->id()));
        assert(bSubd != nullptr && bSubd->isValid() && !bSubd->lastRecomputeUsedCache());
        std::cout << "  GB-SF-NEG-06 Zip-Bomb (70 MiB forged header): blocked & rebuilt cleanly, warn="
                  << bombWs.lastLoadWarnings().front().toStdString() << std::endl;
    }
    {
        QJsonObject shaJson = jsonOn;
        QJsonArray feats = shaJson.value(QStringLiteral("features")).toArray();
        for (int i = 0; i < feats.size(); ++i) {
            QJsonObject fo = feats[i].toObject();
            if (fo.value(QStringLiteral("type")).toString() == QLatin1String("SubDSurfaceFeature")) {
                QString sha = fo.value(QStringLiteral("cageSha256")).toString();
                assert(!sha.isEmpty());
                sha[0] = (sha[0] == QLatin1Char('a')) ? QLatin1Char('b') : QLatin1Char('a');
                fo[QStringLiteral("cageSha256")] = sha;
                feats[i] = fo;
            }
        }
        shaJson[QStringLiteral("features")] = feats;

        CadWorkspaceDocument shaWs;
        QString sErr;
        assert(shaWs.deserializeFromJson(shaJson, QString(), &sErr));
        assert(hasWarningContaining(shaWs.lastLoadWarnings(), QStringLiteral("ERR_CACHE_CORRUPT_OR_ZIPBOMB")));
        const auto* sSubd = dynamic_cast<const SubDSurfaceFeature*>(shaWs.partDocument().feature(subdPtr->id()));
        assert(sSubd != nullptr && sSubd->isValid() && !sSubd->lastRecomputeUsedCache());
        std::cout << "  GB-SF-NEG-06 SHA-256 tamper: detected & rebuilt cleanly" << std::endl;
    }
    // Small < 64 KiB > 100x ratio zip-bomb (48 KiB zeros compresses to ~100 bytes -> > 400x!)
    {
        QJsonObject smallBombJson = jsonOn;
        QJsonArray feats = smallBombJson.value(QStringLiteral("features")).toArray();
        for (int i = 0; i < feats.size(); ++i) {
            QJsonObject fo = feats[i].toObject();
            if (fo.value(QStringLiteral("type")).toString() == QLatin1String("SubDSurfaceFeature")) {
                fo[QStringLiteral("cachedBrepZ")] = makeCraftedZipBombBase64(48ULL * 1024ULL);
                feats[i] = fo;
            }
        }
        smallBombJson[QStringLiteral("features")] = feats;
        CadWorkspaceDocument sbWs;
        QString sbErr;
        assert(sbWs.deserializeFromJson(smallBombJson, QString(), &sbErr));
        assert(hasWarningContaining(sbWs.lastLoadWarnings(), QStringLiteral("ERR_CACHE_CORRUPT_OR_ZIPBOMB")));
        const auto* sbSubd = dynamic_cast<const SubDSurfaceFeature*>(sbWs.partDocument().feature(subdPtr->id()));
        assert(sbSubd != nullptr && sbSubd->isValid() && !sbSubd->lastRecomputeUsedCache());
        std::cout << "  GB-SF-NEG-06 Small <64KiB 400x Zip-Bomb: blocked & rebuilt cleanly" << std::endl;
    }
    // Tampered/empty cachedFaceProvenance while cachedBrepZ & SHA remain valid -> MUST warn & rebuild!
    {
        QJsonObject provJson = jsonOn;
        QJsonArray feats = provJson.value(QStringLiteral("features")).toArray();
        for (int i = 0; i < feats.size(); ++i) {
            QJsonObject fo = feats[i].toObject();
            if (fo.value(QStringLiteral("type")).toString() == QLatin1String("SubDSurfaceFeature")) {
                fo[QStringLiteral("cachedFaceProvenance")] = QJsonArray{};
                feats[i] = fo;
            }
        }
        provJson[QStringLiteral("features")] = feats;
        CadWorkspaceDocument pvWs;
        QString pvErr;
        assert(pvWs.deserializeFromJson(provJson, QString(), &pvErr));
        assert(hasWarningContaining(pvWs.lastLoadWarnings(), QStringLiteral("ERR_CACHE_CORRUPT_OR_ZIPBOMB")));
        const auto* pvSubd = dynamic_cast<const SubDSurfaceFeature*>(pvWs.partDocument().feature(subdPtr->id()));
        assert(pvSubd != nullptr && pvSubd->isValid() && !pvSubd->lastRecomputeUsedCache());
        assert(static_cast<int>(pvSubd->faceProvenance().size()) > 0);
        std::cout << "  GB-SF-NEG-06 Corrupt cachedFaceProvenance: detected & rebuilt cleanly" << std::endl;
    }
    // Tampered canonicalTypeId on cached SubDSurfaceFeature MUST NOT be silently skipped!
    {
        QJsonObject badTypeJson = jsonOn;
        QJsonArray feats = badTypeJson.value(QStringLiteral("features")).toArray();
        for (int i = 0; i < feats.size(); ++i) {
            QJsonObject fo = feats[i].toObject();
            if (fo.value(QStringLiteral("type")).toString() == QLatin1String("SubDSurfaceFeature")) {
                fo[QStringLiteral("canonicalTypeId")] = QStringLiteral("solid.extrude");
                feats[i] = fo;
            }
        }
        badTypeJson[QStringLiteral("features")] = feats;
        CadWorkspaceDocument btWs;
        QString btErr;
        assert(!btWs.deserializeFromJson(badTypeJson, QString(), &btErr));
        assert(btErr.contains(QStringLiteral("Mismatched canonicalTypeId")));
    }

    std::cout << "  SurfacePersistenceAndStepTest PASS" << std::endl;
}

void runSessionLifecycleAndOracleTests()
{
    std::cout << "[SF-S3-6] GB-SF-09/NEG-05 Trim+SplitPanels + Undo Hooks + WARN_MISSING_TOPOREF Re-attach + 5 VerifierLoop Oracles..." << std::endl;

    // 1. Master Shell -> SurfaceTrimFeature (analytic circle cutout) -> SplitPanelsFeature (panelUid + SubDPanelSeamWall)
    PartDocument doc;
    SubDCage masterCage = SubDCage::makeCurvedOpenPatch(200.0, 160.0, 6, 6, 15.0);
    ThickenOptions tOpts;
    tOpts.thicknessMm = 2.5;
    tOpts.inward = true;
    tOpts.rimProfile = RimProfile::SoftBevel;

    auto subd = std::make_unique<SubDSurfaceFeature>(doc.nextObjectId());
    subd->setName(QStringLiteral("MasterFairing"));
    subd->setCage(masterCage);
    subd->setThickenEnabled(true);
    subd->setThickenOptions(tOpts);
    SubDSurfaceFeature* subdPtr = subd.get();
    doc.addFeature(std::move(subd));

    // Analytic circle cutout sketch (radius 18 mm centered at (-50, 0)) -> RemoveSelected cuts a round headlamp opening
    Sketch* trimSk = doc.addSketch(TubeCAD::Geometry::Plane::XY());
    trimSk->setName(QStringLiteral("HeadlampTrimSketch"));
    trimSk->addCircle(-50.0, 0.0, 18.0);

    auto trimFeat = std::make_unique<SurfaceTrimFeature>(doc.nextObjectId());
    trimFeat->setName(QStringLiteral("HeadlampTrim"));
    trimFeat->setTargetBody(subdPtr);
    trimFeat->setTrimSketch(trimSk);
    trimFeat->setTrimAction(TrimActionMode::RemoveSelected);
    SurfaceTrimFeature* trimPtr = trimFeat.get();
    doc.addFeature(std::move(trimFeat));

    // SplitPanels sketch: straight line along X = +10 from Y = -120 to Y = +120
    Sketch* splitSk = doc.addSketch(TubeCAD::Geometry::Plane::XY());
    splitSk->setName(QStringLiteral("PanelSplitSketch"));
    splitSk->addLine(10.0, -120.0, 10.0, 120.0);

    auto splitFeat = std::make_unique<SplitPanelsFeature>(doc.nextObjectId());
    splitFeat->setName(QStringLiteral("SplitFrontRear"));
    splitFeat->setTargetBody(trimPtr);
    splitFeat->setSplitSketch(splitSk);
    splitFeat->setPanelGapMm(4.0);
    splitFeat->setCornerJoinStyle(CornerJoinStyle::Round);
    SplitPanelsFeature* splitPtr = splitFeat.get();
    doc.addFeature(std::move(splitFeat));
    doc.recompute();

    assert(subdPtr->isValid() && trimPtr->isValid() && splitPtr->isValid());
    assert(splitPtr->panels().size() == 2);
    assert(doc.bodyRegistry().activeCount() == 2);
    const uint64_t uid0Before = splitPtr->panels()[0].panelUid;
    const uint64_t uid1Before = splitPtr->panels()[1].panelUid;
    assert(uid0Before > 0 && uid1Before > 0 && uid0Before != uid1Before);

    // Check TopoRole::SubDPanelSeamWall & instanceIndex == panelUid in SplitPanelsFeature history
    int seamWallCount = 0;
    for (const auto& p : splitPtr->panels()) {
        for (const auto& sf : p.seamWallFaces) {
            SemanticFaceKey key;
            if (splitPtr->shapeHistory()->findFaceKey(TopoDS::Face(sf), key) &&
                key.role == TopoRole::SubDPanelSeamWall &&
                key.instanceIndex == static_cast<int>(p.panelUid)) {
                seamWallCount++;
            }
        }
    }
    assert(seamWallCount >= 2);

    // Edit Master Shell bulge +5 mm -> panelUid MUST remain 100% stable!
    subdPtr->setCage(SubDCage::makeCurvedOpenPatch(200.0, 160.0, 6, 6, 20.0));
    doc.markDirty(subdPtr->id());
    doc.recompute();
    assert(splitPtr->isValid() && splitPtr->panels().size() == 2);
    assert(splitPtr->findPanelByUid(uid0Before) != nullptr);
    assert(splitPtr->findPanelByUid(uid1Before) != nullptr);
    std::cout << "  GB-SF-09 Trim + SplitPanels: 2 panels, stable UIDs={" << uid0Before << "," << uid1Before
              << "}, seamWalls=" << seamWallCount << std::endl;

    // Lifecycle hooks: sketch protection + detach/restore undo slots 17-18
    assert(doc.isSketchUsedByFeature(trimSk));
    assert(doc.isSketchUsedByFeature(splitSk));
    assert(!doc.removeSketch(splitSk));

    DetachedFeatureRecord detached = doc.detachFeatureForUndo(trimPtr->id());
    assert(detached.feature != nullptr);
    assert(splitPtr->targetBody() == nullptr);
    assert(doc.restoreDetachedFeature(std::move(detached)));
    assert(splitPtr->targetBody() == trimPtr);
    assert(splitPtr->isValid() && doc.bodyRegistry().activeCount() == 2);

    // Async generation commit guard
    const uint64_t oldGen = subdPtr->generationId();
    const uint64_t newGen = subdPtr->bumpGenerationId();
    BRepConversionResult dummyRes;
    dummyRes.ok = true;
    dummyRes.shape = subdPtr->shape();
    dummyRes.isSolid = true;
    dummyRes.isBRepValid = true;
    dummyRes.faceProvenance = subdPtr->faceProvenance();
    assert(!subdPtr->commitAsyncResult(oldGen, dummyRes, subdPtr->computeCageSha256()));
    assert(subdPtr->commitAsyncResult(newGen, dummyRes, subdPtr->computeCageSha256()));

    // 2. GB-SF-NEG-05: Incomplete split line -> ERR_SPLIT_CURVE_INCOMPLETE + 3D open endpoints
    Sketch* shortSk = doc.addSketch(TubeCAD::Geometry::Plane::XY());
    shortSk->addLine(0.0, -30.0, 0.0, 30.0); // stops strictly inside the 160 mm wide shell!
    auto badSplit = std::make_unique<SplitPanelsFeature>(doc.nextObjectId());
    badSplit->setTargetBody(subdPtr);
    badSplit->setSplitSketch(shortSk);
    SplitPanelsFeature* badSplitPtr = badSplit.get();
    doc.addFeature(std::move(badSplit));
    doc.recompute();
    assert(!badSplitPtr->isValid());
    assert(badSplitPtr->diagnosticCode() == QLatin1String("ERR_SPLIT_CURVE_INCOMPLETE"));
    assert(!badSplitPtr->openEndpointLocations3D().empty());
    std::cout << "  GB-SF-NEG-05 Incomplete split: code=" << badSplitPtr->diagnosticCode().toStdString()
              << " openEndpoints=" << badSplitPtr->openEndpointLocations3D().size() << std::endl;

    // 2b. Regression: T-junction segment chaining order-independence & smooth SketchArc sampling (>= 12 steps)
    {
        PartDocument tjDoc;
        Sketch* tj1 = tjDoc.addSketch(TubeCAD::Geometry::Plane::XY());
        tj1->addLine(-120.0, 0.0, 0.0, 0.0); // arm1
        tj1->addLine(0.0, 0.0, 0.0, -100.0); // stem inserted BETWEEN arm1 and arm2!
        tj1->addLine(0.0, 0.0, 120.0, 0.0);  // arm2
        ProjectionPlaneFrame pf1;
        std::vector<SketchCurve2D> c1;
        assert(SurfaceTrimFeature::extractProjectionCurvesFromSketch(*tj1, pf1, c1));
        assert(c1.size() == 2ULL);
        // One curve MUST be straight crossbar (-120,0)->(120,0) (all y == 0), other stem (0,0)->(0,-100) (all x == 0)!
        bool hasCrossbar = false, hasStem = false;
        for (const auto& cv : c1) {
            bool allY0 = true, allX0 = true;
            for (const auto& p : cv.points) {
                if (std::abs(p.y()) > 1e-6) allY0 = false;
                if (std::abs(p.x()) > 1e-6) allX0 = false;
            }
            if (allY0 && (cv.points.front() - cv.points.back()).norm() > 200.0) hasCrossbar = true;
            if (allX0 && (cv.points.front() - cv.points.back()).norm() > 80.0) hasStem = true;
        }
        assert(hasCrossbar && hasStem);

        // Reverse order: [stem, arm1, arm2] MUST produce identical crossbar + stem!
        Sketch* tj2 = tjDoc.addSketch(TubeCAD::Geometry::Plane::XY());
        tj2->addLine(0.0, -100.0, 0.0, 0.0);
        tj2->addLine(0.0, 0.0, -120.0, 0.0);
        tj2->addLine(0.0, 0.0, 120.0, 0.0);
        ProjectionPlaneFrame pf2;
        std::vector<SketchCurve2D> c2;
        assert(SurfaceTrimFeature::extractProjectionCurvesFromSketch(*tj2, pf2, c2));
        assert(c2.size() == 2ULL);

        // 90-deg SketchArc sampling MUST yield >= 13 points (>= 12 segments -> smooth B-Spline threshold)
        Sketch* arcSk = tjDoc.addSketch(TubeCAD::Geometry::Plane::XY());
        auto* pCenter = arcSk->addPoint(0.0, 0.0);
        auto* pStart = arcSk->addPoint(40.0, 0.0);
        auto* pEnd = arcSk->addPoint(0.0, 40.0);
        arcSk->addArc(pCenter, pStart, pEnd);
        ProjectionPlaneFrame pfArc;
        std::vector<SketchCurve2D> cArc;
        assert(SurfaceTrimFeature::extractProjectionCurvesFromSketch(*arcSk, pfArc, cArc));
        assert(cArc.size() == 1ULL && cArc.front().points.size() >= 13ULL);
        std::cout << "  T-junction chaining & smooth SketchArc (" << cArc.front().points.size() << " pts) PASS" << std::endl;
    }

    // 3. WARN_MISSING_TOPOREF isolation & reattachFeatureReference(...)
    PartDocument refDoc;
    SubDCage padCage = SubDCage::makeCurvedOpenPatch(200.0, 200.0, 8, 8, 12.0);
    const std::vector<int> padIdx = {3 * 8 + 3, 3 * 8 + 4, 4 * 8 + 3, 4 * 8 + 4};
    FlattenOptions pfOpts;
    pfOpts.tagAsSubDFlatPad = true;
    assert(SubDTopologyOps::flattenToPlane(padCage, padIdx, pfOpts).ok);

    auto padSubd = std::make_unique<SubDSurfaceFeature>(refDoc.nextObjectId());
    padSubd->setCage(padCage);
    padSubd->setThickenEnabled(true);
    padSubd->setThickenOptions(tOpts);
    SubDSurfaceFeature* padSubdPtr = padSubd.get();
    refDoc.addFeature(std::move(padSubd));
    refDoc.recompute();

    TopoDS_Face padFace;
    TopTools_IndexedMapOfShape pMap;
    TopExp::MapShapes(padSubdPtr->shape(), TopAbs_FACE, pMap);
    for (int i = 1; i <= pMap.Extent(); ++i) {
        const TopoDS_Face f = TopoDS::Face(pMap(i));
        SemanticFaceKey k;
        if (padSubdPtr->shapeHistory()->findFaceKey(f, k) && k.role == TopoRole::SubDFlatPad) {
            padFace = f;
            break;
        }
    }
    assert(!padFace.IsNull());
    HoleHostSupport pSup;
    TubeCAD::Geometry::Plane pPln;
    assert(HoleWizardHostOps::captureHostSupport(
        *padSubdPtr, refDoc.bodyRegistry().activeBodies().front().bodyId, padFace, pSup, pPln));

    auto refHole = std::make_unique<HoleWizardFeature>(refDoc.nextObjectId());
    refHole->setTargetBody(padSubdPtr);
    refHole->setBoltSize(QStringLiteral("M8"));
    refHole->setCustomDiameter(8.5);
    refHole->setThroughAll(true);
    refHole->setPositionMode(HolePositionMode::FaceUV);
    refHole->setHostSupport(pSup);
    refHole->setLocalUVPositions({Eigen::Vector2d(0.0, 0.0)});
    HoleWizardFeature* refHolePtr = refHole.get();
    refDoc.addFeature(std::move(refHole));
    refDoc.recompute();
    assert(refHolePtr->isValid() && refDoc.missingTopoRefFeatures().empty());

    // Replace cage with a purely curved cage (SubDFlatPad gone!) -> MUST isolate WARN_MISSING_TOPOREF while parent stays Active!
    SubDCage curvedNoPad = SubDCage::makeCurvedOpenPatch(200.0, 200.0, 8, 8, 25.0);
    padSubdPtr->setCage(curvedNoPad);
    refDoc.markDirty(padSubdPtr->id());
    refDoc.recompute();
    assert(padSubdPtr->isValid() && padSubdPtr->hasShape());
    assert(!refHolePtr->isValid());
    const auto missingIds = refDoc.missingTopoRefFeatures();
    assert(std::find(missingIds.begin(), missingIds.end(), refHolePtr->id()) != missingIds.end());
    assert(refDoc.bodyRegistry().activeCount() == 1); // parent untouched!

    // Restore a flat pad on a different location and call reattachFeatureReference(...)
    SubDCage newPadCage = SubDCage::makeCurvedOpenPatch(200.0, 200.0, 8, 8, 12.0);
    assert(SubDTopologyOps::flattenToPlane(newPadCage, {2 * 8 + 2, 2 * 8 + 3, 3 * 8 + 2, 3 * 8 + 3}, pfOpts).ok);
    padSubdPtr->setCage(newPadCage);
    refDoc.markDirty(padSubdPtr->id());
    refDoc.recompute();

    TopoDS_Face newPadFace;
    TopTools_IndexedMapOfShape npMap;
    TopExp::MapShapes(padSubdPtr->shape(), TopAbs_FACE, npMap);
    for (int i = 1; i <= npMap.Extent(); ++i) {
        const TopoDS_Face f = TopoDS::Face(npMap(i));
        SemanticFaceKey k;
        if (padSubdPtr->shapeHistory()->findFaceKey(f, k) && k.role == TopoRole::SubDFlatPad) {
            newPadFace = f;
            break;
        }
    }
    assert(!newPadFace.IsNull());
    assert(refDoc.reattachFeatureReference(refHolePtr->id(), padSubdPtr->id(), newPadFace));
    assert(refHolePtr->isValid() && refHolePtr->hasShape());
    assert(refDoc.missingTopoRefFeatures().empty());
    std::cout << "  WARN_MISSING_TOPOREF isolation & reattachFeatureReference PASS" << std::endl;

    // 4. VerifierLoopSurfaceOracles (all 5 Oracles: SurfaceBRepValid, SubDSelfIntersect, OuterSkinUntouched, DraftUndercut, KeepOut)
    VerifyOptions vOpts;

    // Oracle 1: SurfaceBRepValid on open SurfaceShell
    {
        CadWorkspaceDocument shellWs;
        auto os = std::make_unique<SubDSurfaceFeature>(shellWs.partDocument().nextObjectId());
        os->setCage(SubDCage::makeCurvedOpenPatch(120.0, 120.0, 4, 4, 15.0));
        os->setKeepOpenShell(true);
        shellWs.partDocument().addFeature(std::move(os));
        shellWs.partDocument().recompute();
        const SandboxVerifyReport rep = VerifierLoop::evaluateWorkspace(shellWs, vOpts);
        assert(rep.geometryValid);
        assert(!hasDiagCode(rep, QStringLiteral("ERR_BREP_CONVERT_INVALID")));
    }

    // Oracle 2: SubDSelfIntersect on folded cage
    {
        CadWorkspaceDocument foldWs;
        SubDCage folded = SubDCage::makePlaneGrid(100.0, 100.0, 4, 4);
        // Push center vertex violently across neighbor face -> guaranteed 1-ring fold!
        folded.vertices()[2 * 5 + 2].x() += 60.0;
        auto fs = std::make_unique<SubDSurfaceFeature>(foldWs.partDocument().nextObjectId());
        fs->setCage(folded);
        fs->setKeepOpenShell(true);
        foldWs.partDocument().addFeature(std::move(fs));
        foldWs.partDocument().recompute();
        const SandboxVerifyReport rep = VerifierLoop::evaluateWorkspace(foldWs, vOpts);
        assert(!rep.geometryValid);
        assert(hasDiagCode(rep, QStringLiteral("ERR_SUBD_SELF_INTERSECT")));
    }

    // Oracle 3: OuterSkinUntouched on breaching thin fairing boss
    {
        CadWorkspaceDocument breachWs;
        auto ts = std::make_unique<SubDSurfaceFeature>(breachWs.partDocument().nextObjectId());
        ts->setCage(SubDCage::makePlaneGrid(120.0, 120.0, 4, 4));
        ThickenOptions th;
        th.thicknessMm = 0.50;
        th.inward = true;
        ts->setThickenEnabled(true);
        ts->setThickenOptions(th);
        SubDSurfaceFeature* tsPtr = ts.get();
        breachWs.partDocument().addFeature(std::move(ts));
        Sketch* bsk = breachWs.partDocument().addSketch(
            TubeCAD::Geometry::Plane(TubeCAD::Geometry::Point3(0, 0, -20),
                                     TubeCAD::Geometry::Vector3(0, 0, 1),
                                     TubeCAD::Geometry::Vector3(1, 0, 0)));
        bsk->addCircle(0.0, 0.0, 6.0);
        auto bExt = std::make_unique<ExtrudeFeature>(breachWs.partDocument().nextObjectId());
        bExt->setSketch(bsk);
        bExt->setDirectionMode(ExtrudeDirection::UpToBody);
        bExt->setMergeResult(true);
        bExt->setMergeTargetFeature(tsPtr);
        bExt->setUpToBodyEmbed(0.40);
        bExt->setEnforceOuterSkinUntouched(true);
        breachWs.partDocument().addFeature(std::move(bExt));
        breachWs.partDocument().recompute();
        const SandboxVerifyReport rep = VerifierLoop::evaluateWorkspace(breachWs, vOpts);
        assert(!rep.geometryValid);
        assert(hasDiagCode(rep, QStringLiteral("ERR_BOSS_BREACHED_OUTER_SKIN")));
    }

    // Oracle 4: DraftUndercut on closed box with vertical/underhanging bottom faces (pull +Z)
    {
        CadWorkspaceDocument draftWs;
        auto ds = std::make_unique<SubDSurfaceFeature>(draftWs.partDocument().nextObjectId());
        ds->setCage(SubDCage::makeBox(80.0, 80.0, 40.0, 2, 2, 2));
        SurfaceDraftCheckConfig dcfg;
        dcfg.enabled = true;
        dcfg.pullDir = Eigen::Vector3d::UnitZ();
        dcfg.minDraftDeg = 2.0;
        ds->setDraftCheckConfig(dcfg);
        draftWs.partDocument().addFeature(std::move(ds));
        draftWs.partDocument().recompute();
        const SandboxVerifyReport rep = VerifierLoop::evaluateWorkspace(draftWs, vOpts);
        assert(rep.geometryValid);
        assert(hasDiagCode(rep, QStringLiteral("WARN_DRAFT_UNDERCUT")));
    }

    // Oracle 5: KeepOut with WheelArchParams collision vs cleared
    {
        WheelArchParams wParams;
        wParams.wheelbaseMm = 2600.0;
        wParams.trackFrontMm = 1580.0;
        wParams.hubZMm = 340.0;
        wParams.tireOdMm = 680.0;
        wParams.tireWidthMm = 245.0;
        wParams.bumpMm = 90.0;
        wParams.reboundMm = 70.0;
        wParams.frontSteerDeg = 35.0;

        // Place fairing patch right inside FL wheel envelope (+1300, +790, +340) -> ERR_KEEPOUT_COLLISION!
        CadWorkspaceDocument hitWs;
        SubDCage hitCage = SubDCage::makePlaneGrid(300.0, 300.0, 4, 4);
        for (auto& v : hitCage.vertices()) v += Eigen::Vector3d(1300.0, 790.0, 340.0);
        auto hs = std::make_unique<SubDSurfaceFeature>(hitWs.partDocument().nextObjectId());
        hs->setCage(hitCage);
        hs->setKeepOpenShell(true);
        hs->setWheelArchParams(wParams);
        hitWs.partDocument().addFeature(std::move(hs));
        hitWs.partDocument().recompute();
        const SandboxVerifyReport hitRep = VerifierLoop::evaluateWorkspace(hitWs, vOpts);
        assert(hasDiagCode(hitRep, QStringLiteral("ERR_KEEPOUT_COLLISION")));

        // Raise fairing patch cleanly above wheel bump (+1300, +790, +900) -> 0 KeepOut collision!
        CadWorkspaceDocument clearWs;
        SubDCage clearCage = SubDCage::makePlaneGrid(300.0, 300.0, 4, 4);
        for (auto& v : clearCage.vertices()) v += Eigen::Vector3d(1300.0, 790.0, 900.0);
        auto cs = std::make_unique<SubDSurfaceFeature>(clearWs.partDocument().nextObjectId());
        cs->setCage(clearCage);
        cs->setKeepOpenShell(true);
        cs->setWheelArchParams(wParams);
        clearWs.partDocument().addFeature(std::move(cs));
        clearWs.partDocument().recompute();
        const SandboxVerifyReport clearRep = VerifierLoop::evaluateWorkspace(clearWs, vOpts);
        assert(clearRep.geometryValid);
        assert(!hasDiagCode(clearRep, QStringLiteral("ERR_KEEPOUT_COLLISION")));
    }

    // Oracle 5b: Explicit KeepOutRefs (TubeFrameMember + solid ExtrudeFeature, WITHOUT wheelArchParams!)
    {
        CadWorkspaceDocument refKoWs;
        TubeCAD::TubeCore::CutWeldMemberSpec tubeSpec;
        tubeSpec.name = QStringLiteral("FrameRail");
        tubeSpec.startPoint = {-100.0, 0.0, 0.0};
        tubeSpec.endPoint = {100.0, 0.0, 0.0};
        tubeSpec.outerDiameterMm = 32.0;
        tubeSpec.wallThicknessMm = 2.5;
        const int tubeId = refKoWs.tubeAssembly().addCutWeldMember(tubeSpec);
        assert(tubeId > 0);

        SubDCage hitTubeCage = SubDCage::makePlaneGrid(120.0, 120.0, 4, 4);
        for (auto& v : hitTubeCage.vertices()) v.z() = 0.0; // passes straight through Ø32 tube center!
        auto ks = std::make_unique<SubDSurfaceFeature>(refKoWs.partDocument().nextObjectId());
        ks->setCage(hitTubeCage);
        ks->setKeepOpenShell(true);
        ks->setKeepOutRefs({{tubeId, QStringLiteral("FrameRail"), 10.0, true}});
        SubDSurfaceFeature* ksPtr = ks.get();
        refKoWs.partDocument().addFeature(std::move(ks));
        refKoWs.partDocument().recompute();

        const SandboxVerifyReport hitRep = VerifierLoop::evaluateWorkspace(refKoWs, vOpts);
        assert(!hitRep.dfmAllClear && !hitRep.pha1Passed);
        assert(hasDiagCode(hitRep, QStringLiteral("ERR_KEEPOUT_COLLISION")));

        // Lift fairing cleanly to z = +45 mm (clearance = 45 - 16 = 29 mm > 10 mm) -> PASS!
        SubDCage clearTubeCage = SubDCage::makePlaneGrid(120.0, 120.0, 4, 4);
        for (auto& v : clearTubeCage.vertices()) v.z() = 45.0;
        ksPtr->setCage(clearTubeCage);
        refKoWs.partDocument().markDirty(ksPtr->id());
        refKoWs.partDocument().recompute();
        const SandboxVerifyReport clearRep = VerifierLoop::evaluateWorkspace(refKoWs, vOpts);
        assert(clearRep.geometryValid && clearRep.dfmAllClear && clearRep.pha1Passed);
        assert(!hasDiagCode(clearRep, QStringLiteral("ERR_KEEPOUT_COLLISION")));
        assert(!hasDiagCode(clearRep, QStringLiteral("WARN_KEEPOUT_CLEARANCE")));

        // Also test solid ExtrudeFeature KeepOutRef with clearance warning (distance 5 mm < minClearance 12 mm)
        Sketch* obsSk = refKoWs.partDocument().addSketch(
            TubeCAD::Geometry::Plane(TubeCAD::Geometry::Point3(0.0, 0.0, 20.0),
                                     TubeCAD::Geometry::Vector3(0.0, 0.0, 1.0),
                                     TubeCAD::Geometry::Vector3(1.0, 0.0, 0.0)));
        obsSk->addCircle(0.0, 0.0, 20.0);
        auto obsExt = std::make_unique<ExtrudeFeature>(refKoWs.partDocument().nextObjectId());
        obsExt->setName(QStringLiteral("BatteryPack"));
        obsExt->setSketch(obsSk);
        obsExt->setDepth(20.0); // top face at z = 40 mm -> 5 mm below fairing at z = 45 mm (< 12 mm clearance!)
        const int obsId = obsExt->id();
        refKoWs.partDocument().addFeature(std::move(obsExt));
        ksPtr->setKeepOutRefs({{obsId, QStringLiteral("BatteryPack"), 12.0, true}});
        refKoWs.partDocument().recompute();
        const SandboxVerifyReport warnRep = VerifierLoop::evaluateWorkspace(refKoWs, vOpts);
        assert(!warnRep.dfmAllClear && !warnRep.pha1Passed);
        assert(hasDiagCode(warnRep, QStringLiteral("WARN_KEEPOUT_CLEARANCE")));
        std::cout << "  Oracle 5b Explicit KeepOutRefs (TubeFrameMember + Solid ExtrudeFeature) PASS" << std::endl;
    }

    std::cout << "  All 5 VerifierLoopSurfaceOracles PASS!" << std::endl;
    std::cout << "  SurfaceSessionLifecycleTest PASS" << std::endl;
}

} // namespace

int main(int argc, char** argv)
{
    QCoreApplication app(argc, argv);
    bool runPers = true;
    bool runLife = true;
    for (int i = 1; i < argc; ++i) {
        if (std::strcmp(argv[i], "--persistence") == 0) { runPers = true; runLife = false; }
        else if (std::strcmp(argv[i], "--lifecycle") == 0) { runPers = false; runLife = true; }
    }
    if (runPers) runPersistenceAndStepTests();
    if (runLife) runSessionLifecycleAndOracleTests();
    return 0;
}
