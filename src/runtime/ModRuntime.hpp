#pragma once

#include "ModRuntimeApi.h"
#include <string>

namespace GakumasMod::Runtime {
    bool Initialize();
    void Shutdown();
    GmrResult SetSessionModEnabled(const char* modIdUtf8, uint8_t enabled);
    // Logs what is currently attached to every patched renderer.  Info level,
    // main thread only.
    void AuditLivePatches(const char* reason);
    bool NeedsActorReload(const std::string& modId);
    bool VerifyActorReload(const std::string& modId, bool enabled);
}
