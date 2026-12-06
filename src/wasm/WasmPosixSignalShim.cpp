// src/wasm/WasmPosixSignalShim.cpp
// Isolated no-op C setjmp/longjmp shim for WebAssembly Native Exceptions (-fwasm-exceptions + -sSUPPORT_LONGJMP=0).
//
// Rationale:
// OCCT's Unix configuration defines OCC_CONVERT_SIGNALS, expanding OCC_CATCH_SIGNALS to setjmp(_aHandler.Label())
// solely for POSIX hardware signal (SIGSEGV/SIGFPE) conversion when OSD::SetSignal() is active. WebAssembly has no
// POSIX signals and all OCCT exceptions (Standard_Failure) unwind natively via -fwasm-exceptions. Disabling LLVM's
// WasmSjLj pass (-sSUPPORT_LONGJMP=0) avoids the upstream LLVM 19 SelectionDAG crash when WasmSjLj + WasmEH co-exist
// in StepToTopoDS_TranslateCompositeCurve::Init under --lto-O3, while preserving 100% native C++ exception semantics.

#ifdef __EMSCRIPTEN__
extern "C" {

__attribute__((noinline, used)) int setjmp(void* /*env*/)
{
    return 0;
}

__attribute__((noinline, noreturn, used)) void longjmp(void* /*env*/, int /*val*/)
{
    __builtin_trap();
}

} // extern "C"
#endif
