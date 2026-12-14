#pragma once

#include "config/EventManagerConfig.h"
#include <async/Async.h>
#include <async/IRunnable.h>
#include <etl/span.h>
#include <eventManager/EventManager.h>
#include <lifecycle/AsyncLifecycleComponent.h>
#include <storage/IStorage.h>
#include <storage/StorageJob.h>
#include <cstddef>
#include <cstdint>

namespace systems
{

class EventManagerPersistence
: public ::lifecycle::AsyncLifecycleComponent // integrare comp in lifecycle app
, private ::async::IRunnable
{
public:
    EventManagerPersistence(
        ::async::ContextType context,
        ::eventManager::EventManager& eventManager,
        ::storage::IStorage& storage);

    // no copy, async jobs, buffers
    EventManagerPersistence(EventManagerPersistence const&)            = delete;
    EventManagerPersistence& operator=(EventManagerPersistence const&) = delete;

    // lifecycle manager decides when these functions are called
    void init() final;     // AsyncLifecycleComponent
    void run() final;      // AsyncLifecycleComponent
    void shutdown() final; // AsyncLifecycleComponent

private:
    void execute() override;
    void startRestore();

    bool serialize(uint32_t sequenceNumber);

    bool validateBuffer(uint32_t& sequenceNumber) const;

    bool deserialize();

    static uint16_t readUint16(uint8_t const* buffer);
    static uint32_t readUint32(uint8_t const* buffer);

    static void writeUint16(uint8_t* buffer, uint16_t value);
    static void writeUint32(uint8_t* buffer, uint32_t value);

    void onReadACompleted(::storage::StorageJob& job);
    void onReadBCompleted(::storage::StorageJob& job);

    bool isReadValid(::storage::StorageJob& job, uint32_t& sequenceNumber) const;

    static bool isSequenceNewer(uint32_t candidate, uint32_t reference);

    void finishRestore();
    bool startSave();
    void finishShutdown();
    void onWriteCompleted(::storage::StorageJob& job);
    bool hasSnapshotChanged() const;

    // used for header of each snapshot
    static constexpr uint32_t MAGIC_NUMBER   = 0x45564E54U;
    static constexpr uint16_t FORMAT_VERSION = 1U;

    // unde ruleaza componenta, TASK_BSP
    ::async::ContextType const _context;
    // programeaza si anuleaza salvarea periodica
    ::async::TimeoutType _timeout;

    // read and restore counters
    ::eventManager::EventManager& _eventManager;
    // read and write jobs
    ::storage::IStorage& _storage;

    // used for serialize and deserialize, read B and write
    uint8_t _buffer[::config::PERSISTENCE_DATA_SIZE]{};
    // keeps read slot A data
    uint8_t _slotABuffer[::config::PERSISTENCE_DATA_SIZE]{};
    // ultimul snapshot slavat sau restaurat cu success
    uint8_t _lastSavedBuffer[::config::PERSISTENCE_DATA_SIZE]{};

    // checks if _lastSavedBuffer is valid
    bool _hasSavedSnapshot{false};

    // read slots
    // async operations. WE NEED VALID OBJECTS
    ::storage::StorageJob _readJobA;
    ::storage::StorageJob _readJobB;
    // write in A or B
    ::storage::StorageJob _writeJob;

    // ofera acces la bufferele deja alocate _buffer, _slotABuffer
    ::storage::StorageJob::Type::Read::BufferType _readBufferA;
    ::storage::StorageJob::Type::Read::BufferType _readBufferB;
    ::storage::StorageJob::Type::Write::BufferType _writeBuffer;

    bool _slotAValid{false};
    bool _slotBValid{false};
    bool _readError{false};     // problema de access la storage
    bool _slotADataLoss{false}; // date corupte sau memorie neinitializata
    bool _slotBDataLoss{false};

    uint32_t _sequenceA{0U};
    uint32_t _sequenceB{0U};

    // salvari reusite
    uint32_t _lastSequence{0U};
    // retine id ul blocului in care se afla ultimul snapshot valid
    uint32_t _lastValidBlock{0U};

    bool _restoreStarted{false};
    bool _restoreCompleted{false};
    bool _persistenceReady{false};

    bool _writeInProgress{false};

    uint32_t _pendingSequence{0U};
    uint32_t _pendingBlock{0U};

    bool _shutdownRequested{false};
    bool _finalSaveStarted{false};
};

} // namespace systems
