// libs/TubeCAD.Workspace/src/FlightRecorderInternal.h
// Internal lock-free MPMC ring buffer & DPO tracking state for FlightRecorder (Layer 2).
#pragma once

#include <TubeCAD/Model/Transactions/CadTransaction.h>

#include <QByteArray>
#include <QString>

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <utility>
#include <vector>

namespace TubeCAD::Workspace::detail {

constexpr std::size_t kRingCapacity = 4096U; // Power of 2
constexpr std::size_t kRingMask = kRingCapacity - 1U;

struct alignas(64) RingSlot {
    std::atomic<std::uint64_t> sequence{0};
    QByteArray line;
};

class LockFreeJsonlRing {
public:
    LockFreeJsonlRing() : m_slots(kRingCapacity)
    {
        for (std::size_t i = 0; i < kRingCapacity; ++i) {
            m_slots[i].sequence.store(i, std::memory_order_relaxed);
        }
    }

    bool tryEnqueue(QByteArray&& item) noexcept
    {
        RingSlot* slot = nullptr;
        std::uint64_t pos = m_enqueuePos.load(std::memory_order_relaxed);
        while (true) {
            slot = &m_slots[static_cast<std::size_t>(pos & kRingMask)];
            const std::uint64_t seq = slot->sequence.load(std::memory_order_acquire);
            const std::int64_t diff = static_cast<std::int64_t>(seq) - static_cast<std::int64_t>(pos);
            if (diff == 0) {
                if (m_enqueuePos.compare_exchange_weak(pos, pos + 1, std::memory_order_relaxed)) {
                    break;
                }
            } else if (diff < 0) {
                return false; // Ring full — drop instead of stalling UI thread
            } else {
                pos = m_enqueuePos.load(std::memory_order_relaxed);
            }
        }
        slot->line = std::move(item);
        slot->sequence.store(pos + 1, std::memory_order_release);
        return true;
    }

    bool tryDequeue(QByteArray& outItem) noexcept
    {
        RingSlot* slot = nullptr;
        std::uint64_t pos = m_dequeuePos.load(std::memory_order_relaxed);
        while (true) {
            slot = &m_slots[static_cast<std::size_t>(pos & kRingMask)];
            const std::uint64_t seq = slot->sequence.load(std::memory_order_acquire);
            const std::int64_t diff = static_cast<std::int64_t>(seq) - static_cast<std::int64_t>(pos + 1);
            if (diff == 0) {
                if (m_dequeuePos.compare_exchange_weak(pos, pos + 1, std::memory_order_relaxed)) {
                    break;
                }
            } else if (diff < 0) {
                return false; // Ring empty
            } else {
                pos = m_dequeuePos.load(std::memory_order_relaxed);
            }
        }
        outItem = std::move(slot->line);
        slot->sequence.store(pos + kRingCapacity, std::memory_order_release);
        return true;
    }

private:
    std::vector<RingSlot> m_slots;
    alignas(64) std::atomic<std::uint64_t> m_enqueuePos{0};
    alignas(64) std::atomic<std::uint64_t> m_dequeuePos{0};
};

struct PendingUndoDpo {
    bool valid = false;
    QString trigger = QStringLiteral("undo_then_recommit");
    QString contextStateHash;
    Model::CadTransaction rejectedTx;
};

struct LastCreatedFeatureDpo {
    bool valid = false;
    QString contextStateHash;
    int featureId = -1;
    QString typeId;
    QString name;
    Model::CadTransaction createTx;
};

struct ScopedDpoSpin {
    std::atomic_flag& flag;
    explicit ScopedDpoSpin(std::atomic_flag& f) noexcept : flag(f)
    {
        while (flag.test_and_set(std::memory_order_acquire)) {}
    }
    ~ScopedDpoSpin() noexcept { flag.clear(std::memory_order_release); }
};

} // namespace TubeCAD::Workspace::detail
