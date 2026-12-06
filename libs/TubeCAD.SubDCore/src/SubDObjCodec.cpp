// libs/TubeCAD.SubDCore/src/SubDObjCodec.cpp
// Layer 1 lightweight pure-quad Wavefront .obj codec with SubDCage validation.
// STRICT LAYER PURITY: ZERO OCCT, ZERO Qt, ZERO VTK.

#include <TubeCAD/SubDCore/SubDObjCodec.h>

#include <cmath>
#include <fstream>
#include <iomanip>
#include <sstream>
#include <string>
#include <vector>

namespace TubeCAD::SubDCore {

namespace {

bool parseObjVertexIndex(const std::string& token, int currentVertexCount, int& outZeroBased)
{
    const size_t slash = token.find('/');
    const std::string idxStr = (slash == std::string::npos) ? token : token.substr(0, slash);
    if (idxStr.empty()) return false;
    try {
        size_t pos = 0;
        const int raw = std::stoi(idxStr, &pos);
        if (pos != idxStr.size() || raw == 0) return false;
        const int idx = (raw > 0) ? (raw - 1) : (currentVertexCount + raw);
        if (idx < 0 || idx >= currentVertexCount) return false;
        outZeroBased = idx;
        return true;
    } catch (...) {
        return false;
    }
}

} // namespace

ObjCodecResult SubDObjCodec::exportQuadObjToString(const SubDCage& cage, std::string& outObjText)
{
    ObjCodecResult res;
    outObjText.clear();
    if (!cage.validate(res.stats, &res.errorMessage)) return res;

    std::ostringstream oss;
    oss << "# TubeCAD SubDCage Quad OBJ\n";
    oss << std::fixed << std::setprecision(9);
    for (const auto& v : cage.vertices()) {
        oss << "v " << v.x() << ' ' << v.y() << ' ' << v.z() << '\n';
    }
    for (const auto& f : cage.faces()) {
        oss << 'f';
        for (int vi : f) {
            oss << ' ' << (vi + 1);
        }
        oss << '\n';
    }

    outObjText = oss.str();
    res.vertexCount = cage.vertexCount();
    res.faceCount = cage.faceCount();
    res.ok = true;
    return res;
}

ObjCodecResult SubDObjCodec::exportQuadObj(const SubDCage& cage, const std::string& filePath)
{
    ObjCodecResult res;
    if (filePath.empty()) {
        res.errorMessage = "SubDObjCodec::exportQuadObj: empty file path.";
        return res;
    }
    std::string text;
    res = exportQuadObjToString(cage, text);
    if (!res.ok) return res;

    std::ofstream ofs(filePath, std::ios::binary | std::ios::trunc);
    if (!ofs.is_open()) {
        res.ok = false;
        res.errorMessage = "SubDObjCodec::exportQuadObj: failed to open file for writing: " + filePath;
        return res;
    }
    ofs.write(text.data(), static_cast<std::streamsize>(text.size()));
    if (!ofs.good()) {
        res.ok = false;
        res.errorMessage = "SubDObjCodec::exportQuadObj: write failed: " + filePath;
        return res;
    }
    return res;
}

ObjCodecResult SubDObjCodec::importQuadObjFromString(const std::string& objText,
                                                     const ObjImportOptions& opts)
{
    ObjCodecResult res;
    if (objText.empty()) {
        res.errorMessage = "SubDObjCodec::importQuadObj: input text is empty.";
        return res;
    }

    SubDCage cage;
    std::istringstream iss(objText);
    std::string line;
    int lineNo = 0;

    while (std::getline(iss, line)) {
        lineNo++;
        const size_t firstNonWs = line.find_first_not_of(" \t\r\n");
        if (firstNonWs == std::string::npos || line[firstNonWs] == '#') continue;

        std::istringstream lss(line.substr(firstNonWs));
        std::string cmd;
        lss >> cmd;
        if (cmd == "v") {
            double x = 0.0, y = 0.0, z = 0.0;
            if (!(lss >> x >> y >> z) || !std::isfinite(x) || !std::isfinite(y) || !std::isfinite(z)) {
                res.errorMessage = "SubDObjCodec: invalid vertex coordinate at line " + std::to_string(lineNo);
                return res;
            }
            cage.addVertex({x, y, z});
        } else if (cmd == "f") {
            std::vector<int> fv;
            std::string tok;
            const int curVerts = static_cast<int>(cage.vertexCount());
            while (lss >> tok) {
                if (!tok.empty() && tok[0] == '#') break;
                int vi = -1;
                if (!parseObjVertexIndex(tok, curVerts, vi)) {
                    res.errorMessage = "SubDObjCodec: invalid face index '" + tok +
                                       "' at line " + std::to_string(lineNo);
                    return res;
                }
                fv.push_back(vi);
            }
            if (fv.size() < 3ULL) {
                res.errorMessage = "SubDObjCodec: degenerate face (< 3 verts) at line " + std::to_string(lineNo);
                return res;
            }
            if (opts.requirePureQuad && fv.size() != 4ULL) {
                res.errorMessage = "SubDObjCodec: non-quad face (" + std::to_string(fv.size()) +
                                   " verts) rejected at line " + std::to_string(lineNo);
                return res;
            }
            cage.addFace(fv);
        }
    }

    if (cage.empty()) {
        res.errorMessage = "SubDObjCodec: OBJ contains no valid vertices/faces.";
        return res;
    }

    if (opts.validateTopology) {
        if (!cage.validate(res.stats, &res.errorMessage)) return res;
    } else {
        cage.validate(res.stats, nullptr);
    }

    res.vertexCount = cage.vertexCount();
    res.faceCount = cage.faceCount();
    res.cage = std::move(cage);
    res.ok = true;
    return res;
}

ObjCodecResult SubDObjCodec::importQuadObj(const std::string& filePath,
                                           const ObjImportOptions& opts)
{
    ObjCodecResult res;
    std::ifstream ifs(filePath, std::ios::binary);
    if (!ifs.is_open()) {
        res.errorMessage = "SubDObjCodec::importQuadObj: failed to open file: " + filePath;
        return res;
    }
    std::ostringstream oss;
    oss << ifs.rdbuf();
    return importQuadObjFromString(oss.str(), opts);
}

} // namespace TubeCAD::SubDCore
