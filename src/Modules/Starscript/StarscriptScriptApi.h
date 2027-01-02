#pragma once
#include "StarscriptRuntime.h"
#include <vector>

namespace Starscript {

void RegisterScriptApiBuiltins();
Value CallScriptApi(Runtime& rt, const ScriptApi::Function& function, std::vector<Value>& args);
std::string DescribeScriptName(const std::string& name);
std::string ScriptSignature(const std::vector<SType>& params, const std::vector<std::string>& names, size_t minArgs, const SType& ret);

}
