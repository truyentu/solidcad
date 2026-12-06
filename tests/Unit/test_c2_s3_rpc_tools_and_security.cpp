// tests/Unit/test_c2_s3_rpc_tools_and_security.cpp
// C2-S3 TDD Verification: cad.measure (B-Rep/Tube/STL), cad.cut_list_bom (DEC-SC-004),
// cad.export_shop_pack (In-Memory ZIP, TCEX_ZIP fmt=3, Disk), and 6 Host-FS Sandbox Security Vectors.
#include <TubeCAD/Model/Features/ImportedBodyFeature.h>
#include <TubeCAD/Scan/ImmutableRawMesh.h>
#include <TubeCAD/Scan/ScanBvh.h>
#include <TubeCAD/TubeCore/ShopPackZipWriter.h>
#include <TubeCAD/Workspace/BRepTopologyExtractor.h>
#include <TubeCAD/Workspace/SandboxRpcEngine.h>

#include <BRepPrimAPI_MakeBox.hxx>
#include <BRepPrimAPI_MakeSphere.hxx>
#include <gp_Pnt.hxx>

#include <QDir>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonObject>

#include <cmath>
#include <cstring>
#include <iostream>
#include <vector>

using namespace TubeCAD;
using namespace TubeCAD::Model;
using namespace TubeCAD::Scan;
using namespace TubeCAD::TubeCore;
using namespace TubeCAD::Workspace;

