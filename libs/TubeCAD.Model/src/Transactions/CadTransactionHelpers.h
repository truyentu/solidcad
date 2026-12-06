// libs/TubeCAD.Model/src/Transactions/CadTransactionHelpers.h
// Internal Sketch creation, sub-op patching & symbolic ID remapping helpers for CadTransactionExecutor (Layer 2).
#pragma once

#include <TubeCAD/Model/Transactions/CadTransaction.h>

#include <unordered_map>

namespace TubeCAD::Model::detail {

bool applySingleSketchSubOp(Sketch& sk, const SketchSubOp& sub);
void markSketchAndDownstreamDirty(PartDocument& doc, int sketchId);
void remapBagSymbolicIds(ParamBag& bag, const std::unordered_map<int, int>& symMap);
bool createAndPopulateSketch(PartDocument& doc, const CreateSketchOp& spec, QString* errorOut);
QString computeCombinedHash(const PartDocument& doc, const CadWorkspaceContext& ctx);

} // namespace TubeCAD::Model::detail
