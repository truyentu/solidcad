// libs/TubeCAD.Solver/src/Sketch/SlvsLinearArena.cpp
// Pure C++17 16-byte-aligned zero-initializing slab bump arena replacing mimalloc for libslvs.
#include "SlvsLinearArena.h"

#include <algorithm>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <limits>
#include <new>
#include <string>
#include <vector>

namespace SolveSpace {
namespace Platform {
void FatalError(const std::string& message);
} // namespace Platform
} // namespace SolveSpace

namespace {

constexpr std::size_t kAlignment = 16U;
constexpr std::size_t kInitialSlabBytes = 256U * 1024U; // 256 KiB

constexpr std::size_t alignUp16(std::size_t n) noexcept
{
    return (n + (kAlignment - 1U)) & ~(kAlignment - 1U);
}

struct AlignedSlab {
    std::uint8_t* base = nullptr;
    std::size_t capacity = 0U;
    std::size_t used = 0U;

    AlignedSlab() = default;
    AlignedSlab(std::uint8_t* ptr, std::size_t cap) noexcept : base(ptr), capacity(cap), used(0U) {}

    AlignedSlab(const AlignedSlab&) = delete;
    AlignedSlab& operator=(const AlignedSlab&) = delete;

    AlignedSlab(AlignedSlab&& o) noexcept : base(o.base), capacity(o.capacity), used(o.used)
    {
        o.base = nullptr;
        o.capacity = 0U;
        o.used = 0U;
    }

    AlignedSlab& operator=(AlignedSlab&& o) noexcept
    {
        if (this != &o) {
            if (base) ::operator delete[](base, std::align_val_t{kAlignment});
            base = o.base;
            capacity = o.capacity;
            used = o.used;
            o.base = nullptr;
            o.capacity = 0U;
            o.used = 0U;
        }
        return *this;
    }

    ~AlignedSlab()
    {
        if (base) {
            ::operator delete[](base, std::align_val_t{kAlignment});
            base = nullptr;
        }
    }
};

struct LinearArenaState {
    std::vector<AlignedSlab> slabs;
    std::size_t activeSlabIndex = 0U;
    std::uint64_t allocCalls = 0ULL;
    std::uint64_t resetCalls = 0ULL;

    void* allocateZeroed(std::size_t requestedBytes)
    {
        if (requestedBytes > (std::numeric_limits<std::size_t>::max() - kAlignment)) {
            SolveSpace::Platform::FatalError("SlvsLinearArena: allocation size overflow");
        }
        ++allocCalls;
        const std::size_t aligned = alignUp16(requestedBytes == 0U ? 1U : requestedBytes);

        // Try current and any subsequent retained slabs without invalidating live pointers
        while (activeSlabIndex < slabs.size()) {
            AlignedSlab& s = slabs[activeSlabIndex];
            if (aligned <= s.capacity - s.used) {
                std::uint8_t* ptr = s.base + s.used;
                s.used += aligned;
                std::memset(ptr, 0, aligned);
                return ptr;
            }
            ++activeSlabIndex;
        }

        const std::size_t prevCap = slabs.empty() ? (kInitialSlabBytes / 2U) : slabs.back().capacity;
        const std::size_t doubled = (prevCap <= (std::size_t(-1) / 4U)) ? (prevCap * 2U) : kInitialSlabBytes;
        const std::size_t newCap = alignUp16(std::max({kInitialSlabBytes, doubled, aligned}));
        auto* raw = static_cast<std::uint8_t*>(
            ::operator new[](newCap, std::align_val_t{kAlignment}, std::nothrow));
        if (!raw) {
            SolveSpace::Platform::FatalError("SlvsLinearArena: out of memory");
        }
        slabs.emplace_back(raw, newCap);
        activeSlabIndex = slabs.size() - 1U;
        AlignedSlab& created = slabs.back();
        created.used = aligned;
        std::memset(created.base, 0, aligned);
        return created.base;
    }

    void resetAll() noexcept
    {
        ++resetCalls;
        for (AlignedSlab& s : slabs) {
            s.used = 0U;
        }
        activeSlabIndex = 0U;
    }

    std::size_t currentUsed() const noexcept
    {
        std::size_t sum = 0U;
        for (const AlignedSlab& s : slabs) sum += s.used;
        return sum;
    }

    std::size_t retainedCapacity() const noexcept
    {
        std::size_t sum = 0U;
        for (const AlignedSlab& s : slabs) sum += s.capacity;
        return sum;
    }
};

#if defined(__EMSCRIPTEN__) && !defined(__EMSCRIPTEN_PTHREADS__)
LinearArenaState& currentArena() noexcept
{
    static LinearArenaState s_arena;
    return s_arena;
}
#else
LinearArenaState& currentArena() noexcept
{
    static thread_local LinearArenaState t_arena;
    return t_arena;
}
#endif

} // namespace

namespace SolveSpace {
namespace Platform {

void DebugPrint(const char* fmt, ...)
{
    if (!fmt) return;
#ifndef NDEBUG
    char stackBuf[512];
    va_list va;
    va_start(va, fmt);
    const int n = std::vsnprintf(stackBuf, sizeof(stackBuf), fmt, va);
    va_end(va);
    if (n >= 0) {
        std::fputs(stackBuf, stderr);
        std::fputc('\n', stderr);
    }
#endif
}

void* AllocTemporary(size_t size)
{
    return currentArena().allocateZeroed(size);
}

void FreeAllTemporary()
{
    currentArena().resetAll();
}

} // namespace Platform
} // namespace SolveSpace

namespace TubeCAD::Solver {

std::uint64_t SlvsLinearArenaStats::allocCallCount() noexcept { return currentArena().allocCalls; }
std::uint64_t SlvsLinearArenaStats::resetCallCount() noexcept { return currentArena().resetCalls; }
std::size_t SlvsLinearArenaStats::currentUsedBytes() noexcept { return currentArena().currentUsed(); }
std::size_t SlvsLinearArenaStats::retainedCapacityBytes() noexcept { return currentArena().retainedCapacity(); }

void SlvsLinearArenaStats::resetCountersForTest() noexcept
{
    auto& a = currentArena();
    a.allocCalls = 0ULL;
    a.resetCalls = 0ULL;
}

void SlvsLinearArenaStats::poisonRetainedSlabsForTest(std::uint8_t bytePattern) noexcept
{
    for (AlignedSlab& s : currentArena().slabs) {
        if (s.base && s.capacity > 0U) {
            std::memset(s.base, bytePattern, s.capacity);
        }
    }
}

} // namespace TubeCAD::Solver
