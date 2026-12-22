#pragma once

#include "ModRuntimeApi.h"

namespace GakumasMod::Runtime {
    bool Initialize();
    void Shutdown();
    // Manager resources only. Called on Unity's main thread.
    void* ManagerPrefab();
    GmrResult SetSessionModEnabled(const char* modIdUtf8, uint8_t enabled);
    // Logs what is currently attached to every patched renderer.  Info level,
    // main thread only.
    void AuditLivePatches(const char* reason);
}
