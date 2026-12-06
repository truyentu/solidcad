// src/wasm/TubeCadKernelWasmAbi.cpp
// Narrow 15-Function C ABI Implementation for TubeCAD Web Lite Kernel (SPEC-WEB-P1-v1.0, ZERO VTK/QtGui/QtWidgets).
#include "TubeCadKernelWasmAbi.h"

#include "Sketch/SlvsLinearArena.h"

#include <TubeCAD/Solver/Sketch/SketchSolver.h>
#include <TubeCAD/Workspace/SandboxRpcEngine.h>

#include <Standard_ConstructionError.hxx>
#include <Standard_Failure.hxx>
#include <Standard_OutOfRange.hxx>
#include <TCollection_AsciiString.hxx>
#include <gp_Dir.hxx>
#include <gp_Pnt.hxx>
#include <gp_Trsf.hxx>
#include <gp_Vec.hxx>
#include <gp_VectorWithNullMagnitude.hxx>

#include <QByteArray>
#include <QDir>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>
#include <QJsonValue>
#include <QString>

#include <cmath>
#include <cstring>
#include <exception>
#include <new>
#include <utility>

struct TcKernelInstance {
    TubeCAD::Workspace::SandboxRpcServer rpcServer;
    QByteArray lastJsonUtf8;
    QByteArray lastBinaryFrame;
    std::uint8_t* alignedBinaryFallback = nullptr;
    const std::uint8_t* exposedBinaryPtr = nullptr;
    std::uint32_t exposedBinaryLen = 0U;

    ~TcKernelInstance() noexcept { releaseBinaryAttachment(); }

    void releaseBinaryAttachment() noexcept
    {
        if (alignedBinaryFallback) {
            ::operator delete[](alignedBinaryFallback, std::align_val_t{16});
            alignedBinaryFallback = nullptr;
        }
        lastBinaryFrame = QByteArray();
        exposedBinaryPtr = nullptr;
        exposedBinaryLen = 0U;
    }

    void clearOutputs() noexcept
    {
        lastJsonUtf8 = QByteArray();
        releaseBinaryAttachment();
    }

    void setBinaryAttachment(QByteArray&& attachment)
    {
        releaseBinaryAttachment();
        if (attachment.isEmpty()) return;
        lastBinaryFrame = std::move(attachment);
        const auto* rawPtr = reinterpret_cast<const std::uint8_t*>(lastBinaryFrame.constData());
        const auto byteLen = static_cast<std::uint32_t>(lastBinaryFrame.size());
        if ((reinterpret_cast<std::uintptr_t>(rawPtr) & 7U) == 0U) {
            exposedBinaryPtr = rawPtr;
            exposedBinaryLen = byteLen;
            return;
        }
        // Guaranteed 8/16-byte alignment fallback if QByteArray slice ever lands off an 8-byte boundary
        auto* copyBuf = static_cast<std::uint8_t*>(
            ::operator new[](static_cast<std::size_t>(byteLen), std::align_val_t{16}, std::nothrow));
        if (copyBuf) {
            std::memcpy(copyBuf, rawPtr, static_cast<std::size_t>(byteLen));
            alignedBinaryFallback = copyBuf;
            exposedBinaryPtr = copyBuf;
            exposedBinaryLen = byteLen;
        }
        lastBinaryFrame = QByteArray();
    }

    std::uint32_t storeErrorJson(const QJsonValue& idVal,
                                 int rpcCode,
                                 const QString& errCode,
                                 const QString& message) noexcept
    {
        try {
            QJsonObject errObj{
                {QStringLiteral("code"), rpcCode},
                {QStringLiteral("message"), message}
            };
            if (!errCode.isEmpty()) {
                errObj[QStringLiteral("data")] = QJsonObject{{QStringLiteral("errorCode"), errCode}};
            }
            const QJsonObject resp{
                {QStringLiteral("jsonrpc"), QStringLiteral("2.0")},
                {QStringLiteral("id"), idVal},
                {QStringLiteral("error"), errObj}
            };
            lastJsonUtf8 = QJsonDocument(resp).toJson(QJsonDocument::Compact);
            return static_cast<std::uint32_t>(lastJsonUtf8.size());
        } catch (...) {
            static constexpr char kStaticOomErr[] =
                "{\"jsonrpc\":\"2.0\",\"id\":null,\"error\":{\"code\":-32603,\"message\":\"ERR_WASM_OOM\"}}";
            lastJsonUtf8 = QByteArray(kStaticOomErr, static_cast<qsizetype>(sizeof(kStaticOomErr) - 1U));
            return static_cast<std::uint32_t>(lastJsonUtf8.size());
        }
    }

