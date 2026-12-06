// libs/TubeCAD.Scan/include/TubeCAD/Scan/SmartStlInspector.h
// Layer 1 pure C++17 streaming STL bounds & unit heuristic inspector (ZERO VTK/Qt/OCCT).
#pragma once

#include <TubeCAD/Scan/ImmutableRawMesh.h>

#include <cstdint>
#include <string>

namespace TubeCAD::Scan {

struct StlInspectSummary {
    bool ok = false;
    bool isBinary = false;
    uint64_t fileSizeBytes = 0;
    uint64_t triangleCount = 0;
    BoundingBox3f bounds;
    std::string suggestedUnit = "mm"; // "mm" | "inch" | "m"
    double suggestedScaleToMm = 1.0;
    std::string errorMessage;
};

/**
 * @brief Stream-inspects an STL file without loading the full mesh into RAM.
 *
 * Validates binary header/size invariants (`84 + 50 * N == fileSize`), guards against
 * truncated binary files with NUL-byte probing, computes exact finite AABB bounds,
 * and suggests probable source units ("m", "inch", or "mm").
 */
StlInspectSummary inspectStlFile(const std::string& path);

} // namespace TubeCAD::Scan
