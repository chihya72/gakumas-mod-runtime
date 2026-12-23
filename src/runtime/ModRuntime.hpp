#pragma once

#include "ModRuntimeApi.h"
#include <string>

namespace GakumasMod::Runtime {
    bool Initialize();
    void Shutdown();
    GmrResult SetSessionModEnabled(const char* modIdUtf8, uint8_t enabled);
    bool NeedsActorReload(const std::string& modId);
    bool VerifyActorReload(const std::string& modId, bool enabled);
}
