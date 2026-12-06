#include <core/import/step/StepUnitNormalizer.h>
#include <core/export/StraightTubeStepWriter.h>

#include <BRepAdaptor_Surface.hxx>
#include <BRepPrimAPI_MakeCylinder.hxx>
#include <TopExp_Explorer.hxx>
#include <TopoDS.hxx>
#include <QDir>
#include <QTemporaryDir>

#include <algorithm>
#include <cmath>
#include <iostream>

#define EXPECT_TRUE(c) \
    if (!(c)) { std::cerr << "FAIL " << __LINE__ << ": " #c << std::endl; return 1; }
#define EXPECT_NEAR(a, b, tol) \
    if (std::abs((a) - (b)) > (tol)) { \
        std::cerr << "FAIL " << __LINE__ << ": " << (a) << " vs " << (b) << std::endl; return 1; }

static double maxCylinderRadius(const TopoDS_Shape& shape) {
    double best = 0.0;
    for (TopExp_Explorer e(shape, TopAbs_FACE); e.More(); e.Next()) {
        BRepAdaptor_Surface surface(TopoDS::Face(e.Current()));
        if (surface.GetType() == GeomAbs_Cylinder) {
            best = std::max(best, surface.Cylinder().Radius());
        }
    }
    return best;
}

static bool writeWithUnit(const TopoDS_Shape& shape,
                          const QString& path,
                          const QString& unit) {
    TubeCAD::Export::StepWriteSettings settings;
    settings.unit = unit;
    QStringList warnings;
    return TubeCAD::Export::StraightTubeStepWriter().writeStep(
        shape, {}, path, false, settings, warnings);
}

static int testMmAndInchGiveSameMillimetreGeometry() {
    QTemporaryDir dir;
    EXPECT_TRUE(dir.isValid());

    const TopoDS_Shape millimetreCylinder =
        BRepPrimAPI_MakeCylinder(25.0, 100.0).Shape();

    const QString mmPath = QDir(dir.path()).filePath(QStringLiteral("mm.step"));
    const QString inchPath = QDir(dir.path()).filePath(QStringLiteral("inch.step"));

    EXPECT_TRUE(writeWithUnit(millimetreCylinder, mmPath, QStringLiteral("MM")));
    // OCCT converts the same mm input shape to the requested file unit.
    // Prescaling here would apply the inch conversion twice.
    EXPECT_TRUE(writeWithUnit(millimetreCylinder, inchPath, QStringLiteral("INCH")));

    const TubeCAD::Import::StepUnitNormalizer normalizer;
    const auto mm = normalizer.load(mmPath);
    const auto inch = normalizer.load(inchPath);
    EXPECT_TRUE(mm.success);
    EXPECT_TRUE(inch.success);
    EXPECT_TRUE(mm.detectedUnit == QStringLiteral("MM"));
    EXPECT_TRUE(inch.detectedUnit == QStringLiteral("INCH"));

    EXPECT_NEAR(maxCylinderRadius(mm.shape), 25.0, 0.01);
    EXPECT_NEAR(maxCylinderRadius(inch.shape), 25.0, 0.01);
    return 0;
}

static int testMissingFileFailsCleanly() {
    const auto result = TubeCAD::Import::StepUnitNormalizer().load(
        QStringLiteral("Z:/definitely/missing.step"));
    EXPECT_TRUE(!result.success);
    EXPECT_TRUE(!result.errorMessage.isEmpty());
    EXPECT_TRUE(result.shape.IsNull());
    return 0;
}

int main() {
    if (int result = testMmAndInchGiveSameMillimetreGeometry()) {
        return result;
    }
    if (int result = testMissingFileFailsCleanly()) {
        return result;
    }
    std::cout << "test_step_unit_normalizer OK" << std::endl;
    return 0;
}
