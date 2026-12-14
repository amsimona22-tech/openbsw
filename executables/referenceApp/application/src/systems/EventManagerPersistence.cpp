#include "systems/EventManagerPersistence.h"
#include "app/DemoLogger.h"
#include <util/logger/Logger.h>
#include <algorithm>

namespace systems
{

using ::util::logger::DEMO;
using ::util::logger::Logger;

EventManagerPersistence::EventManagerPersistence(
    ::async::ContextType const context,
    ::eventManager::EventManager& eventManager,
    ::storage::IStorage& storage)
: _context(context)
, _timeout()
, _eventManager(eventManager)
, _storage(storage)
, _readBufferA(::etl::span<uint8_t>(_slotABuffer, ::config::PERSISTENCE_DATA_SIZE))
, _readBufferB(::etl::span<uint8_t>(_buffer, ::config::PERSISTENCE_DATA_SIZE))
, _writeBuffer(::etl::span<uint8_t const>(_buffer, ::config::PERSISTENCE_DATA_SIZE))
{
    setTransitionContext(context);
}

void EventManagerPersistence::init()
{
    //
    startRestore();
}

// init reading slot A
void EventManagerPersistence::startRestore()
{
    if (_restoreStarted)
    {
        return;
    }
    _restoreStarted = true;

    Logger::info(DEMO, "EventManager: starting EEPROM restore");

    _readJobA.init(
        ::config::EVENT_STORAGE_BLOCK_A,
        ::storage::StorageJob::JobDoneCallback::
            create<EventManagerPersistence, &EventManagerPersistence::onReadACompleted>(*this));

    _readJobA.initRead(_readBufferA);
    _storage.process(_readJobA);
}

void EventManagerPersistence::execute()
{
    if (_shutdownRequested)
    {
        if (!_writeInProgress && !_finalSaveStarted)
        {
            finishShutdown();
        }

        return;
    }

    (void)startSave();
}

void EventManagerPersistence::run()
{
    // bug fix
    _shutdownRequested = false;
    _finalSaveStarted  = false;

    if (_persistenceReady)
    {
        ::async::scheduleAtFixedRate(
            _context,
            *this,
            _timeout,
            ::config::PERSISTENCE_SAVE_INTERVAL_MS,
            ::async::TimeUnit::MILLISECONDS);

        Logger::info(
            DEMO,
            "EventManager: periodic save started, interval=%u ms",
            static_cast<unsigned int>(::config::PERSISTENCE_SAVE_INTERVAL_MS));
    }

    transitionDone();
}

void EventManagerPersistence::shutdown()
{
    _timeout.cancel();

    _shutdownRequested = true;

    Logger::info(DEMO, "EventManager: shutdown requested");

    if (!_writeInProgress)
    {
        finishShutdown();
    }
}

void EventManagerPersistence::finishShutdown()
{
    _finalSaveStarted = true;

    if (!startSave())
    {
        transitionDone();
    }
}

void EventManagerPersistence::writeUint16(uint8_t* const buffer, uint16_t const value)
{
    buffer[0] = static_cast<uint8_t>(value >> 8U);
    buffer[1] = static_cast<uint8_t>(value);
}

void EventManagerPersistence::writeUint32(uint8_t* const buffer, uint32_t const value)
{
    buffer[0] = static_cast<uint8_t>(value >> 24U);
    buffer[1] = static_cast<uint8_t>(value >> 16U);
    buffer[2] = static_cast<uint8_t>(value >> 8U);
    buffer[3] = static_cast<uint8_t>(value);
}

// prepare buffer
bool EventManagerPersistence::serialize(uint32_t const sequenceNumber)
{
    size_t const eventCount = _eventManager.getEventCount();

    if (eventCount > ::config::MAX_PERSISTENT_EVENTS)
    {
        return false;
    }

    // clean buffer
    std::fill_n(_buffer, ::config::PERSISTENCE_DATA_SIZE, uint8_t{0U});

    // header construction
    writeUint32(&_buffer[0], MAGIC_NUMBER); // to recognize the event EVNT
    writeUint16(&_buffer[4], FORMAT_VERSION);
    writeUint32(&_buffer[6], sequenceNumber);
    writeUint16(&_buffer[10], static_cast<uint16_t>(eventCount));

    size_t offset = ::config::PERSISTENCE_HEADER_SIZE;

    for (size_t currentEvent = 0U; currentEvent < eventCount; ++currentEvent)
    {
        ::eventManager::EventManager::EventId eventId = 0U;
        ::eventManager::EventManager::Counter counter = 0U;

        if (!_eventManager.getEventAt(currentEvent, eventId, counter))
        {
            return false;
        }

        writeUint16(&_buffer[offset], eventId);
        offset += sizeof(eventId);

        writeUint32(&_buffer[offset], counter);
        offset += sizeof(counter);
    }

    return true;
}

uint16_t EventManagerPersistence::readUint16(uint8_t const* const buffer)
{
    return static_cast<uint16_t>(
        (static_cast<uint16_t>(buffer[0]) << 8U) | static_cast<uint16_t>(buffer[1]));
}

uint32_t EventManagerPersistence::readUint32(uint8_t const* const buffer)
{
    return (static_cast<uint32_t>(buffer[0]) << 24U) | (static_cast<uint32_t>(buffer[1]) << 16U)
           | (static_cast<uint32_t>(buffer[2]) << 8U) | static_cast<uint32_t>(buffer[3]);
}

// check format
bool EventManagerPersistence::validateBuffer(uint32_t& sequenceNumber) const
{
    if (readUint32(&_buffer[0]) != MAGIC_NUMBER)
    {
        return false;
    }

    if (readUint16(&_buffer[4]) != FORMAT_VERSION)
    {
        return false;
    }

    uint16_t const eventCount = readUint16(&_buffer[10]);

    if (eventCount > ::config::MAX_PERSISTENT_EVENTS)
    {
        return false;
    }

    // Reject duplicate event IDs.
    for (size_t i = 0U; i < eventCount; ++i)
    {
        size_t const offset
            = ::config::PERSISTENCE_HEADER_SIZE + i * ::config::PERSISTENCE_RECORD_SIZE;

        uint16_t const eventId = readUint16(&_buffer[offset]);

        for (size_t j = 0U; j < i; ++j)
        {
            size_t const previousOffset
                = ::config::PERSISTENCE_HEADER_SIZE + j * ::config::PERSISTENCE_RECORD_SIZE;

            if (readUint16(&_buffer[previousOffset]) == eventId)
            {
                return false;
            }
        }
    }

    sequenceNumber = readUint32(&_buffer[6]);

    return true;
}

bool EventManagerPersistence::deserialize()
{
    uint32_t sequenceNumber = 0U;

    if (!validateBuffer(sequenceNumber))
    {
        return false;
    }

    uint16_t const eventCount = readUint16(&_buffer[10]);

    size_t offset = ::config::PERSISTENCE_HEADER_SIZE;

    for (size_t i = 0U; i < eventCount; ++i)
    {
        uint16_t const eventId = readUint16(&_buffer[offset]);

        offset += sizeof(eventId);

        uint32_t const counter = readUint32(&_buffer[offset]);

        offset += sizeof(counter);

        // Ignore events removed from the current configuration.
        (void)_eventManager.restoreCounter(eventId, counter);
    }

    return true;
}

bool EventManagerPersistence::isReadValid(
    ::storage::StorageJob& job, uint32_t& sequenceNumber) const
{
    if (!job.hasResult<::storage::StorageJob::Result::Success>())
    {
        return false;
    }

    if (job.getRead().getReadSize() != ::config::PERSISTENCE_DATA_SIZE)
    {
        return false;
    }

    return validateBuffer(sequenceNumber);
}

void EventManagerPersistence::onReadACompleted(::storage::StorageJob& job)
{
    _slotADataLoss = job.hasResult<::storage::StorageJob::Result::DataLoss>();
    Logger::info(
        DEMO,
        "EventManager: Slot A success=%u dataLoss=%u",
        static_cast<unsigned int>(job.hasResult<::storage::StorageJob::Result::Success>()),
        static_cast<unsigned int>(job.hasResult<::storage::StorageJob::Result::DataLoss>()));

    if (job.hasResult<::storage::StorageJob::Result::Error>())
    {
        _readError = true;
    }

    std::copy_n(_slotABuffer, ::config::PERSISTENCE_DATA_SIZE, _buffer);

    _slotAValid = isReadValid(job, _sequenceA);

    Logger::info(
        DEMO,
        "EventManager: Slot A valid=%u sequence=%u error=%u",
        static_cast<unsigned int>(_slotAValid),
        static_cast<unsigned int>(_sequenceA),
        static_cast<unsigned int>(job.hasResult<::storage::StorageJob::Result::Error>()));

    _readJobB.init(
        ::config::EVENT_STORAGE_BLOCK_B,
        ::storage::StorageJob::JobDoneCallback::
            create<EventManagerPersistence, &EventManagerPersistence::onReadBCompleted>(*this));

    _readJobB.initRead(_readBufferB);

    _storage.process(_readJobB);
}

void EventManagerPersistence::onReadBCompleted(::storage::StorageJob& job)
{
    _slotBDataLoss = job.hasResult<::storage::StorageJob::Result::DataLoss>();
    Logger::info(
        DEMO,
        "EventManager: Slot B success=%u dataLoss=%u",
        static_cast<unsigned int>(job.hasResult<::storage::StorageJob::Result::Success>()),
        static_cast<unsigned int>(job.hasResult<::storage::StorageJob::Result::DataLoss>()));

    if (job.hasResult<::storage::StorageJob::Result::Error>())
    {
        _readError = true;
    }

    _slotBValid = isReadValid(job, _sequenceB);
    Logger::info(
        DEMO,
        "EventManager: Slot B valid=%u sequence=%u error=%u",
        static_cast<unsigned int>(_slotBValid),
        static_cast<unsigned int>(_sequenceB),
        static_cast<unsigned int>(job.hasResult<::storage::StorageJob::Result::Error>()));

    finishRestore();
}

bool EventManagerPersistence::isSequenceNewer(uint32_t const candidate, uint32_t const reference)
{
    uint32_t const difference = candidate - reference;

    return (difference != 0U) && (difference < 0x80000000U); //?
}

void EventManagerPersistence::finishRestore()
{
    if (_slotAValid && (!_slotBValid || !isSequenceNewer(_sequenceB, _sequenceA)))
    {
        std::copy_n(_slotABuffer, ::config::PERSISTENCE_DATA_SIZE, _buffer);

        if (deserialize())
        {
            _lastSequence   = _sequenceA;
            _lastValidBlock = ::config::EVENT_STORAGE_BLOCK_A;

            _persistenceReady = !_readError;
        }
    }
    else if (_slotBValid)
    {
        if (deserialize())
        {
            _lastSequence   = _sequenceB;
            _lastValidBlock = ::config::EVENT_STORAGE_BLOCK_B;

            _persistenceReady = !_readError;
        }
    }
    else
    {
        _lastSequence   = 0U;
        _lastValidBlock = 0U;

        // No valid persistent copy available.
        // Leave persistence disabled until the cause has been classified.
        _persistenceReady = !_readError && _slotADataLoss && _slotBDataLoss;

        if (_persistenceReady)
        {
            Logger::info(
                DEMO,
                "EventManager: no valid persistent data, "
                "starting with zero counters");
        }
        else
        {
            Logger::error(
                DEMO,
                "EventManager: persistence disabled, "
                "restore failed");
        }
    }
    if (_lastValidBlock != 0U)
    {
        std::copy_n(_buffer, ::config::PERSISTENCE_DATA_SIZE, _lastSavedBuffer);

        _hasSavedSnapshot = true;
    }

    _restoreCompleted = true;

    Logger::info(
        DEMO,
        "EventManager: restore completed block=0x%X sequence=%u ready=%u",
        static_cast<unsigned int>(_lastValidBlock),
        static_cast<unsigned int>(_lastSequence),
        static_cast<unsigned int>(_persistenceReady));

    // notify LifecycleManager that component initialiation has been done
    transitionDone();
}

bool EventManagerPersistence::startSave()
{
    if (!_restoreCompleted || !_persistenceReady || _writeInProgress)
    {
        return false;
    }

    _pendingSequence = _lastSequence + 1U;

    // alternarea block urilor de salvare
    _pendingBlock = (_lastValidBlock == ::config::EVENT_STORAGE_BLOCK_A)
                        ? ::config::EVENT_STORAGE_BLOCK_B
                        : ::config::EVENT_STORAGE_BLOCK_A;

    if (!serialize(_pendingSequence))
    {
        Logger::error(DEMO, "EventManager: serialization failed");

        return false;
    }
    if (!hasSnapshotChanged())
    {
        Logger::debug(DEMO, "EventManager: snapshot unchanged, skipping save");

        return false;
    }

    _writeJob.init(
        _pendingBlock,
        ::storage::StorageJob::JobDoneCallback::
            create<EventManagerPersistence, &EventManagerPersistence::onWriteCompleted>(*this));

    _writeJob.initWrite(_writeBuffer);

    _writeInProgress = true;

    Logger::info(
        DEMO,
        "EventManager: saving block=0x%X sequence=%u",
        static_cast<unsigned int>(_pendingBlock),
        static_cast<unsigned int>(_pendingSequence));

    _storage.process(_writeJob);
    return true;
}

void EventManagerPersistence::onWriteCompleted(::storage::StorageJob& job)
{
    if (job.hasResult<::storage::StorageJob::Result::Success>())
    {
        // actualizare slot valid
        _lastSequence   = _pendingSequence;
        _lastValidBlock = _pendingBlock;

        std::copy_n(_buffer, ::config::PERSISTENCE_DATA_SIZE, _lastSavedBuffer);

        _hasSavedSnapshot = true;

        Logger::info(
            DEMO,
            "EventManager: save successful "
            "block=0x%X sequence=%u",
            static_cast<unsigned int>(_lastValidBlock),
            static_cast<unsigned int>(_lastSequence));
    }
    else
    {
        Logger::error(
            DEMO, "EventManager: save failed block=0x%X", static_cast<unsigned int>(_pendingBlock));
    }

    _writeInProgress = false;
    if (_shutdownRequested)
    {
        if (_finalSaveStarted)
        {
            Logger::info(DEMO, "EventManager: shutdown persistence completed");

            transitionDone();
        }
        else
        {
            ::async::execute(_context, *this);
        }
    }
}

bool EventManagerPersistence::hasSnapshotChanged() const
{
    if (!_hasSavedSnapshot)
    {
        return true;
    }
    constexpr size_t PERSISTENCE_EVENT_COUNT_OFFSET = 10U;
    return !std::equal(
        &_buffer[PERSISTENCE_EVENT_COUNT_OFFSET],
        _buffer + ::config::PERSISTENCE_DATA_SIZE,
        &_lastSavedBuffer[PERSISTENCE_EVENT_COUNT_OFFSET]);
}

} // namespace systems
