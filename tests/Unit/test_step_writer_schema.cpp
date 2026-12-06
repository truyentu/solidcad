#include <core/export/StraightTubeStepWriter.h>

#include <BRepBuilderAPI_MakeFace.hxx>
#include <Geom_CylindricalSurface.hxx>
#include <TopoDS_Face.hxx>
#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <gp_Ax3.hxx>

#include <cmath>
#include <iostream>

#define EXPECT_TRUE(c) \
    if (!(c)) { std::cerr << "FAIL " << __LINE__ << ": " #c << std::endl; return 1; }

static TopoDS_Shape analyticCylinderFace() {
    Handle(Geom_CylindricalSurface) surface =
        new Geom_CylindricalSurface(
            gp_Ax3(gp_Pnt(0, 0, 0), gp_Dir(1, 0, 0)),
            25.0);
    const TopoDS_Face face = BRepBuilderAPI_MakeFace(
        surface, 0.0, 2.0 * M_PI, 0.0, 100.0, 1.0e-6).Face();
    return TopoDS_Shape(face);
}

static int testSchemaIsPinnedAndSurfaceStaysAnalytic() {
    QTemporaryDir dir;
    EXPECT_TRUE(dir.isValid());
    const QString path = QDir(dir.path()).filePath(QStringLiteral("out.step"));

    TubeCAD::Export::StepWriteSettings settings;
    QStringList warnings;
    TubeCAD::Export::StraightTubeStepWriter writer;
    const bool written = writer.writeStep(
        analyticCylinderFace(), {}, path, false, settings, warnings);
    if (!written) {
        std::cerr << warnings.join(QStringLiteral(" | ")).toStdString() << std::endl;
    }
    EXPECT_TRUE(written);

    QFile file(path);
    EXPECT_TRUE(file.open(QIODevice::ReadOnly | QIODevice::Text));
    const QString text = QString::fromLatin1(file.readAll());
    EXPECT_TRUE(text.contains(QStringLiteral("AUTOMOTIVE_DESIGN")));
    EXPECT_TRUE(text.contains(QStringLiteral("10303 214")));
    EXPECT_TRUE(text.contains(QStringLiteral("CYLINDRICAL_SURFACE")));
    EXPECT_TRUE(!text.contains(QStringLiteral("TRIANGULATED_SURFACE_SET")));
    return 0;
}

int main() {
    if (int r = testSchemaIsPinnedAndSurfaceStaysAnalytic()) return r;
    std::cout << "test_step_writer_schema OK" << std::endl;
    return 0;
}
