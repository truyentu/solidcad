#include <viewer/PreviewTransform.h>

#include <Bnd_Box.hxx>
#include <gp_Trsf.hxx>

#include <cmath>
#include <iostream>

#define EXPECT_TRUE(c) \
    if (!(c)) { std::cerr << "FAIL " << __LINE__ << ": " #c << std::endl; return 1; }

static int testTransformSeparatesWithoutOverlap() {
    Bnd_Box src;
    src.Update(0, -25, -25, 200, 25, 25);
    Bnd_Box str;
    str.Update(0, -25, -25, 208, 25, 25);

    const gp_Trsf transform = TubeCAD::Viewer::previewTransformFor(src, str, 40.0);

    EXPECT_TRUE(std::abs(transform.TranslationPart().Y()) >= 50.0 + 40.0 - 1.0e-6);
    return 0;
}

static int testTransformIsPureTranslation() {
    Bnd_Box src;
    src.Update(0, -25, -25, 200, 25, 25);

    const gp_Trsf transform = TubeCAD::Viewer::previewTransformFor(src, src, 40.0);

    EXPECT_TRUE(transform.Form() == gp_Translation);
    return 0;
}

int main() {
    if (int result = testTransformSeparatesWithoutOverlap()) return result;
    if (int result = testTransformIsPureTranslation()) return result;
    std::cout << "test_preview_transform OK" << std::endl;
    return 0;
}
