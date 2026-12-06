// tests/Unit/test_b4_s1_cutlist_shop_pack.cpp
// Stage B-4 Slice 1 (B4-01): Rotating Calipers FlatPlate metrics, CutListGenerator, ShopPackExporter & PKZIP CRC-32.

#include <TubeCAD/Model/Documents/PartDocument.h>
#include <TubeCAD/Model/Features/ImportedBodyFeature.h>
#include <TubeCAD/Model/Persistence/FlatPlateDxfExporter.h>
#include <TubeCAD/Model/Persistence/StepPartExporter.h>
#include <TubeCAD/TubeCore/CutListGenerator.h>
#include <TubeCAD/TubeCore/ShopPackExporter.h>
#include <TubeCAD/TubeCore/ShopPackZipWriter.h>
#include <TubeCAD/TubeCore/TubeFrameModel.h>

#include <BRepBuilderAPI_Transform.hxx>
#include <BRepPrimAPI_MakeBox.hxx>
#include <BRepPrimAPI_MakeCone.hxx>
#include <gp_Ax1.hxx>
#include <gp_Dir.hxx>
#include <gp_Pnt.hxx>
#include <gp_Trsf.hxx>

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>

#include <cmath>
#include <cstring>
#include <iostream>
#include <memory>

namespace {

int g_failCount = 0;

void check(bool cond, const char* expr, int line)
{
    if (!cond) {
        std::cerr << "[FAIL] line " << line << ": " << expr << "\n";
        ++g_failCount;
    }
}

#define CHECK(expr) check((expr), #expr, __LINE__)

TopoDS_Shape makeRotatedBox(double w, double l, double t, double rotZDeg, double rotXDeg, double tx, double ty, double tz)
{
    TopoDS_Shape box = BRepPrimAPI_MakeBox(w, l, t).Shape();
    gp_Trsf trZ, trX, trT;
    trZ.SetRotation(gp_Ax1(gp_Pnt(0, 0, 0), gp_Dir(0, 0, 1)), rotZDeg * 3.14159265358979323846 / 180.0);
    trX.SetRotation(gp_Ax1(gp_Pnt(0, 0, 0), gp_Dir(1, 0, 0)), rotXDeg * 3.14159265358979323846 / 180.0);
    trT.SetTranslation(gp_Vec(tx, ty, tz));
    gp_Trsf combined = trT * trX * trZ;
    return BRepBuilderAPI_Transform(box, combined, Standard_True).Shape();
}

void addSolidBody(TubeCAD::Model::PartDocument& doc, const QString& name, const TopoDS_Shape& shape)
{
    const int id = doc.nextObjectId();
    auto feat = std::make_unique<TubeCAD::Model::ImportedBodyFeature>(id);
    feat->setName(name);
    feat->setImportedShape(shape);
    CHECK(feat->recompute());
    doc.addFeature(std::move(feat));
    doc.recompute();
}

void testRotatingCalipers45DegGusset()
{
    // 40 x 80 x 5 mm plate rotated 45 deg around Z and 30 deg around X in 3D space
    const TopoDS_Shape tiltedPlate = makeRotatedBox(40.0, 80.0, 5.0, 45.0, 30.0, 120.0, -50.0, 80.0);
    TubeCAD::Model::FlatPlateMetrics pm;
    CHECK(TubeCAD::Model::FlatPlateDxfExporter::analyzeFlatPlateShape(tiltedPlate, pm));
    CHECK(pm.isFlatPlate);
    CHECK(std::abs(pm.thicknessMm - 5.0) < 0.05);
    CHECK(std::abs(pm.blankWidthMm - 40.0) < 0.15);
    CHECK(std::abs(pm.blankLengthMm - 80.0) < 0.15);
    CHECK(std::abs(pm.faceAreaMm2 - 3200.0) < 1.0);
}

void testCutListGroupingAndYbcDecSc004()
{
    TubeCAD::Model::PartDocument doc;
    // Two identical 50 x 90 x 4 mm plates at completely different 3D orientations -> must group Qty=2
    addSolidBody(doc, QStringLiteral("Gusset_Left"), makeRotatedBox(50.0, 90.0, 4.0, 0.0, 0.0, 0.0, 0.0, 0.0));
    addSolidBody(doc, QStringLiteral("Gusset_Right"), makeRotatedBox(50.0, 90.0, 4.0, 45.0, 90.0, 200.0, 50.0, 10.0));
    // Non-flat CNC cone solid -> excluded from DXF plateRows, tracked in nonFlatRows
    addSolidBody(doc, QStringLiteral("CNC_SpindleCone"), BRepPrimAPI_MakeCone(25.0, 10.0, 60.0).Shape());

    TubeCAD::TubeCore::TubeFrameAssembly assembly;
    TubeCAD::TubeCore::BentTubeSpec bent;
    bent.name = QStringLiteral("MainHoop_1");
    bent.role = TubeCAD::TubeCore::TubeRole::MainHoop;
    bent.outerDiameterMm = 48.3;
    bent.wallThicknessMm = 3.0;
    bent.clrMm = 145.0;
    bent.minClampLengthMm = 75.0;
    bent.piPoints = {
        Eigen::Vector3d(0.0, 0.0, 0.0),
        Eigen::Vector3d(0.0, 0.0, 500.0),
        Eigen::Vector3d(600.0, 0.0, 500.0),
        Eigen::Vector3d(600.0, 0.0, 0.0)
    };
    QString err;
    CHECK(assembly.addBentTube(bent, &err) > 0);

    // Two identical 400mm straight CutWeld members -> must group Qty=2, 0 bends, 0 YBC rows
    TubeCAD::TubeCore::CutWeldMemberSpec cw1;
    cw1.name = QStringLiteral("CrossBar_A");
    cw1.startPoint = Eigen::Vector3d(0.0, 100.0, 200.0);
    cw1.endPoint = Eigen::Vector3d(400.0, 100.0, 200.0);
    cw1.outerDiameterMm = 38.0;
    cw1.wallThicknessMm = 2.5;
    CHECK(assembly.addCutWeldMember(cw1, &err) > 0);

    TubeCAD::TubeCore::CutWeldMemberSpec cw2 = cw1;
    cw2.name = QStringLiteral("CrossBar_B");
    cw2.startPoint = Eigen::Vector3d(0.0, 200.0, 200.0);
    cw2.endPoint = Eigen::Vector3d(400.0, 200.0, 200.0);
    CHECK(assembly.addCutWeldMember(cw2, &err) > 0);

    const auto report = TubeCAD::TubeCore::CutListGenerator::generate(&doc, &assembly, 7.85);
    CHECK(report.totalTubeCount == 3);
    CHECK(report.tubeRows.size() == 2); // 1 Bent (Qty=1) + 1 grouped CutWeld (Qty=2)
    bool foundGroupedCutWeld = false;
    bool foundBent = false;
    for (const auto& r : report.tubeRows) {
        if (r.kind == TubeCAD::TubeCore::TubeMemberKind::CutWeldMember) {
            foundGroupedCutWeld = (r.qty == 2 && r.bendCount == 0 && r.clrMm == 0.0 && std::abs(r.cutOrDevLengthMm - 400.0) < 0.1);
        } else {
            foundBent = (r.qty == 1 && r.bendCount == 2 && std::abs(r.clrMm - 145.0) < 0.1);
        }
    }
    CHECK(foundGroupedCutWeld);
    CHECK(foundBent);

    CHECK(report.totalPlateCount == 2);
    CHECK(report.plateRows.size() == 1);
    CHECK(report.plateRows[0].qty == 2);
    CHECK(std::abs(report.plateRows[0].blankWidthMm - 50.0) < 0.15);
    CHECK(std::abs(report.plateRows[0].blankLengthMm - 90.0) < 0.15);
    CHECK(report.nonFlatRows.size() == 1);
    CHECK(report.nonFlatRows[0].name == QLatin1String("CNC_SpindleCone"));
    CHECK(report.grandTotalMassKg > 0.5);

    // Strict DEC-SC-004: YBC CSV must contain BentTube ONLY (0 CutWeld rows)
    const QString ybcCsv = TubeCAD::TubeCore::CutListGenerator::formatYbcTablesCsv(assembly);
    CHECK(ybcCsv.contains(QLatin1String("MainHoop_1")));
    CHECK(!ybcCsv.contains(QLatin1String("CrossBar_A")));
    CHECK(!ybcCsv.contains(QLatin1String("CrossBar_B")));

    // Unified Shop Pack export (Folder + PKZIP archive)
    QTemporaryDir tmpDir;
    CHECK(tmpDir.isValid());
    const QString packDir = tmpDir.filePath(QStringLiteral("ChassisPack"));
    TubeCAD::TubeCore::ShopPackExportOptions opts;
    opts.packName = QStringLiteral("Chassis_B4");
    opts.densityGCm3 = 7.85;
    opts.createZipArchive = true;
    const auto packRes = TubeCAD::TubeCore::ShopPackExporter::exportFabricationPack(&doc, &assembly, packDir, opts);
    CHECK(packRes.ok);
    CHECK(packRes.assemblyBodyCount == 6); // 3 solid bodies + 3 tubes
    CHECK(packRes.tubeStepCount == 3);
    CHECK(packRes.flatPlateDxfCount == 1); // 1 grouped DXF for Qty=2 plates
    CHECK(packRes.bentTubeYbcCount == 1);
    CHECK(packRes.skippedNonFlatCount == 1);
    CHECK(QFileInfo::exists(QDir(packDir).filePath(QStringLiteral("Frame_Assembly.step"))));
    CHECK(QFileInfo::exists(QDir(packDir).filePath(QStringLiteral("YBC_Tables.csv"))));
    CHECK(QFileInfo::exists(QDir(packDir).filePath(QStringLiteral("CutList_BOM.csv"))));
    CHECK(QFileInfo::exists(QDir(packDir).filePath(QStringLiteral("Pack_Manifest.json"))));
    CHECK(QFileInfo::exists(packRes.zipFilePath));

    // Verify Manifest JSON
    QFile mf(QDir(packDir).filePath(QStringLiteral("Pack_Manifest.json")));
    CHECK(mf.open(QIODevice::ReadOnly));
    const QJsonObject mj = QJsonDocument::fromJson(mf.readAll()).object();
    CHECK(mj[QStringLiteral("schema")].toString() == QLatin1String("tubecad.shop_pack.v1"));
    CHECK(mj[QStringLiteral("assemblyBodyCount")].toInt() == 6);
    CHECK(mj[QStringLiteral("skippedNonFlatCount")].toInt() == 1);

    // Verify PKZIP signatures & IEEE CRC-32 test vector ("123456789" -> 0xCBF43926)
    CHECK(TubeCAD::TubeCore::ShopPackZipWriter::crc32("123456789", 9) == 0xCBF43926U);
    QFile zf(packRes.zipFilePath);
    CHECK(zf.open(QIODevice::ReadOnly));
    const QByteArray zBytes = zf.readAll();
    CHECK(zBytes.size() > 200);
    CHECK(zBytes.startsWith(QByteArray("\x50\x4B\x03\x04", 4)));
    CHECK(zBytes.contains(QByteArray("\x50\x4B\x01\x02", 4)));
    CHECK(zBytes.contains(QByteArray("\x50\x4B\x05\x06", 4)));
    CHECK(zBytes.contains("Frame_Assembly.step"));
    CHECK(zBytes.contains("CutList_BOM.csv"));
}

} // namespace

int main(int argc, char** argv)
{
    QCoreApplication app(argc, argv);
    testRotatingCalipers45DegGusset();
    testCutListGroupingAndYbcDecSc004();
    if (g_failCount == 0) {
        std::cout << "[PASS] StageB4CutListShopPackTest (all checks passed)\n";
        return 0;
    }
    std::cerr << "[FAIL] StageB4CutListShopPackTest failed with " << g_failCount << " errors\n";
    return 1;
}
