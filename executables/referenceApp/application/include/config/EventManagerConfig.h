#pragma once

#include <cstddef>
#include <cstdint>

namespace config
{

constexpr uint16_t EVENT_IDS[]
    = {0x0005U,
       0x0001U,
       0x0002U, // CAN bus OFF
       0x0003U,
       0x0004U};

constexpr uint32_t PERSISTENCE_SAVE_INTERVAL_MS = 10000U;

// Persistent storage configuration
constexpr size_t MAX_PERSISTENT_EVENTS = 64U;

// Magic Number + Format Version(poate fi si uint8) + sequence number +SAVED event count
//  4 + 2 + 4 + 2
constexpr size_t PERSISTENCE_HEADER_SIZE = 12U;
// /Event ID + Counter 2 bytes + 4 b
constexpr size_t PERSISTENCE_RECORD_SIZE = 6U;

constexpr size_t PERSISTENCE_DATA_SIZE
    = PERSISTENCE_HEADER_SIZE + MAX_PERSISTENT_EVENTS * PERSISTENCE_RECORD_SIZE; // 396 bytes

constexpr uint32_t EVENT_STORAGE_BLOCK_A = 0xA03U;
constexpr uint32_t EVENT_STORAGE_BLOCK_B = 0xA04U;

static_assert(
    sizeof(EVENT_IDS) / sizeof(EVENT_IDS[0]) <= MAX_PERSISTENT_EVENTS,
    "EventManager persistent storage capacity exceeded");

constexpr bool hasUniqueEventIds()
{
    constexpr size_t eventCount = sizeof(EVENT_IDS) / sizeof(EVENT_IDS[0]);

    for (size_t i = 0U; i < eventCount; ++i)
    {
        for (size_t j = i + 1U; j < eventCount; ++j)
        {
            if (EVENT_IDS[i] == EVENT_IDS[j])
            {
                return false;
            }
        }
    }

    return true;
}

static_assert(hasUniqueEventIds(), "EventManager configuration contains duplicate event IDs");
} // namespace config
