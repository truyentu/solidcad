#include <app/TubeExportPathGuard.h>

#include <iostream>

#define EXPECT_TRUE(c) \
    if (!(c)) { std::cerr << "FAIL " << __LINE__ << ": " #c << std::endl; return 1; }
#define EXPECT_FALSE(c) EXPECT_TRUE(!(c))

int main() {
    EXPECT_FALSE(TubeCAD::App::isSafeExportTarget(
        QStringLiteral("C:/input/tube.step"), QStringLiteral("C:/input/tube.step")));
    EXPECT_TRUE(TubeCAD::App::isSafeExportTarget(
        QStringLiteral("C:/input/tube.step"), QStringLiteral("C:/output/tube.stp")));
    EXPECT_FALSE(TubeCAD::App::isSafeExportTarget(
        QStringLiteral("C:/input/tube.step"), QString()));
    std::cout << "test_tube_export_path_guard OK" << std::endl;
    return 0;
}
