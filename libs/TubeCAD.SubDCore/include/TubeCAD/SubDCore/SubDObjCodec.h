// libs/TubeCAD.SubDCore/include/TubeCAD/SubDCore/SubDObjCodec.h
// Layer 1 lightweight pure-quad Wavefront .obj importer & exporter with SubDCage validation.
// STRICT LAYER PURITY: ZERO OCCT, ZERO Qt, ZERO VTK.
#pragma once

#include <TubeCAD/SubDCore/SubDCage.h>

#include <string>

namespace TubeCAD::SubDCore {

struct ObjImportOptions {
    bool requirePureQuad = true;
    bool validateTopology = true;
};

struct ObjCodecResult {
    bool ok = false;
    SubDCage cage;
    CageTopologyStats stats;
    size_t vertexCount = 0;
    size_t faceCount = 0;
    std::string errorMessage;
};

class SubDObjCodec {
public:
    static ObjCodecResult exportQuadObjToString(const SubDCage& cage, std::string& outObjText);
    static ObjCodecResult exportQuadObj(const SubDCage& cage, const std::string& filePath);

    static ObjCodecResult importQuadObjFromString(const std::string& objText,
                                                  const ObjImportOptions& opts = {});
    static ObjCodecResult importQuadObj(const std::string& filePath,
                                        const ObjImportOptions& opts = {});
};

} // namespace TubeCAD::SubDCore
