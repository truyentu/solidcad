// libs/TubeCAD.Solver/src/Sketch/SlvsLinearArena.h
// Pure C++17 16-byte-aligned zero-initializing bump arena replacing mimalloc for libslvs on Wasm/Web-P0.
#pragma once

#include <cstddef>
#include <cstdint>

namespace TubeCAD::Solver {

struct SlvsLinearArenaStats {
    static std::uint64_t allocCallCount() noexcept;
    static std::uint64_t resetCallCount() noexcept;
    static std::size_t currentUsedBytes() noexcept;
    static std::size_t retainedCapacityBytes() noexcept;
    static void resetCountersForTest() noexcept;
    static void poisonRetainedSlabsForTest(std::uint8_t bytePattern = 0xA5U) noexcept;
};

} // namespace TubeCAD::Solver
