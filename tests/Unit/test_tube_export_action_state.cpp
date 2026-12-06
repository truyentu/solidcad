#include <app/TubeExportActionState.h>

#include <iostream>

#define EXPECT_TRUE(c) \
    if (!(c)) { std::cerr << "FAIL " << __LINE__ << ": " #c << std::endl; return 1; }
#define EXPECT_FALSE(c) EXPECT_TRUE(!(c))

static int testExportActionGatesAreIndependent() {
    auto state = TubeCAD::App::exportActionAvailability(true, false, true, true);
    EXPECT_FALSE(state.straightSurface);
    EXPECT_TRUE(state.ybc);
    EXPECT_TRUE(state.report);

    state = TubeCAD::App::exportActionAvailability(true, true, false, true);
    EXPECT_TRUE(state.straightSurface);
    EXPECT_FALSE(state.ybc);
    EXPECT_TRUE(state.report);

    state = TubeCAD::App::exportActionAvailability(true, false, false, false);
    EXPECT_FALSE(state.straightSurface);
    EXPECT_FALSE(state.ybc);
    EXPECT_TRUE(state.report);
    return 0;
}

int main() {
    if (int result = testExportActionGatesAreIndependent()) return result;
    std::cout << "test_tube_export_action_state OK" << std::endl;
    return 0;
}
