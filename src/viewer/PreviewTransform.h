#pragma once

#include <Bnd_Box.hxx>
#include <gp_Trsf.hxx>

namespace TubeCAD::Viewer {

// Returns a pure viewport-only translation that puts the straight preview
// beside the source along Y. Neither input shape nor export coordinates change.
gp_Trsf previewTransformFor(const Bnd_Box& sourceBounds,
                            const Bnd_Box& straightBounds,
                            double gapMm);

} // namespace TubeCAD::Viewer
