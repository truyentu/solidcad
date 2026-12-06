// libs/TubeCAD.SubDCore/include/TubeCAD/SubDCore/InstantMeshesAdapter.h
// Layer 1 in-process Instant Meshes headless adapter (Desktop oneTBB 2021 + Emscripten WASM).
#pragma once

#include <TubeCAD/SubDCore/IQuadRemeshAdapter.h>

namespace TubeCAD::SubDCore {

class InstantMeshesAdapter final : public IQuadRemeshAdapter {
public:
    InstantMeshesAdapter() = default;
    ~InstantMeshesAdapter() override = default;

    std::string adapterName() const override { return "InstantMeshesHeadlessCore"; }

    QuadRemeshResult remesh(const CleanTriMesh& inputMesh,
                            const QuadRemeshOptions& opts = {}) const override;
};

} // namespace TubeCAD::SubDCore
