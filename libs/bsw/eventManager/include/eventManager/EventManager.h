#pragma once

#include "etl/span.h"
#include <etl/atomic.h>
#include <cstdint>

namespace eventManager
{

class EventManager
{
public:
    using EventId       = uint16_t;
    using Counter       = uint32_t;
    using AtomicCounter = ::etl::atomic<Counter>;

    EventManager(::etl::span<EventId const> eventIds, ::etl::span<AtomicCounter> counters);

    bool reportEvent(EventId eventId);
    bool getCounter(EventId eventId, Counter& counter) const;

    size_t getEventCount() const;
    bool getEventAt(size_t index, EventId& eventId, Counter& counter) const;

    // Must be called during initialization, before event reporting starts
    bool restoreCounter(EventId eventId, Counter counter);

private:
    ::etl::span<EventId const> _eventIds;
    ::etl::span<AtomicCounter> _counters;
};

} // namespace eventManager
