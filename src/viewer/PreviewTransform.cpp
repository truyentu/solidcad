#include "PreviewTransform.h"

#include <algorithm>

namespace TubeCAD::Viewer {

gp_Trsf previewTransformFor(const Bnd_Box& sourceBounds,
                            const Bnd_Box& straightBounds,
                            double gapMm) {
    gp_Trsf transform;
    if (sourceBounds.IsVoid() || straightBounds.IsVoid()) {
        return transform;
    }

    Standard_Real sourceXMin = 0.0;
    Standard_Real sourceYMin = 0.0;
    Standard_Real sourceZMin = 0.0;
    Standard_Real sourceXMax = 0.0;
    Standard_Real sourceYMax = 0.0;
    Standard_Real sourceZMax = 0.0;
    sourceBounds.Get(sourceXMin, sourceYMin, sourceZMin,
                     sourceXMax, sourceYMax, sourceZMax);

    Standard_Real straightXMin = 0.0;
    Standard_Real straightYMin = 0.0;
    Standard_Real straightZMin = 0.0;
    Standard_Real straightXMax = 0.0;
    Standard_Real straightYMax = 0.0;
    Standard_Real straightZMax = 0.0;
    straightBounds.Get(straightXMin, straightYMin, straightZMin,
                       straightXMax, straightYMax, straightZMax);

    const double sourceCenterY = 0.5 * (sourceYMin + sourceYMax);
    const double straightCenterY = 0.5 * (straightYMin + straightYMax);
    const double sourceHalfWidthY = 0.5 * (sourceYMax - sourceYMin);
    const double straightHalfWidthY = 0.5 * (straightYMax - straightYMin);
    const double separationY = sourceHalfWidthY + straightHalfWidthY +
        std::max(0.0, gapMm);

    transform.SetTranslation(gp_Vec(0.0, sourceCenterY + separationY - straightCenterY, 0.0));
    return transform;
}

} // namespace TubeCAD::Viewer