    std::uint32_t storeResponseJson(const QJsonObject& resp)
    {
        if (resp.isEmpty()) {
            lastJsonUtf8 = QByteArray();
            return 0U;
        }
        lastJsonUtf8 = QJsonDocument(resp).toJson(QJsonDocument::Compact);
        return static_cast<std::uint32_t>(lastJsonUtf8.size());
    }
};

namespace {

constexpr int kJsonRpcParseError     = -32700;
constexpr int kJsonRpcInvalidRequest = -32600;
constexpr int kJsonRpcInvalidParams  = -32602;
constexpr int kJsonRpcInternalError  = -32603;

bool isWasmMemoryRangeValid(const void* ptr, std::uint64_t byteLen) noexcept
{
    if (!ptr) {
        return byteLen == 0ULL;
    }
#ifdef __EMSCRIPTEN__
    const std::uint64_t addr = static_cast<std::uint64_t>(reinterpret_cast<std::uintptr_t>(ptr));
    const std::uint64_t memBytes = static_cast<std::uint64_t>(__builtin_wasm_memory_size(0)) * 65536ULL;
    return addr <= memBytes && byteLen <= (memBytes - addr);
#else
    (void)byteLen;
    return true;
#endif
}

} // namespace

extern "C" {

TC_WASM_EXPORT std::uint32_t tc_abi_version() noexcept
{
    return kTcWasmAbiVersion;
}

TC_WASM_EXPORT TcKernelInstance* tc_kernel_create() noexcept
{
    try {
        QDir().mkpath(QStringLiteral("/workspace"));
        QDir().mkpath(QStringLiteral("/tmp"));
        auto* inst = new (std::nothrow) TcKernelInstance();
        if (!inst) {
            return nullptr;
        }
        inst->rpcServer.setHostFilesystemRestricted(true, QStringLiteral("/workspace"));
        return inst;
    } catch (...) {
        return nullptr;
    }
}

TC_WASM_EXPORT void tc_kernel_destroy(TcKernelInstance* instance) noexcept
{
    if (!instance) {
        return;
    }
    try {
        delete instance;
    } catch (...) {
    }
}

TC_WASM_EXPORT std::uint8_t* tc_alloc(std::uint32_t byteLen) noexcept
{
    if (byteLen == 0U || byteLen > kMaxWasmSingleAllocBytes) {
        return nullptr;
    }
    return static_cast<std::uint8_t*>(
        ::operator new[](static_cast<std::size_t>(byteLen), std::align_val_t{16}, std::nothrow));
}

TC_WASM_EXPORT void tc_free(std::uint8_t* ptr) noexcept
{
    if (!ptr) {
        return;
    }
    ::operator delete[](ptr, std::align_val_t{16});
}

TC_WASM_EXPORT std::uint32_t tc_rpc_invoke(
    TcKernelInstance* instance,
    const std::uint8_t* reqUtf8Ptr,
    std::uint32_t reqByteLen) noexcept
{
    if (!instance) {
        return 0U;
    }
    instance->clearOutputs();

    if (reqByteLen > kMaxWasmRpcFrameBytes) {
        return instance->storeErrorJson(
            QJsonValue::Null,
            kJsonRpcInvalidRequest,
            QStringLiteral("ERR_RPC_FRAME_TOO_LARGE"),
            QStringLiteral("ERR_RPC_FRAME_TOO_LARGE: JSON-RPC request exceeds 64 MiB limit."));
    }
    if (!reqUtf8Ptr || reqByteLen == 0U) {
        return instance->storeErrorJson(
            QJsonValue::Null,
            kJsonRpcParseError,
            QStringLiteral("ERR_RPC_EMPTY_REQUEST"),
            QStringLiteral("ERR_RPC_EMPTY_REQUEST: Null or empty JSON-RPC payload."));
    }
    if (!isWasmMemoryRangeValid(reqUtf8Ptr, reqByteLen)) {
        return instance->storeErrorJson(
            QJsonValue::Null,
            kJsonRpcInvalidRequest,
            QStringLiteral("ERR_RPC_MEM_OUT_OF_BOUNDS"),
            QStringLiteral("ERR_RPC_MEM_OUT_OF_BOUNDS: Request range exceeds Wasm linear memory bounds."));
    }

    QJsonValue parsedReqId = QJsonValue::Null;
    try {
        const QByteArray rawView = QByteArray::fromRawData(
            reinterpret_cast<const char*>(reqUtf8Ptr),
            static_cast<qsizetype>(reqByteLen));
        QJsonParseError parseErr{};
        const QJsonDocument jdoc = QJsonDocument::fromJson(rawView, &parseErr);
        if (parseErr.error != QJsonParseError::NoError || !jdoc.isObject()) {
            return instance->storeErrorJson(
                QJsonValue::Null,
                kJsonRpcParseError,
                QStringLiteral("ERR_RPC_PARSE"),
                parseErr.error != QJsonParseError::NoError
                    ? parseErr.errorString()
                    : QStringLiteral("JSON-RPC root must be an object."));
        }

        const QJsonObject reqObj = jdoc.object();
        if (reqObj.contains(QStringLiteral("id"))) {
            parsedReqId = reqObj.value(QStringLiteral("id"));
        }
        const QJsonObject resp = instance->rpcServer.handleJsonRpcRequest(reqObj);
        instance->setBinaryAttachment(instance->rpcServer.takePendingBinaryAttachment());
        return instance->storeResponseJson(resp);
    } catch (const Standard_Failure& ex) {
        instance->releaseBinaryAttachment();
        return instance->storeErrorJson(
            parsedReqId,
            kJsonRpcInternalError,
            QStringLiteral("ERR_OCCT_EXCEPTION"),
            QStringLiteral("Unhandled OCCT exception: %1").arg(QLatin1String(ex.GetMessageString())));
    } catch (const std::exception& ex) {
        instance->releaseBinaryAttachment();
        return instance->storeErrorJson(
            parsedReqId,
            kJsonRpcInternalError,
            QStringLiteral("ERR_CPP_EXCEPTION"),
            QStringLiteral("Unhandled C++ exception: %1").arg(QString::fromUtf8(ex.what())));
    } catch (...) {
        instance->releaseBinaryAttachment();
        return instance->storeErrorJson(
            parsedReqId,
            kJsonRpcInternalError,
            QStringLiteral("ERR_UNKNOWN_EXCEPTION"),
            QStringLiteral("Unhandled unknown exception at Wasm C ABI boundary."));
    }
}

TC_WASM_EXPORT std::uint32_t tc_rpc_push_binary(
    TcKernelInstance* instance,
    const std::uint8_t* framePtr,
    std::uint32_t frameByteLen) noexcept
{
    if (!instance) {
        return 0U;
    }
    instance->clearOutputs();

    constexpr std::uint32_t kMaxBinaryFrameTotal =
        static_cast<std::uint32_t>(sizeof(TubeCAD::Workspace::TcsbHeaderV1)) + kMaxWasmRpcFrameBytes;
    if (frameByteLen > kMaxBinaryFrameTotal) {
        return instance->storeErrorJson(
            QJsonValue::Null,
            kJsonRpcInvalidParams,
            QStringLiteral("ERR_TCSB_FRAME_TOO_LARGE"),
            QStringLiteral("ERR_TCSB_FRAME_TOO_LARGE: Binary frame exceeds 24B + 64 MiB limit."));
    }
    if (frameByteLen > 0U && !framePtr) {
        return instance->storeErrorJson(
            QJsonValue::Null,
            kJsonRpcInvalidParams,
            QStringLiteral("ERR_TCSB_NULL_PTR"),
            QStringLiteral("ERR_TCSB_NULL_PTR: Null framePtr with non-zero frameByteLen."));
    }
    if (frameByteLen > 0U && !isWasmMemoryRangeValid(framePtr, frameByteLen)) {
        return instance->storeErrorJson(
            QJsonValue::Null,
            kJsonRpcInvalidParams,
            QStringLiteral("ERR_TCSB_MEM_OUT_OF_BOUNDS"),
            QStringLiteral("ERR_TCSB_MEM_OUT_OF_BOUNDS: Binary frame exceeds Wasm linear memory bounds."));
    }

    try {
        const QByteArray rawFrame = (frameByteLen > 0U)
            ? QByteArray::fromRawData(reinterpret_cast<const char*>(framePtr), static_cast<qsizetype>(frameByteLen))
            : QByteArray();
        const QJsonObject resp = instance->rpcServer.handleBinaryFrame(rawFrame);
        instance->setBinaryAttachment(instance->rpcServer.takePendingBinaryAttachment());
        return instance->storeResponseJson(resp);
    } catch (const Standard_Failure& ex) {
        instance->releaseBinaryAttachment();
        return instance->storeErrorJson(
            QJsonValue::Null,
            kJsonRpcInternalError,
            QStringLiteral("ERR_OCCT_EXCEPTION"),
            QStringLiteral("OCCT exception in tc_rpc_push_binary: %1").arg(QLatin1String(ex.GetMessageString())));
    } catch (const std::exception& ex) {
        instance->releaseBinaryAttachment();
        return instance->storeErrorJson(
            QJsonValue::Null,
            kJsonRpcInternalError,
            QStringLiteral("ERR_CPP_EXCEPTION"),
            QStringLiteral("C++ exception in tc_rpc_push_binary: %1").arg(QString::fromUtf8(ex.what())));
    } catch (...) {
        instance->releaseBinaryAttachment();
        return instance->storeErrorJson(
            QJsonValue::Null,
            kJsonRpcInternalError,
            QStringLiteral("ERR_UNKNOWN_EXCEPTION"),
            QStringLiteral("Unknown exception in tc_rpc_push_binary."));
    }
}

TC_WASM_EXPORT std::uint32_t tc_stl_stream_push(
    TcKernelInstance* instance,
    std::uint32_t streamId,
    std::uint32_t rpcRequestId,
    std::uint32_t chunkIndex,
    std::uint8_t* scratchWith24BytePrefixPtr,
    std::uint32_t chunkByteLen) noexcept
{
    if (!instance) {
        return 0U;
    }
    instance->clearOutputs();

    const qint64 respId = static_cast<qint64>(rpcRequestId);
    // CRITICAL: Check chunkByteLen <= 64 MiB BEFORE computing 24U + chunkByteLen to prevent uint32_t wraparound!
    if (chunkByteLen > kMaxWasmRpcFrameBytes) {
        return instance->storeErrorJson(
            respId,
            kJsonRpcInvalidParams,
            QStringLiteral("ERR_STL_CHUNK_TOO_LARGE"),
            QStringLiteral("ERR_STL_CHUNK_TOO_LARGE: STL chunk exceeds 64 MiB limit."));
    }
    if (!scratchWith24BytePrefixPtr) {
        return instance->storeErrorJson(
            respId,
            kJsonRpcInvalidParams,
            QStringLiteral("ERR_STL_NULL_SCRATCH_PTR"),
            QStringLiteral("ERR_STL_NULL_SCRATCH_PTR: scratchWith24BytePrefixPtr is null."));
    }
    const std::uint32_t totalFrameLen =
        static_cast<std::uint32_t>(sizeof(TubeCAD::Workspace::TcsbHeaderV1)) + chunkByteLen;
    if (!isWasmMemoryRangeValid(scratchWith24BytePrefixPtr, totalFrameLen)) {
        return instance->storeErrorJson(
            respId,
            kJsonRpcInvalidParams,
            QStringLiteral("ERR_STL_MEM_OUT_OF_BOUNDS"),
            QStringLiteral("ERR_STL_MEM_OUT_OF_BOUNDS: Scratch buffer range exceeds Wasm linear memory bounds."));
    }

    try {
        TubeCAD::Workspace::TcsbHeaderV1 hdr{};
        hdr.streamId = streamId;
        hdr.rpcRequestId = static_cast<std::uint64_t>(rpcRequestId);
        hdr.chunkIndex = static_cast<std::uint64_t>(chunkIndex);
        std::memcpy(scratchWith24BytePrefixPtr, &hdr, sizeof(hdr));

        const QByteArray rawFrame = QByteArray::fromRawData(
            reinterpret_cast<const char*>(scratchWith24BytePrefixPtr),
            static_cast<qsizetype>(totalFrameLen));
        const QJsonObject resp = instance->rpcServer.handleBinaryFrame(rawFrame);
        instance->setBinaryAttachment(instance->rpcServer.takePendingBinaryAttachment());
        return instance->storeResponseJson(resp);
    } catch (const Standard_Failure& ex) {
        instance->releaseBinaryAttachment();
        return instance->storeErrorJson(
            respId,
            kJsonRpcInternalError,
            QStringLiteral("ERR_OCCT_EXCEPTION"),
            QStringLiteral("OCCT exception in tc_stl_stream_push: %1").arg(QLatin1String(ex.GetMessageString())));
    } catch (const std::exception& ex) {
        instance->releaseBinaryAttachment();
        return instance->storeErrorJson(
            respId,
            kJsonRpcInternalError,
            QStringLiteral("ERR_CPP_EXCEPTION"),
            QStringLiteral("C++ exception in tc_stl_stream_push: %1").arg(QString::fromUtf8(ex.what())));
    } catch (...) {
        instance->releaseBinaryAttachment();
        return instance->storeErrorJson(
            respId,
            kJsonRpcInternalError,
            QStringLiteral("ERR_UNKNOWN_EXCEPTION"),
            QStringLiteral("Unknown exception in tc_stl_stream_push."));
    }
}

TC_WASM_EXPORT const std::uint8_t* tc_last_json_ptr(const TcKernelInstance* instance) noexcept
{
    if (!instance || instance->lastJsonUtf8.isEmpty()) {
        return nullptr;
    }
    return reinterpret_cast<const std::uint8_t*>(instance->lastJsonUtf8.constData());
}

TC_WASM_EXPORT std::uint32_t tc_last_json_len(const TcKernelInstance* instance) noexcept
{
    if (!instance) {
        return 0U;
    }
    return static_cast<std::uint32_t>(instance->lastJsonUtf8.size());
}

TC_WASM_EXPORT const std::uint8_t* tc_take_binary_frame_ptr(const TcKernelInstance* instance) noexcept
{
    return instance ? instance->exposedBinaryPtr : nullptr;
}

TC_WASM_EXPORT std::uint32_t tc_take_binary_frame_len(const TcKernelInstance* instance) noexcept
{
    return instance ? instance->exposedBinaryLen : 0U;
}

TC_WASM_EXPORT void tc_clear_binary_frame(TcKernelInstance* instance) noexcept
{
    if (instance) {
        instance->releaseBinaryAttachment();
    }
}

TC_WASM_EXPORT std::int32_t tc_verify_wasm_eh_guard(TcKernelInstance* /*instance*/) noexcept
{
    volatile double zeroComp = 0.0;
    // 1. Verify gp_Vec(0,0,0).Angle(unitX) throws gp_VectorWithNullMagnitude with exact RTTI
    try {
        const gp_Vec zeroVec(zeroComp, zeroComp, zeroComp);
        const gp_Vec unitX(1.0, 0.0, 0.0);
        const double ang = zeroVec.Angle(unitX);
        (void)ang;
        return 0; // Failed: -DNo_Exception was active!
    } catch (const Standard_Failure& ex) {
        if (!ex.IsKind(STANDARD_TYPE(gp_VectorWithNullMagnitude))) {
            return 0;
        }
        const char* typeName = ex.DynamicType() ? ex.DynamicType()->Name() : nullptr;
        if (!typeName || std::strcmp(typeName, "gp_VectorWithNullMagnitude") != 0) {
            return 0;
        }
    } catch (...) {
        return 0;
    }

    // 2. Verify gp_Dir(0,0,0), out-of-line libTKernel.a TCollection_AsciiString::Split(99) (Standard_OutOfRange RTTI),
    // and out-of-line libTKMath.a gp_Trsf::SetScale(..., 0.0) (Standard_ConstructionError_Raise_if -> 0 -DNo_Exception)
    try {
        const gp_Dir zeroDir(zeroComp, zeroComp, zeroComp);
        (void)zeroDir.X();
        return 0;
    } catch (const Standard_Failure& ex) {
        if (!ex.IsKind(STANDARD_TYPE(Standard_ConstructionError))) return 0;
    } catch (...) { return 0; }

    try {
        TCollection_AsciiString kernelStr("tc");
        const TCollection_AsciiString tail = kernelStr.Split(99); // Compiled in TCollection_AsciiString.cxx (libTKernel.a)
        (void)tail.Length();
        return 0;
    } catch (const Standard_Failure& ex) {
        if (!ex.IsKind(STANDARD_TYPE(Standard_OutOfRange))) return 0;
    } catch (...) { return 0; }

    try {
        gp_Trsf singularScale;
        singularScale.SetScale(gp_Pnt(0.0, 0.0, 0.0), zeroComp); // Compiled in gp_Trsf.cxx (libTKMath.a)
        if (singularScale.ScaleFactor() > 1.0) return 0;
        return 0;
    } catch (const Standard_Failure& ex) {
        return ex.IsKind(STANDARD_TYPE(Standard_ConstructionError)) ? 1 : 0;
    } catch (...) { return 0; }
}

TC_WASM_EXPORT std::int32_t tc_verify_slvs_fatal_recovery(TcKernelInstance* /*instance*/) noexcept
{
    try {
        TubeCAD::Solver::SketchSolver rawSolver;
        if (!rawSolver.hasSolveSpaceBackend()) {
            return 0;
        }
        const int sp1 = rawSolver.addPoint(0.0, 0.0);
        const int sp2 = rawSolver.addPoint(25.0, 0.0);
        const int badCid = rawSolver.addRawSlvsConstraintForTest(999999, sp1, sp2, 10.0);
        const auto badRes = rawSolver.solve();
        if (badRes.solved || badRes.status != TubeCAD::Solver::ConstraintResult::Status::SolverError) {
            return 0;
        }
        if (TubeCAD::Solver::SlvsLinearArenaStats::currentUsedBytes() != 0U) {
            return 0;
        }

        rawSolver.removeConstraint(badCid);
        const int lnId = rawSolver.addLine(sp1, sp2);
        rawSolver.addConstraint(TubeCAD::Solver::ConstraintType::Fixed, sp1);
        rawSolver.addConstraint(TubeCAD::Solver::ConstraintType::Horizontal, lnId);
        rawSolver.addConstraint(TubeCAD::Solver::ConstraintType::Distance, sp1, sp2, 42.0);
        const auto goodRes = rawSolver.solve();
        if (!goodRes.solved || goodRes.dof != 0) {
            return 0;
        }
        const auto pt2 = rawSolver.getPoint(sp2);
        if (std::abs(pt2.x() - 42.0) > 1e-9 || std::abs(pt2.y()) > 1e-9) {
            return 0;
        }
        if (TubeCAD::Solver::SlvsLinearArenaStats::currentUsedBytes() != 0U) {
            return 0;
        }
        return 1;
    } catch (...) {
        return 0;
    }
}

} // extern "C"
