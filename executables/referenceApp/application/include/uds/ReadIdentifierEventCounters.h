#pragma once

#include "uds/jobs/DataIdentifierJob.h"

#include <eventManager/EventManager.h>
#include <cstdint>

namespace uds
{

class ReadIdentifierEventCounters : public DataIdentifierJob
{
public:
    explicit ReadIdentifierEventCounters(
        ::eventManager::EventManager const& eventManager,
        DiagSessionMask const sessionMask =
            DiagSession::ALL_SESSIONS());

private:
    DiagReturnCode::Type process(
        IncomingDiagConnection& connection,
        uint8_t const request[],
        uint16_t requestLength) override;

    uint8_t _implementedRequest[3];

    ::eventManager::EventManager const& _eventManager;
};

}