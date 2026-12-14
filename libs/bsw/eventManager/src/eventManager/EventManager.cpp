#include "eventManager/EventManager.h"
#include <etl/error_handler.h>
#include <limits>

namespace eventManager
{

EventManager::EventManager(::etl::span<EventId const> eventIds, ::etl::span<AtomicCounter> counters)
: _eventIds(eventIds), _counters(counters)
{
    ETL_ASSERT(
        _eventIds.size() == _counters.size(), ETL_ERROR_GENERIC("EventManager: size mismatch"));

    for (auto& counter : _counters)
    {
        counter.store(0U);
    }
}

bool EventManager::reportEvent(EventId eventId)
{
    for (size_t i = 0U; i < _eventIds.size(); ++i)
    {
        if (_eventIds[i] == eventId)
        {
            Counter current = _counters[i].load();
            while (current < std::numeric_limits<Counter>::max())
            {
                // verificare si actualizare sigura in cazul accesului concurent
                // incrementare cu saturare, valoarea nu va ajunge la 0
                if (_counters[i].compare_exchange_weak(current, current + 1U))
                {
                    break;
                }
            }

            return true;
        }
    }

    return false;
}

bool EventManager::getCounter(EventId eventId, Counter& counter) const
{
    for (size_t i = 0U; i < _eventIds.size(); ++i)
    {
        if (_eventIds[i] == eventId)
        {
            counter = _counters[i].load();
            return true;
        }
    }

    return false;
}

size_t EventManager::getEventCount() const { return _eventIds.size(); }

bool EventManager::getEventAt(size_t index, EventId& eventId, Counter& counter) const
{
    if (index >= _eventIds.size())
    {
        return false;
    }

    eventId = _eventIds[index];
    counter = _counters[index].load();

    return true;
}

bool EventManager::restoreCounter(EventId const eventId, Counter const counter)
{
    for (size_t i = 0U; i < _eventIds.size(); ++i)
    {
        if (_eventIds[i] == eventId)
        {
            _counters[i].store(counter);
            return true;
        }
    }

    return false;
}

} // namespace eventManager
