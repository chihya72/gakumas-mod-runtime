#include "ModRuntimeApi.h"
#include "ModRuntimeCatalog.hpp"
#include "DriverPrecheck.hpp"
#include "ReapplyState.hpp"
#include "BodyRamp.hpp"
#include "ModPaths.hpp"

#include "nlohmann/json.hpp"

#include <Windows.h>

#ifdef NDEBUG
#undef NDEBUG
#endif
#include <cassert>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>

namespace GakumasMod::Log {
    void Info(const char*) {}
    void InfoFmt(const char*, ...) {}
    void Warn(const char*) {}
    void WarnFmt(const char*, ...) {}
    void Error(const char*) {}
    void ErrorFmt(const char*, ...) {}
    std::string Format(const char*, ...) { return {}; }
}

namespace GakumasMod::Runtime {
    GmrResult SetSessionModEnabled(const char*, uint8_t) {
        return GMR_OK;
    }
}

namespace {
    using json = nlohmann::json;

    void WriteText(const std::filesystem::path& path, const std::string& text) {
        std::filesystem::create_directories(path.parent_path());
        std::ofstream output(path, std::ios::binary | std::ios::trunc);
        assert(output);
        output << text;
        assert(output);
    }

    json ReadSnapshot() {
        GmrOwnedBuffer buffer{};
        assert(GakumasMod::Runtime::Catalog::GetModsJson(&buffer) == GMR_OK);
        assert(buffer.data != nullptr);
        const std::string text(static_cast<const char*>(buffer.data), buffer.size);
        GakumasMod::Runtime::Catalog::FreeBuffer(buffer.data);
        return json::parse(text);
    }

    const json& FindMod(const json& snapshot, const std::string& id) {
        for (const auto& mod : snapshot.at("mods")) {
            if (mod.at("id").get<std::string>() == id) return mod;
        }
        assert(false && "expected Mod not found");
        return snapshot.at("mods").front();
    }
}

// 批次 5：驱动器的必需引用预检必须**两个方向**都对 —— 缺引用的坏 sidecar 整体拒绝并写明缺什么，
// 正常包一个字都不许报（在原版上也报的闸门比没有闸门更坏）。
// 这段逻辑在 DriverPrecheck.hpp 里是纯的，所以能在这儿离线验，不用进游戏。
static void DriverPrecheckSmoke() {
    using GakumasMod::Runtime::LocalQuartzDriver;
    using GakumasMod::Runtime::MissingDriverReferences;

    LocalQuartzDriver driver;
    driver.type = "Skirt";
    driver.floats = { {"radius", 0.1f} };
    driver.ints = { {"layer", 2} };
    driver.vectors = { {"offset", {0.0f, 1.0f, 0.0f}} };
    driver.bones = { {"referenceBone", "LeftUpLeg"} };

    const auto everyFieldExists = [](const std::string&) { return true; };
    const auto everyBoneExists = [](const std::string&) { return true; };
    const auto noBone = [](const std::string&) { return false; };
    const auto onlyFloats = [&](const std::string& name) { return name == "radius"; };

    // 正常包：一项都不该报
    assert(MissingDriverReferences("S", driver, everyFieldExists, everyBoneExists).empty());

    // 骨找不到：报，且文案点名是哪根骨
    const auto missingBone = MissingDriverReferences("S", driver, everyFieldExists, noBone);
    assert(missingBone.size() == 1);
    assert(missingBone.front().find("LeftUpLeg") != std::string::npos);

    // 字段不存在：四张表逐张都要查到（int / vector / 骨引用的字段名都缺）
    const auto missingFields = MissingDriverReferences("S", driver, onlyFloats, everyBoneExists);
    assert(missingFields.size() == 3);
    assert(GakumasMod::Runtime::JoinMissingReferences(missingFields).find("layer")
           != std::string::npos);

    // 回调没给（resolveBone 为空那种）也算缺，不许当通过
    assert(!MissingDriverReferences("S", driver, everyFieldExists, nullptr).empty());
    assert(!MissingDriverReferences("S", driver, nullptr, everyBoneExists).empty());

    // 什么都没声明的驱动器没有必需引用 —— 不该被拦
    assert(MissingDriverReferences("S", LocalQuartzDriver{}, nullptr, nullptr).empty());
    std::cout << "DriverPrecheckSmoke passed\n";
}


