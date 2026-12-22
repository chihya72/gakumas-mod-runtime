#pragma once

#include <filesystem>
#include <string>

// Everything this plugin reads or writes lives under <game root>/gakumas-mod.
// It used to sit in gakumas-local/, which belongs to the localisation plugin:
// two unrelated tools sharing one folder made it impossible to tell whose
// state was whose, and uninstalling either one took the other's data with it.
//
// The runtime chdirs to the game root at startup (main.cpp), so the relative
// paths below resolve there.  Callers that build an absolute path from the
// executable's directory use kRootName instead.
namespace GakumasMod::Paths {
    // IL2CPP and JSON consume UTF-8. Keep filesystem paths native until that boundary.
    inline std::string Utf8(const std::filesystem::path& path) {
        const auto bytes = path.u8string();
        return std::string(reinterpret_cast<const char*>(bytes.data()), bytes.size());
    }
    inline std::filesystem::path FromUtf8(const std::string& bytes) {
        return std::filesystem::u8path(bytes);
    }
    inline constexpr const char* kRootName = "gakumas-mod";

    inline bool HasNativeBase(const std::string& bundle) {
        std::error_code ec;
        const auto path = FromUtf8(bundle + ".native.bundle");
        if (!std::filesystem::is_regular_file(path, ec)) return false;
        const auto size = std::filesystem::file_size(path, ec);
        return !ec && size > 0;
    }

    inline std::filesystem::path Root() {
        return std::filesystem::path(".") / kRootName;
    }

    inline std::filesystem::path Config() { return Root() / "config.json"; }
    inline std::filesystem::path Mods() { return Root() / "mods"; }
    inline std::filesystem::path Profiles() { return Root() / "profiles"; }
    inline std::filesystem::path RuntimeLog() { return Root() / "mod-plugin.log"; }
    inline constexpr const char* kManagerLogName = "mod-manager.log";
}
