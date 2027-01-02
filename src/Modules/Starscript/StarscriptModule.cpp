#include "StarscriptModule.h"
#include "StarscriptScriptApi.h"
#include "StarscriptInterface.h"

StarscriptModule::StarscriptModule() {
    name = "Starscript";
}

bool StarscriptModule::Initialize() {
    RegisterStarscriptInterface();
    Starscript::RegisterScriptApiBuiltins();
    return true;
}

void StarscriptModule::Shutdown() {}

void StarscriptModule::Update(float deltaTime) {}