int main() {
    static_assert(GmiBodyRamp::choose(1,0,2,3)==1);
    static_assert(GmiBodyRamp::choose(0,0,2,3)==2);
    static_assert(GmiBodyRamp::choose(0,0,0,3)==3);
    static_assert(GmiBodyRamp::choose(3,3,0,4)==4);
    static_assert(GmiBodyRamp::choose(3,3,2,4)==2);
    static_assert(GmiBodyRamp::choose(0,0,0,0)==0);
    static_assert(GmiBodyRamp::sceneRamp(1,2)==1);
    static_assert(GmiBodyRamp::sceneRamp(0,2)==2);
    static_assert(GmiBodyRamp::sceneRamp(0,0)==0);
    static_assert(GmiBodyRamp::choose(3,3,GmiBodyRamp::sceneRamp(0,2),4)==2);
    static_assert(GmiBodyRamp::choose(1,0,GmiBodyRamp::sceneRamp(0,2),4)==1);
    {
        const std::filesystem::path native = L"C:\\\u5b66\u30de\u30b9\\gakumas\\mods\\\u7f8e\u94c3\\hmsz.bundle";
        const auto utf8 = GakumasMod::Paths::Utf8(native);
        assert(utf8.find("\xe5\xad\xa6\xe3\x83\x9e\xe3\x82\xb9") != std::string::npos);
        assert(GakumasMod::Paths::FromUtf8(utf8) == native);
        const auto sample = std::filesystem::temp_directory_path() /
            (std::wstring(L"RC4_\u5b66\u30de\u30b9_\u7f8e\u94c3_") + std::to_wstring(GetCurrentProcessId()) + L".bundle");
        const auto name = GakumasMod::Paths::Utf8(sample);
        auto companion = sample;
        companion += L".native.bundle";
        assert(!std::filesystem::exists(companion));
        assert(!GakumasMod::Paths::HasNativeBase(name));
        std::ofstream(companion, std::ios::binary).close();
        assert(!GakumasMod::Paths::HasNativeBase(name));
        std::ofstream(companion, std::ios::binary) << "UnityFS";
        assert(GakumasMod::Paths::HasNativeBase(name));
        assert(std::filesystem::remove(companion));
    }
    {
        GakumasMod::Runtime::Detail::BundleActivity bundle;
        assert(!bundle.BeginUnload(true));  // another rule shares this bundle
        assert(bundle.BeginUse() && bundle.BeginUse());
        bundle.EndUse();
        assert(!bundle.BeginUnload(false));
        bundle.EndUse();
        assert(bundle.BeginUnload(false));
        assert(!bundle.BeginUse() && !bundle.BeginUnload(false));
        bundle.EndUnload();
        assert(bundle.BeginUse());  // enable again
        bundle.EndUse();
    }
    wchar_t tempBuffer[MAX_PATH]{};
    const auto length = GetTempPathW(MAX_PATH, tempBuffer);
    assert(length > 0 && length < MAX_PATH);
    const auto root = std::filesystem::path(tempBuffer) / "gakumas-mod-runtime-m2-smoke";
    std::error_code ec;
    std::filesystem::remove_all(root, ec);

    const auto mods = root / GakumasMod::Paths::kRootName / "mods";
    const auto bodyDir = mods / "body-enabled";
    const auto conflictDir = mods / "body-conflict";
    const auto hairDir = mods / "hair-disabled";
    const auto multiDir = mods / "multi-target";
    const auto missingDir = mods / "missing-bundle";
    const auto persistenceFailureADir = mods / "persist-failure-a";
    const auto persistenceFailureBDir = mods / "persist-failure-b";

    const auto bodyManifest = R"json({
      "schemaVersion": 2,
      "id": "body-enabled",
      "name": "Body Enabled",
      "priority": 2,
      "enabled": true,
      "replacements": [{
        "source": "mdl_chr_ttmr-cstm-0111_body",
        "part": "body",
        "bundle": "body.bundle"
      }]
    })json";
    const auto conflictManifest = R"json({
      "schemaVersion": 2,
      "id": "body-conflict",
      "name": "Body Conflict",
      "priority": 1,
      "enabled": true,
      "replacements": [{
        "source": "mdl_chr_ttmr-cstm-0111_body",
        "part": "body",
        "bundle": "body.bundle"
      }]
    })json";
    const auto hairManifest = R"json({
      "schemaVersion": 2,
      "id": "hair-disabled",
      "name": "Hair Disabled",
      "enabled": false,
      "replacements": [{
        "source": "mdl_chr_ttmr-hair-0023_hair",
        "part": "hair",
        "bundle": "hair.bundle"
      }]
    })json";
    const auto multiManifest = R"json({
      "schemaVersion": 2,
      "id": "multi-target",
      "name": "Multi Target",
      "replacements": [
        {"source": "mdl_chr_ttmr-cstm-0111_body", "part": "body", "bundle": "a.bundle"},
        {"source": "mdl_chr_ttmr-cstm-0112_body", "part": "body", "bundle": "b.bundle"}
      ]
    })json";
    const auto missingManifest = R"json({
      "schemaVersion": 2,
      "id": "missing-bundle",
      "name": "Missing Bundle",
      "replacements": [{
        "source": "mdl_chr_ttmr-cstm-0140_body",
        "part": "body",
        "bundle": "not-found.bundle"
      }]
    })json";
    const auto persistenceFailureAManifest = R"json({
      "schemaVersion": 2,
      "id": "persist-failure-a",
      "name": "Persist Failure A",
      "enabled": true,
      "replacements": [{
        "source": "mdl_chr_ttmr-cstm-0999_body",
        "part": "body",
        "bundle": "body.bundle"
      }]
    })json";
    const auto persistenceFailureBManifest = R"json({
      "schemaVersion": 2,
      "id": "persist-failure-b",
      "name": "Persist Failure B",
      "enabled": true,
      "replacements": [{
        "source": "mdl_chr_ttmr-cstm-0999_body",
        "part": "body",
        "bundle": "body.bundle"
      }]
    })json";

    WriteText(bodyDir / "mod.json", bodyManifest);
    WriteText(bodyDir / "body.bundle", "fixture");
    WriteText(conflictDir / "mod.json", conflictManifest);
    WriteText(conflictDir / "body.bundle", "fixture");
    WriteText(hairDir / "mod.json", hairManifest);
    WriteText(hairDir / "hair.bundle", "fixture");
    WriteText(multiDir / "mod.json", multiManifest);
    WriteText(multiDir / "a.bundle", "fixture");
    WriteText(multiDir / "b.bundle", "fixture");
    WriteText(missingDir / "mod.json", missingManifest);
    WriteText(persistenceFailureADir / "mod.json", persistenceFailureAManifest);
    WriteText(persistenceFailureADir / "body.bundle", "fixture");
    WriteText(persistenceFailureBDir / "mod.json", persistenceFailureBManifest);
    WriteText(persistenceFailureBDir / "body.bundle", "fixture");
    // PersistEnabled writes this exact sibling first. A directory at that path
    // makes the atomic temp-file creation fail deterministically without ACLs.
    std::filesystem::create_directory(persistenceFailureADir / "mod.json.gmr.tmp");

    const auto previous = std::filesystem::current_path();
    std::filesystem::current_path(root);
    GakumasMod::Runtime::Catalog::Refresh();
    GakumasMod::Runtime::Catalog::SetReady(true);

    const auto initial = ReadSnapshot();
    assert(initial.at("mods").size() == 7);
    assert(FindMod(initial, "body-enabled").at("configuredEnabled") == false);
    assert(FindMod(initial, "body-enabled").at("runtimeState") == "conflict_auto_disabled");
    assert(FindMod(initial, "body-enabled").at("conflict").at("withModId") == "body-conflict");
    assert(FindMod(initial, "body-conflict").at("configuredEnabled") == false);
    assert(FindMod(initial, "body-conflict").at("runtimeState") == "conflict_auto_disabled");
    assert(FindMod(initial, "body-conflict").at("conflict").at("withModId") == "body-enabled");
    assert(FindMod(initial, "hair-disabled").at("configuredEnabled") == false);
    assert(FindMod(initial, "hair-disabled").at("runtimeState") == "disabled");
    assert(FindMod(initial, "multi-target").at("manifestState") == "multiple_targets");
    assert(FindMod(initial, "missing-bundle").at("manifestState") == "missing_bundle");
    assert(FindMod(initial, "persist-failure-a").at("configuredEnabled") == true);
    assert(FindMod(initial, "persist-failure-a").at("registeredThisSession") == false);
    assert(FindMod(initial, "persist-failure-a").at("runtimeState") == "conflict_auto_disabled");
    assert(FindMod(initial, "persist-failure-b").at("configuredEnabled") == true);
    assert(FindMod(initial, "persist-failure-b").at("registeredThisSession") == false);
    assert(FindMod(initial, "persist-failure-b").at("runtimeState") == "conflict_auto_disabled");

    assert(GakumasMod::Runtime::Catalog::SetModEnabled("hair-disabled", 1) == GMR_OK);
    const auto afterEnable = ReadSnapshot();
    assert(FindMod(afterEnable, "hair-disabled").at("configuredEnabled") == true);
    assert(FindMod(afterEnable, "hair-disabled").at("registeredThisSession") == true);
    assert(FindMod(afterEnable, "hair-disabled").at("runtimeState") == "active");
    assert(FindMod(afterEnable, "hair-disabled").at("restartRequired") == false);

    assert(GakumasMod::Runtime::Catalog::SetModEnabled("body-enabled", 1) == GMR_OK);
    const auto afterFirstEnable = ReadSnapshot();
    assert(FindMod(afterFirstEnable, "body-enabled").at("runtimeState") == "active");
    assert(FindMod(afterFirstEnable, "body-conflict").at("runtimeState") == "disabled");
    assert(FindMod(afterFirstEnable, "body-conflict").at("conflict").is_null());

    assert(GakumasMod::Runtime::Catalog::SetModEnabled("body-conflict", 1)
           == GMR_E_TARGET_CONFLICT);
    const auto afterRejectedEnable = ReadSnapshot();
    assert(FindMod(afterRejectedEnable, "body-enabled").at("runtimeState") == "active");
    assert(FindMod(afterRejectedEnable, "body-enabled").at("configuredEnabled") == true);
    assert(FindMod(afterRejectedEnable, "body-conflict").at("configuredEnabled") == false);
    assert(FindMod(afterRejectedEnable, "body-conflict").at("runtimeState") == "conflict_enable_blocked");
    assert(FindMod(afterRejectedEnable, "body-conflict").at("conflict").at("withModId") == "body-enabled");

    assert(GakumasMod::Runtime::Catalog::SetModEnabled("body-enabled", 0) == GMR_OK);
    const auto afterWinnerDisable = ReadSnapshot();
    assert(FindMod(afterWinnerDisable, "body-enabled").at("runtimeState") == "disabled");
    assert(FindMod(afterWinnerDisable, "body-conflict").at("runtimeState") == "disabled");
    assert(FindMod(afterWinnerDisable, "body-conflict").at("conflict").is_null());

    assert(GakumasMod::Runtime::Catalog::SetModEnabled("body-conflict", 1) == GMR_OK);
    const auto afterSecondEnable = ReadSnapshot();
    assert(FindMod(afterSecondEnable, "body-conflict").at("runtimeState") == "active");
    assert(FindMod(afterSecondEnable, "body-enabled").at("runtimeState") == "disabled");

    std::filesystem::current_path(previous);
    std::filesystem::remove_all(root, ec);
    assert(!ec);
    DriverPrecheckSmoke();
    std::cout << "ModRuntimeCatalogSmoke passed\n";
    return 0;
}
