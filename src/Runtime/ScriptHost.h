#pragma once
#include "Core/ScriptApi.h"
#include <functional>
#include <memory>
#include <string>
#include <vector>

class Actor;
struct ActorAssetData;

namespace ScriptHost {

using RecordBuilder = std::function<std::unique_ptr<ActorAssetData>(const ScriptApi::DataType&)>;

void SetRecordBuilder(const RecordBuilder& builder);
bool RegisterType(const ScriptApi::DataType& type);
void UnregisterType(const ScriptApi::DataType& type);
Actor* SpawnRecord(const ScriptApi::DataType& type, const std::vector<ScriptApi::Value>& values);
void Broadcast(const std::string& scriptName, const std::vector<ScriptApi::Value>& values);

}
