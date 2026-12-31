#pragma once
#include "Runtime/SpawnVariable.h"
#include <atomic>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

struct ReplicatedPropertyUpdate {
    uint32_t netId = 0;
    std::string variableName;
    std::string value;

    uint64_t sourceConnectionId = 0;
};

struct ReplicatedEventCall {
    uint32_t netId = 0;
    std::string eventName;
    std::vector<std::pair<std::string, std::string>> params;
    bool reliable = true;
    uint64_t targetConnectionId = 0;

    uint64_t sourceConnectionId = 0;
};

struct ReplicatedActorSpawn {
    uint32_t netId = 0;
    std::string className;
    std::string graphPath;
    std::string actorKind;
    std::string persistentId;
    float posX = 0, posY = 0, posZ = 0;
    float rotX = 0, rotY = 0, rotZ = 0;
    float scaleX = 1, scaleY = 1, scaleZ = 1;
    std::vector<SpawnVariable> variables;
};

class NetworkBackend {
public:
    virtual ~NetworkBackend() = default;

    virtual bool IsHost() const = 0;
    virtual bool IsWorldReady() const { return true; }

    virtual bool HasAuthority() const { return IsHost(); }

    virtual void SendPropertyUpdate(const ReplicatedPropertyUpdate& update, bool isRelay) = 0;
    virtual void SendEventCall(const ReplicatedEventCall& call, bool isRelay) = 0;

    virtual void PollIncoming(std::vector<ReplicatedPropertyUpdate>& outProps,
                               std::vector<ReplicatedEventCall>& outEvents) = 0;

    virtual void RequestLocalPlayer(const std::string& device, int removeId) {}
    virtual uint32_t AllocateNetId() { return 0; }
    virtual void SendActorSpawn(const ReplicatedActorSpawn& spawn) {}
    virtual void PollIncomingSpawns(std::vector<ReplicatedActorSpawn>& outSpawns) {}
    virtual void SendActorDestroy(uint32_t netId) {}
    virtual void PollIncomingDestroys(std::vector<uint32_t>& outNetIds) {}
};

class NetworkBackendRegistry {
public:
    static NetworkBackendRegistry& Get();

    void Register(NetworkBackend* backend);
    void Unregister(NetworkBackend* backend);
    NetworkBackend* GetActive() const { return active.load(); }

    bool HasAuthority() const { NetworkBackend* b = active.load(); return !b || b->HasAuthority(); }
    bool IsHost() const { NetworkBackend* b = active.load(); return !b || b->IsHost(); }

private:
    std::atomic<NetworkBackend*> active{ nullptr };
};
