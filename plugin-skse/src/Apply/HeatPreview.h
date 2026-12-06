#pragma once

#include <atomic>

namespace Longwinter::Apply
{
    class HeatPreviewBoot
    {
    public:
        void Configure(bool enabled, bool supported)
        {
            if (!_configured) {
                _enabled.store(enabled && supported, std::memory_order_release);
                _configured = true;
            }
        }
        bool Enabled() const { return _enabled.load(std::memory_order_acquire); }

    private:
        bool _configured = false;
        std::atomic_bool _enabled{ false };
    };

    // The game thread owns the object. It withdraws the pointer before
    // releasing the object, and releases it only with no readers in flight.
    template <class Playback>
    class HeatPreviewPublication
    {
    public:
        void Publish(Playback& clip) { _playing.store(&clip); }
        bool Active() const { return _playing.load(std::memory_order_relaxed) != nullptr; }
        void Withdraw() { _playing.store(nullptr); }
        unsigned Readers() const { return _readers.load(); }

        template <class ReadPose>
        void Read(ReadPose read) noexcept
        {
            if (!Active()) {
                return;
            }
            // This count and the second load share the ordering of Withdraw
            // and Readers. The fast check above never grants access.
            _readers.fetch_add(1);
            if (auto* clip = _playing.load()) {
                read(*clip);
            }
            _readers.fetch_sub(1);
        }

    private:
        static_assert(std::atomic<Playback*>::is_always_lock_free && std::atomic<unsigned>::is_always_lock_free);
        std::atomic<Playback*> _playing{ nullptr };
        std::atomic<unsigned> _readers{ 0 };
    };
}
