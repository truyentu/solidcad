// libs/TubeCAD.SubDCore/thirdparty/instant-meshes-core/src/tbb_wasm_shim.h
// Dual-target TBB shim (~175 lines):
//   - Desktop MSVC/Native (TUBECAD_IM_USE_ONETBB): routes to oneTBB 2021.13.0 + movable spin_mutex
//   - Emscripten 3.1.56 WASM (single-threaded, zero threads): pure sequential STL implementation
#pragma once

#include <algorithm>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <queue>
#include <utility>
#include <vector>

#if defined(TUBECAD_IM_USE_ONETBB) && !defined(__EMSCRIPTEN__)
#include <oneapi/tbb/blocked_range.h>
#include <oneapi/tbb/concurrent_priority_queue.h>
#include <oneapi/tbb/concurrent_vector.h>
#include <oneapi/tbb/parallel_for.h>
#include <oneapi/tbb/parallel_reduce.h>
#include <oneapi/tbb/parallel_sort.h>
#endif

namespace im_tbb {

// Movable & copy-constructible atomic_flag spin_mutex compatible with std::vector<spin_mutex>(n)
// on BOTH oneTBB 2021 (where oneapi::tbb::spin_mutex is non-movable) and Emscripten WASM.
class spin_mutex {
public:
    spin_mutex() noexcept = default;
    spin_mutex(const spin_mutex&) noexcept {}
    spin_mutex(spin_mutex&&) noexcept {}
    spin_mutex& operator=(const spin_mutex&) noexcept { return *this; }
    spin_mutex& operator=(spin_mutex&&) noexcept { return *this; }

    void lock() noexcept
    {
#if defined(TUBECAD_IM_USE_ONETBB) && !defined(__EMSCRIPTEN__)
        while (m_flag.test_and_set(std::memory_order_acquire)) {
        }
#endif
    }

    void unlock() noexcept
    {
#if defined(TUBECAD_IM_USE_ONETBB) && !defined(__EMSCRIPTEN__)
        m_flag.clear(std::memory_order_release);
#endif
    }

    class scoped_lock {
    public:
        explicit scoped_lock(spin_mutex& m) noexcept : m_mtx(&m) { m_mtx->lock(); }
        ~scoped_lock() noexcept { if (m_mtx) m_mtx->unlock(); }
        scoped_lock(const scoped_lock&) = delete;
        scoped_lock& operator=(const scoped_lock&) = delete;
        void release() noexcept
        {
            if (m_mtx) {
                m_mtx->unlock();
                m_mtx = nullptr;
            }
        }
    private:
        spin_mutex* m_mtx = nullptr;
    };

private:
#if defined(TUBECAD_IM_USE_ONETBB) && !defined(__EMSCRIPTEN__)
    std::atomic_flag m_flag = ATOMIC_FLAG_INIT;
#endif
};

#if defined(TUBECAD_IM_USE_ONETBB) && !defined(__EMSCRIPTEN__)

using oneapi::tbb::blocked_range;
using oneapi::tbb::concurrent_priority_queue;
using oneapi::tbb::concurrent_vector;
using oneapi::tbb::parallel_deterministic_reduce;
using oneapi::tbb::parallel_for;
using oneapi::tbb::parallel_reduce;
using oneapi::tbb::parallel_sort;

#else // Emscripten WASM single-threaded sequential backend (ZERO threads / ZERO locks)

template <typename Value>
class blocked_range {
public:
    using const_iterator = Value;
    using size_type = std::size_t;

    blocked_range(Value begin, Value end, size_type grainsize = 1)
        : m_begin(begin), m_end(end), m_grainsize(grainsize) {}

    const_iterator begin() const noexcept { return m_begin; }
    const_iterator end() const noexcept { return m_end; }
    size_type size() const noexcept { return static_cast<size_type>(m_end - m_begin); }
    bool empty() const noexcept { return !(m_begin < m_end); }
    size_type grainsize() const noexcept { return m_grainsize; }

private:
    Value m_begin;
    Value m_end;
    size_type m_grainsize;
};

template <typename Range, typename Body>
inline void parallel_for(const Range& range, const Body& body)
{
    if (!range.empty()) body(range);
}

template <typename Index, typename Func>
inline void parallel_for(Index first, Index last, const Func& f)
{
    for (Index i = first; i < last; ++i) f(i);
}

template <typename Range, typename Value, typename RealBody, typename Reduction>
inline Value parallel_reduce(const Range& range, const Value& identity,
                             const RealBody& real_body, const Reduction&)
{
    if (range.empty()) return identity;
    return real_body(range, identity);
}

template <typename Range, typename Value, typename RealBody, typename Reduction>
inline Value parallel_deterministic_reduce(const Range& range, const Value& identity,
                                           const RealBody& real_body, const Reduction&)
{
    if (range.empty()) return identity;
    return real_body(range, identity);
}

template <typename Range, typename Body>
inline void parallel_reduce(const Range& range, Body& body)
{
    if (!range.empty()) body(range);
}

template <typename RandomAccessIterator>
inline void parallel_sort(RandomAccessIterator begin, RandomAccessIterator end)
{
    std::sort(begin, end);
}

template <typename RandomAccessIterator, typename Compare>
inline void parallel_sort(RandomAccessIterator begin, RandomAccessIterator end, const Compare& comp)
{
    std::sort(begin, end, comp);
}

template <typename T>
class concurrent_vector : public std::vector<T> {
public:
    using std::vector<T>::vector;
    typename std::vector<T>::iterator grow_by(std::size_t delta)
    {
        const std::size_t oldSz = this->size();
        this->resize(oldSz + delta);
        return this->begin() + static_cast<std::ptrdiff_t>(oldSz);
    }
};

template <typename T, typename Compare = std::less<T>>
class concurrent_priority_queue {
public:
    void push(const T& val) { m_q.push(val); }
    void push(T&& val) { m_q.push(std::move(val)); }
    bool try_pop(T& out)
    {
        if (m_q.empty()) return false;
        out = m_q.top();
        m_q.pop();
        return true;
    }
    bool empty() const { return m_q.empty(); }
    std::size_t size() const { return m_q.size(); }
    void clear() { m_q = {}; }

private:
    std::priority_queue<T, std::vector<T>, Compare> m_q;
};

#endif

} // namespace im_tbb
