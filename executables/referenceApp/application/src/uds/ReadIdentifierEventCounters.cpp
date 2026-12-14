#include "uds/ReadIdentifierEventCounters.h"
#include "uds/connection/IncomingDiagConnection.h"

namespace uds
{

ReadIdentifierEventCounters::ReadIdentifierEventCounters(
    ::eventManager::EventManager const& eventManager,
    DiagSessionMask const sessionMask)
: DataIdentifierJob(_implementedRequest, sessionMask)
, _eventManager(eventManager)
{
    constexpr uint16_t identifier = 0xA100U;

    _implementedRequest[0] = 0x22U;
    _implementedRequest[1] = (identifier >> 8U) & 0xFFU;
    _implementedRequest[2] = identifier & 0xFFU;
}

DiagReturnCode::Type ReadIdentifierEventCounters::process(
    IncomingDiagConnection& connection,
    uint8_t const* const /* request */,
    uint16_t const /* requestLength */)
{
    PositiveResponse& response = connection.releaseRequestGetResponse();

    constexpr size_t EVENT_RECORD_SIZE =
        sizeof(::eventManager::EventManager::EventId)
        + sizeof(::eventManager::EventManager::Counter);

    size_t const eventCount = _eventManager.getEventCount();

    if (eventCount > response.getAvailableDataLength() / EVENT_RECORD_SIZE)
    {
        return DiagReturnCode::ISO_RESPONSE_TOO_LONG;
    }

    for (size_t i = 0U; i < eventCount; ++i)
    {
        ::eventManager::EventManager::EventId eventId = 0U;
        ::eventManager::EventManager::Counter counter = 0U;

        if (!_eventManager.getEventAt(i, eventId, counter))
        {
            return DiagReturnCode::ISO_GENERAL_PROGRAMMING_FAILURE;
        }

        if (!response.appendUint16(eventId)
            || !response.appendUint32(counter))
        {
            return DiagReturnCode::ISO_RESPONSE_TOO_LONG;
        }
    }

    (void)connection.sendPositiveResponseInternal(response.getLength(), *this);

    return DiagReturnCode::OK;
}

}