namespace {

int g_failures = 0;

void check(bool cond, const char* msg)
{
    if (!cond) {
        std::cerr << "[FAIL] " << msg << "\n";
        ++g_failures;
    }
}

QJsonObject callRpc(SandboxRpcServer& srv, int id, const QString& method, const QJsonObject& params = {})
{
    return srv.handleJsonRpcRequest(QJsonObject{
        {QStringLiteral("jsonrpc"), QStringLiteral("2.0")},
        {QStringLiteral("id"), id},
        {QStringLiteral("method"), method},
        {QStringLiteral("params"), params}
    });
}

std::shared_ptr<const ImmutableRawMesh> makePlanarStlAtZ(float zVal)
{
    // Two triangles forming a 400x400 flat STL floor at Z = zVal
    std::vector<float> verts = {
        -200.f, -200.f, zVal,
         200.f, -200.f, zVal,
         200.f,  200.f, zVal,
        -200.f, -200.f, zVal,
         200.f,  200.f, zVal,
        -200.f,  200.f, zVal
    };
    std::vector<float> norms = {
        0.f, 0.f, 1.f,
        0.f, 0.f, 1.f
    };
    return ImmutableRawMesh::fromTriangleSoup(std::move(verts), std::move(norms));
}

void buildDemoWorkspace(SandboxRpcServer& srv)
{
    auto& ws = srv.workspace();
    // 1. Flat plate B1: [0..80] x [-20..20] x [0..10] (thickness == 10.0 mm)
    auto plate = std::make_unique<ImportedBodyFeature>(ws.partDocument().nextObjectId());
    plate->setName(QStringLiteral("MountPlate"));
    plate->setImportedShape(BRepPrimAPI_MakeBox(gp_Pnt(0, -20, 0), 80.0, 40.0, 10.0).Shape());
    ws.partDocument().addFeature(std::move(plate));

    // 2. Non-flat sphere B2 at (200, 0, 50)
    auto sph = std::make_unique<ImportedBodyFeature>(ws.partDocument().nextObjectId());
    sph->setName(QStringLiteral("MachinedKnob"));
    sph->setImportedShape(BRepPrimAPI_MakeSphere(gp_Pnt(200, 0, 50), 15.0).Shape());
    ws.partDocument().addFeature(std::move(sph));
    ws.partDocument().recompute();

    // 3. Straight RHS CutWeldMember T1 centered at Z = 40 (height = 20 -> bottom face at Z = 30 -> gap to plate top Z=10 is EXACTLY 20.0 mm!)
    CutWeldMemberSpec cw;
    cw.name = QStringLiteral("CrossRhs");
    cw.startPoint = {-40, 0, 40};
    cw.endPoint = {120, 0, 40};
    cw.sectionProfile = TubeSectionProfile::RectangularRhs;
    cw.sectionWidthMm = 40.0;
    cw.sectionHeightMm = 20.0;
    cw.outerDiameterMm = 20.0;
    cw.wallThicknessMm = 2.5;
    cw.alignment = ProfileAlignment::Center;
    QString err;
    check(ws.tubeAssembly().addCutWeldMember(cw, &err) > 0, "Added RHS T1");

    // 4. BentTube T2 (so YBC CSV has strictly 1 BentTube and 0 CutWeld rows per DEC-SC-004!)
    BentTubeSpec bt;
    bt.name = QStringLiteral("MainHoop");
    bt.outerDiameterMm = 38.0;
    bt.wallThicknessMm = 2.5;
    bt.clrMm = 114.0;
    bt.minClampLengthMm = 60.0;
    bt.piPoints = {{0, 200, 0}, {200, 200, 0}, {200, 400, 0}};
    check(ws.tubeAssembly().addBentTube(bt, &err) > 0, "Added BentTube T2");
}

void testToolsListAndMeasure()
{
    SandboxRpcServer srv;
    buildDemoWorkspace(srv);

    // 1. tools/list contains the 3 new tools
    const QJsonObject tl = callRpc(srv, 1, QStringLiteral("tools/list")).value(QStringLiteral("result")).toObject();
    int foundNew = 0;
    for (const auto& tv : tl.value(QStringLiteral("tools")).toArray()) {
        const QString n = tv.toObject().value(QStringLiteral("name")).toString();
        if (n == QLatin1String("cad.measure") || n == QLatin1String("cad.cut_list_bom") ||
            n == QLatin1String("cad.export_shop_pack")) {
            ++foundNew;
        }
    }
    check(foundNew == 3, "tools/list advertises cad.measure, cad.cut_list_bom, cad.export_shop_pack");

    // 2. Measure B1 top & bottom planar faces -> exact 10.00 mm (<= 0.01 mm)
    const auto topo = BRepTopologyExtractor::extract(srv.workspace());
    QString b1Top, b1Bot;
    for (const auto& ent : topo.entities) {
        if (ent.handle != QLatin1String("B1")) continue;
        for (const auto& f : ent.faces) {
            if (f.surfType == QLatin1String("Plane") && f.normalOrAxis.z() > 0.9) b1Top = f.id;
            if (f.surfType == QLatin1String("Plane") && f.normalOrAxis.z() < -0.9) b1Bot = f.id;
        }
    }
    check(!b1Top.isEmpty() && !b1Bot.isEmpty(), "Found B1 top and bottom faces");
    const auto mThick = callRpc(srv, 2, QStringLiteral("cad.measure"), {
        {QStringLiteral("entityA"), b1Top},
        {QStringLiteral("entityB"), b1Bot}
    }).value(QStringLiteral("result")).toObject();
    check(mThick.value(QStringLiteral("valid")).toBool(), "B1 thickness measure valid");
    check(std::abs(mThick.value(QStringLiteral("minDistanceMm")).toDouble() - 10.0) <= 0.01, "B1 thickness == 10.00 mm (<= 0.01 mm)");

    // 3. Measure B1 <-> T1 exact clearance == 20.00 mm (<= 0.01 mm)
    const auto mBT = callRpc(srv, 3, QStringLiteral("cad.measure"), {
        {QStringLiteral("entityA"), QStringLiteral("B1")},
        {QStringLiteral("entityB"), QStringLiteral("T1")}
    }).value(QStringLiteral("result")).toObject();
    check(mBT.value(QStringLiteral("valid")).toBool(), "B1 <-> T1 measure valid");
    check(std::abs(mBT.value(QStringLiteral("minDistanceMm")).toDouble() - 20.0) <= 0.01, "B1 <-> T1 clearance == 20.00 mm (<= 0.01 mm)");

    // 4. Measure single Tube T1 -> length == 160.0 mm
    const auto mT1 = callRpc(srv, 4, QStringLiteral("cad.measure"), {
        {QStringLiteral("entityA"), QStringLiteral("T1")}
    }).value(QStringLiteral("result")).toObject();
    check(std::abs(mT1.value(QStringLiteral("lengthMm")).toDouble() - 160.0) <= 0.01, "Single T1 length == 160.00 mm");

    // 5. STL negative test (no scan loaded) -> ERR_NO_STL_SCAN (E11)
    const auto mNoStl = callRpc(srv, 5, QStringLiteral("cad.measure"), {
        {QStringLiteral("entityA"), QStringLiteral("B1")},
        {QStringLiteral("entityB"), QStringLiteral("STL")}
    });
    check(mNoStl.value(QStringLiteral("error")).toObject().value(QStringLiteral("data")).toObject()
              .value(QStringLiteral("errorCode")).toString() == QLatin1String("ERR_NO_STL_SCAN"),
          "STL measure without scan returns ERR_NO_STL_SCAN");

    // 6. Load planar STL at Z = -15.0 mm -> B1 bottom (Z=0) <-> STL == 15.00 mm (<= 0.01 mm)
    auto mesh = makePlanarStlAtZ(-15.0f);
    auto bvh = ScanBvh::build(mesh);
    srv.workspace().setRawScanResources(mesh, bvh);
    const auto mStl = callRpc(srv, 6, QStringLiteral("cad.measure"), {
        {QStringLiteral("entityA"), QStringLiteral("B1")},
        {QStringLiteral("entityB"), QStringLiteral("STL")}
    }).value(QStringLiteral("result")).toObject();
    check(mStl.value(QStringLiteral("valid")).toBool(), "B1 <-> STL measure valid");
    check(std::abs(mStl.value(QStringLiteral("minDistanceMm")).toDouble() - 15.0) <= 0.01, "B1 <-> STL clearance == 15.00 mm (<= 0.01 mm)");

    // 7. Crop box excluding all STL triangles -> ERR_NO_STL_IN_CROP (E11)
    srv.workspace().scanState().cropActive = true;
    srv.workspace().scanState().cropBox.valid = true;
    srv.workspace().scanState().cropBox.min[0] = 500.f; srv.workspace().scanState().cropBox.min[1] = 500.f; srv.workspace().scanState().cropBox.min[2] = 500.f;
    srv.workspace().scanState().cropBox.max[0] = 600.f; srv.workspace().scanState().cropBox.max[1] = 600.f; srv.workspace().scanState().cropBox.max[2] = 600.f;
    const auto mCrop = callRpc(srv, 7, QStringLiteral("cad.measure"), {
        {QStringLiteral("entityA"), QStringLiteral("B1")},
        {QStringLiteral("entityB"), QStringLiteral("STL")}
    });
    check(mCrop.value(QStringLiteral("error")).toObject().value(QStringLiteral("data")).toObject()
              .value(QStringLiteral("errorCode")).toString() == QLatin1String("ERR_NO_STL_IN_CROP"),
          "STL measure outside active cropBox returns ERR_NO_STL_IN_CROP");
}

void testCutListShopPackAndHostFsGuard()
{
    SandboxRpcServer srv;
    buildDemoWorkspace(srv);

    // 1. cad.cut_list_bom + DEC-SC-004 verification
    const auto bom = callRpc(srv, 10, QStringLiteral("cad.cut_list_bom"), {
        {QStringLiteral("includeCsv"), true}
    }).value(QStringLiteral("result")).toObject();
    check(bom.value(QStringLiteral("totalTubeCount")).toInt() == 2, "BOM reports 2 tubes");
    check(bom.value(QStringLiteral("totalPlateCount")).toInt() == 1, "BOM reports 1 flat plate");
    check(bom.value(QStringLiteral("nonFlatRows")).toArray().size() == 1, "BOM reports 1 non-flat solid");
    check(bom.value(QStringLiteral("grandTotalMassKg")).toDouble() > 0.1, "BOM grandTotalMassKg > 0");
    const QString ybcCsv = bom.value(QStringLiteral("ybcCsv")).toString();
    check(ybcCsv.contains(QLatin1String("MainHoop")) && !ybcCsv.contains(QLatin1String("CrossRhs")),
          "YBC CSV strictly enforces DEC-SC-004 (BentTube only, 0 CutWeld)");

    // 2. cad.export_shop_pack in-memory ZIP (zipBase64 + CRC-32)
    const auto spMem = callRpc(srv, 11, QStringLiteral("cad.export_shop_pack"), {
        {QStringLiteral("packName"), QStringLiteral("MemPack")},
        {QStringLiteral("inMemoryZip"), true},
        {QStringLiteral("includeZipBase64"), true}
    }).value(QStringLiteral("result")).toObject();
    check(spMem.value(QStringLiteral("ok")).toBool() && spMem.value(QStringLiteral("inMemory")).toBool(), "In-memory shop pack succeeds");
    const QByteArray zBytes = QByteArray::fromBase64(spMem.value(QStringLiteral("zipBase64")).toString().toLatin1());
    check(zBytes.size() > 200 && zBytes[0] == 'P' && zBytes[1] == 'K' && zBytes[2] == 3 && zBytes[3] == 4,
          "In-memory ZIP has valid PKZIP header");
    const std::uint32_t actualCrc = ShopPackZipWriter::crc32(zBytes.constData(), static_cast<std::size_t>(zBytes.size()));
    check(spMem.value(QStringLiteral("zipCrc32Hex")).toString() == QStringLiteral("%1").arg(actualCrc, 8, 16, QLatin1Char('0')),
          "In-memory ZIP CRC-32 matches ShopPackZipWriter::crc32");
    check(spMem.value(QStringLiteral("tubeStepCount")).toInt() == 2 && spMem.value(QStringLiteral("flatPlateDxfCount")).toInt() == 1,
          "In-memory pack exported 2 tube STEPs + 1 flat plate DXF");

    // 3. cad.export_shop_pack TCEX_ZIP binary frame (formatEnum == 3)
    const auto spTcex = callRpc(srv, 12, QStringLiteral("cad.export_shop_pack"), {
        {QStringLiteral("inMemoryZip"), true},
        {QStringLiteral("returnBinaryTcex"), true}
    }).value(QStringLiteral("result")).toObject();
    const QByteArray bin = srv.takePendingBinaryAttachment();
    check(spTcex.value(QStringLiteral("hasBinaryAttachment")).toBool() &&
          spTcex.value(QStringLiteral("tcexFormatEnum")).toInt() == 3, "TCEX_ZIP JSON metadata set");
    check(bin.size() > 16, "TCEX_ZIP binary frame non-empty");
    if (bin.size() > 20) {
        TcexHeaderV1 hdr{};
        std::memcpy(&hdr, bin.constData(), sizeof(hdr));
        check(std::memcmp(hdr.magic, "TCEX", 4) == 0 && hdr.version == 1U && hdr.formatEnum == 3U && hdr.rpcRequestId == 12ULL,
              "TCEX_ZIP 16-byte header valid (formatEnum=3, rpcRequestId=12)");
        check(bin[16] == 'P' && bin[17] == 'K' && bin[18] == 3 && bin[19] == 4, "TCEX_ZIP payload starts with PKZIP magic");
    }

    // 4. Unrestricted Desktop disk mode writes real ZIP
    const QString outDir = QDir::current().filePath(QStringLiteral("debug_output/copilot-v2/c2_s3_disk_pack"));
    const auto spDisk = callRpc(srv, 13, QStringLiteral("cad.export_shop_pack"), {
        {QStringLiteral("packName"), QStringLiteral("DiskPack")},
        {QStringLiteral("inMemoryZip"), false},
        {QStringLiteral("outputDir"), outDir}
    }).value(QStringLiteral("result")).toObject();
    check(spDisk.value(QStringLiteral("ok")).toBool() && QFileInfo::exists(spDisk.value(QStringLiteral("zipFilePath")).toString()),
          "Desktop disk shop pack created real ZIP file");

    // 5. Host-FS Sandbox Guard: 6 negative traversal/host-path vectors -> -32000 + ERR_WS_HOST_FS_DISABLED (E10)
    srv.setHostFilesystemRestricted(true, QDir::current().filePath(QStringLiteral("debug_output/copilot-v2/allowed_sandbox")));
    const std::vector<std::pair<QString, QString>> vectors = {
        {QStringLiteral("outputDir"), QStringLiteral("C:/Windows/Temp/evil_pack")},
        {QStringLiteral("outputDir"), QStringLiteral("../../outside_escape")},
        {QStringLiteral("zipOutputPath"), QStringLiteral("C:\\evil_shop.zip")},
        {QStringLiteral("shopPackDir"), QStringLiteral("../escape_dir")},
        {QStringLiteral("exportPath"), QStringLiteral("/etc/passwd")},
        {QStringLiteral("outputPath"), QStringLiteral("C:drive_rel.zip")}
    };
    int reqId = 20;
    for (const auto& [k, v] : vectors) {
        const auto resp = callRpc(srv, reqId++, QStringLiteral("cad.export_shop_pack"), {{k, v}});
        const auto errObj = resp.value(QStringLiteral("error")).toObject();
        const int code = errObj.value(QStringLiteral("code")).toInt(0);
        const QString appCode = errObj.value(QStringLiteral("data")).toObject().value(QStringLiteral("errorCode")).toString();
        check(code == -32000 && appCode == QLatin1String("ERR_WS_HOST_FS_DISABLED"),
              "Host-FS guard blocked traversal/host path vector with -32000 / ERR_WS_HOST_FS_DISABLED");
    }

    // 6. Verify in-memory shop pack STILL succeeds when Host-FS is restricted (Web/WASM default!)
    srv.setHostFilesystemRestricted(true, QString());
    const auto spWeb = callRpc(srv, 30, QStringLiteral("cad.export_shop_pack"), {
        {QStringLiteral("inMemoryZip"), true},
        {QStringLiteral("returnBinaryTcex"), true}
    });
    check(spWeb.value(QStringLiteral("result")).toObject().value(QStringLiteral("ok")).toBool(),
          "In-memory shop pack succeeds even when Host-FS is fully disabled");
}

} // namespace

int main()
{
    testToolsListAndMeasure();
    testCutListShopPackAndHostFsGuard();

    if (g_failures > 0) {
        std::cerr << "[SUMMARY] CopilotV2RpcToolsAndSecurityTest FAILED (" << g_failures << " failures)\n";
        return 1;
    }
    std::cout << "[PASS] CopilotV2RpcToolsAndSecurityTest (all checks passed)\n";
    return 0;
}
