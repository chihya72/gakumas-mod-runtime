#pragma once

#include <string_view>

#include "nlohmann/json.hpp"

namespace GakumasMod::Runtime::Detail {
    enum class ReplacementMode { Invalid, Graft, Native };

    inline int ManifestProtocol(const nlohmann::json& manifest) {
        const auto protocol = manifest.find("runtimeProtocol");
        if (protocol == manifest.end()) return 1;
        if (!protocol->is_number_integer()) return 0;
        if (*protocol == 1) return 1;
        return *protocol == 2 ? 2 : 0;
    }

    inline ReplacementMode ReadReplacementMode(const nlohmann::json& item, const int protocol) {
        const auto mode = item.find("mode");
        if (mode == item.end() || *mode == "graft") return ReplacementMode::Graft;
        if (*mode == "native" && protocol == 2) return ReplacementMode::Native;
        return ReplacementMode::Invalid;
    }

    inline bool IsNativePrefabRule(const nlohmann::json& item, const std::string_view source,
        const std::string_view asset) {
        const auto type = item.find("type");
        const auto part = item.find("part");
        const bool matchesPart = part != item.end() && (
            (*part == "body" && source.ends_with("_body"))
            || (*part == "hair" && source.ends_with("_hair"))
            || (*part == "face" && source.ends_with("_face")));
        return source.starts_with("mdl_chr_") && source.find_first_of("/\\.") == std::string_view::npos
            && asset == source && matchesPart
            && (type == item.end() || *type == "GameObject" || *type == "UnityEngine.GameObject")
            && item.find("replaceWholeObject") == item.end()
            && item.find("attachToOriginal") == item.end();
    }
}
