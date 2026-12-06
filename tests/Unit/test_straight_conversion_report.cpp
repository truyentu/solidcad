#include <core/export/StraightConversionReport.h>
#include <BRepBuilderAPI_MakeFace.hxx>
#include <Geom_CylindricalSurface.hxx>
#include <QDir>
#include <QFileInfo>
#include <QJsonObject>
#include <QTemporaryDir>
#include <gp_Ax3.hxx>
#include <cmath>
#include <iostream>

#define EXPECT_TRUE(c) \
    if (!(c)) { std::cerr << "FAIL " << __LINE__ << ": " #c << std::endl; return 1; }

using namespace TubeCAD;

static Export::StraightSurfaceOutput eligibleOutput() {
    Handle(Geom_CylindricalSurface) surface = new Geom_CylindricalSurface(
        gp_Ax3(gp_Pnt(0, 0, 0), gp_Dir(1, 0, 0)), 25.0);
    Export::StraightSurfaceOutput output;
    output.shape = BRepBuilderAPI_MakeFace(
        surface, 0.0, 2.0 * M_PI, 0.0, 200.0, 1.0e-6).Face();
    output.valid = true;
    output.analytic = true;
    output.complete = true;
    output.laserExportEligible = true;
    output.radiusMm = 25.0;
    output.laserEnvelopeLengthMm = 200.0;
    return output;
}

static int testReImportKeepsRadiusWithinBudget() {
    QTemporaryDir dir;
    EXPECT_TRUE(dir.isValid());
    const QString path = QDir(dir.path()).filePath(QStringLiteral("straight.step"));
    const auto check = Export::StraightConversionReport().writeAndVerify(
        eligibleOutput(), path, Export::StepWriteSettings{},
        Tube::ToleranceProfile::defaults());
    EXPECT_TRUE(check.attempted);
    EXPECT_TRUE(check.succeeded);
    EXPECT_TRUE(check.radiusDeviationMm <=
                Tube::ToleranceProfile::defaults().boundaryDeviationMm);
    return 0;
}

static int testIneligibleOutputIsNotWritten() {
    QTemporaryDir dir;
    const QString path = QDir(dir.path()).filePath(QStringLiteral("nope.step"));
    Export::StraightSurfaceOutput output = eligibleOutput();
    output.laserExportEligible = false;
    const auto check = Export::StraightConversionReport().writeAndVerify(
        output, path, Export::StepWriteSettings{}, Tube::ToleranceProfile::defaults());
    EXPECT_TRUE(!check.attempted);
    EXPECT_TRUE(!QFileInfo::exists(path));
    return 0;
}

static int testReportCarriesRequiredFields() {
    Export::ReImportCheck check;
    check.attempted = true;
    check.succeeded = true;
    const QJsonObject report = Export::StraightConversionReport().buildReport(
        eligibleOutput(), check, Export::StepWriteSettings{},
        Tube::ToleranceProfile::defaults());
    for (const char* key : {"outputShape", "laserExportEligible", "validation",
                            "toleranceProfile", "stepWriteSettings",
                            "nominalOnly", "compensationApplied", "warnings"}) {
        EXPECT_TRUE(report.contains(QString::fromLatin1(key)));
    }
    EXPECT_TRUE(!report.value(QStringLiteral("compensationApplied")).toBool());
    EXPECT_TRUE(report.value(QStringLiteral("nominalOnly")).toBool());
    return 0;
}

int main() {
    if (int result = testReImportKeepsRadiusWithinBudget()) return result;
    if (int result = testIneligibleOutputIsNotWritten()) return result;
    if (int result = testReportCarriesRequiredFields()) return result;
    std::cout << "test_straight_conversion_report OK" << std::endl;
    return 0;
}
