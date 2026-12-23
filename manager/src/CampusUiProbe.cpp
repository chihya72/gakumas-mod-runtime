#include "gkmm/CampusUiProbe.hpp"

#include "gkmm/ManagerLog.hpp"
#include "gkmm/ModPresentationModel.hpp"
#include "gkmm/RuntimeClient.hpp"
#include "gkmm/RuntimeModSnapshot.hpp"

#include <Windows.h>
#include <MinHook.h>

#include "../../src/deps/UnityResolve/UnityResolve.hpp"
// Same DLL since the manager moved in-tree, so the runtime's diagnostics are a
// direct call rather than another API entry.
#include "ModRuntime.hpp"
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <initializer_list>
#include <string>
#include <thread>
#include <unordered_set>
#include <vector>

namespace GakumasModManager {
    namespace {
        // Home menu entry + Mod management sheet.
        //
        // Facts established by the read-only probe stage, recorded in
        // docs/SIGNATURE_MATRIX.md:
        //
        //   * the out-game menu is Campus.OutGame.OutGameMenuPresenter, whose
        //     _commonView is a Campus.Common.MenuView;
        //   * MenuView._buttons / ._subButtons are SerializableDictionary keyed
        //     by MenuButtonSerializeType, not MenuButtonType;
        //   * dictionary insertion is not used by the current experiment.  The
        //     cloned CampusButton is recognised by identity in OnClicked;
        //   * MenuButtonType 21..43 (minus 31/36/40) never appear out-game.

        // ClearCache, always present in the out-game sub button row.  Only its
        // slot and wiring are wanted; the trash-can icon it ships with is
        // replaced below by the Costume icon, which is what this entry manages.
        constexpr std::int32_t kTemplateButtonType = 40;
        constexpr std::int32_t kEntryIconButtonType = 9;  // MenuButtonType.Costume

        using SetEventFn = void(UNITY_CALLING_CONVENTION*)(void* self, void* method);
        using EventSystemUpdateFn = void(UNITY_CALLING_CONVENTION*)(void* self, void* method);
        using PressFn = void(UNITY_CALLING_CONVENTION*)(void* self, void* method);
        using ObjectGetClassFn = void* (*)(void* obj);
        using ClassGetNameFn = const char* (*)(const void* klass);
        using ClassGetParentFn = void* (*)(void* klass);
        using ClassGetMethodsFn = const void* (*)(void* klass, void** iter);
        using MethodGetNameFn = const char* (*)(const void* method);
        using MethodGetParamCountFn = std::uint32_t(*)(const void* method);
        using MethodIsGenericFn = bool (*)(const void* method);
        using MethodFromNameFn = const void* (*)(void* klass, const char* name, int argc);
        using ClassInitFn = void (*)(void* klass);
        using RuntimeInvokeFn = void* (*)(const void* method, void* obj, void** params, void** exc);
        using ClassGetFieldsFn = void* (*)(void* klass, void** iter);
        using FieldGetNameFn = const char* (*)(void* field);
        using FieldGetTypeFn = const void* (*)(void* field);
        using FieldGetOffsetFn = std::size_t(*)(void* field);
        using MethodGetReturnTypeFn = const void* (*)(const void* method);
        using MethodGetParamFn = const void* (*)(const void* method, std::uint32_t index);
        using MethodGetFlagsFn = std::uint32_t(*)(const void* method, std::uint32_t* iflags);
        using TypeGetNameFn = char* (*)(const void* type);
        using Il2CppFreeFn = void (*)(void* ptr);
        using ClassGetTypeFn = const void* (*)(void* klass);
        using TypeGetObjectFn = void* (*)(const void* type);
        using ObjectUnboxFn = void* (*)(void* object);

        std::atomic<bool> g_started{false};

        SetEventFn g_setEventOriginal{};
        EventSystemUpdateFn g_eventSystemUpdateOriginal{};
        PressFn g_pressOriginal{};
        const void *g_destroy{}, *g_alive{}, *g_find{};
        const void *g_setText{}, *g_localize{};
        void* g_nativeText{};

        ObjectGetClassFn g_objectGetClass{};
        ClassGetNameFn g_classGetName{};
        ClassGetParentFn g_classGetParent{};
        ClassGetMethodsFn g_classGetMethods{};
        MethodGetNameFn g_methodGetName{};
        MethodGetParamCountFn g_methodGetParamCount{};
        MethodIsGenericFn g_methodIsGeneric{};
        MethodFromNameFn g_methodFromName{};
        ClassInitFn g_classInit{};
        RuntimeInvokeFn g_runtimeInvoke{};
        MethodGetParamFn g_methodGetParam{};
        TypeGetNameFn g_typeGetName{};
        Il2CppFreeFn g_il2cppFree{};
        ClassGetTypeFn g_classGetType{};
        TypeGetObjectFn g_typeGetObject{};
        ObjectUnboxFn g_objectUnbox{};

        UnityResolve::Class* g_menuPresenter{};
        UnityResolve::Field* g_commonViewField{};
        UnityResolve::Field* g_buttonField{};
        UnityResolve::Field* g_subButtonsField{};
        UnityResolve::Field* g_menuButtonIconField{};
        UnityResolve::Field* g_menuButtonIconSettingField{};

        // MethodInfo* resolved by name + parameter count.  Deliberately not
        // UnityResolve::Method: its overload matcher falls back to "first method
        // with this name" when the argument type names do not match, which
        // silently hands out a method of the wrong arity.  That is what made the
        // first build call Instantiate(original, position, rotation) with two
        // arguments and take the game down.
        const void* g_getSubButton{};
        const void* g_setCustomText{};
        const void* g_menuIconSettingGetSprite{};
        const void* g_imageSetSprite{};
        const void* g_cloneWithParent{};
        const void* g_getTransform{};
        const void* g_gameObjectGetTransform{};
        const void* g_gameObjectGetActiveInHierarchy{};
        const void* g_getParent{};
        const void* g_getGameObject{};
        const void* g_setActive{};
        const void* g_getComponentByType{};
        const void* g_getComponentsInChildrenByType{};
        const void* g_resourcesFindObjectsOfTypeAll{};
        const void* g_rectSetAnchoredPosition{};
        const void* g_rectGetSizeDelta{};
        const void* g_rectSetSizeDelta{};
        const void* g_rectSetPivot{};
        const void* g_rectSetAnchorMin{};
        const void* g_rectSetAnchorMax{};
        const void* g_masterManagerGetCostumeMaster{};
        const void* g_masterManagerGetCostumeHeadMaster{};
        const void* g_costumeMasterGetAll{};
        const void* g_costumeHeadMasterGetAll{};
        const void* g_costumeGetId{};
        const void* g_costumeGetName{};
        const void* g_costumeGetCharacter{};
        const void* g_costumeGetHeadId{};
        const void* g_costumeGetDefaultHeadId{};
        const void* g_costumeHeadGetId{};
        const void* g_costumeHeadGetName{};
        const void* g_costumeHeadGetCharacter{};
        const void* g_costumeHeadGetHairAssetId{};
        const void* g_characterGetName{};
        const void* g_commonCostumeThumbnailSet{};
        const void* g_costumeThumbnailSetShowDetail{};
        const void* g_thumbnailSetGestureEnabled{};

        void* g_commonCostumeThumbnailType{};

        struct ManagedArray {
            void* klass;
            void* monitor;
            void* bounds;
            std::uintptr_t length;
            void* items[1];
        };

        struct Vector2 {
            float x{};
            float y{};
        };

        struct GameTargetPresentation {
            void* costume{};
            void* costumeHead{};
            std::string displayText{"游戏内目标暂未解析"};
        };

        struct MasterCatalog {
            std::vector<void*> costumes;
            std::vector<void*> costumeHeads;
        };

        struct ModToggleBinding {
            void* button{};
            void* toggle{};
            void* statusText{};
            std::string modId;
            std::string detailPrefix;
            bool enabled{};
            bool displayedState{};
            bool visualRefreshPending{};
            bool clicked{};
        };

        std::vector<ModToggleBinding> g_toggleBindings;
        std::unordered_set<void*> g_ownedThumbnailComponents;

        std::atomic<bool> g_injectionFaulted{false};
        // Which EnsureEntry step was in flight, so a fault names its own cause
        // instead of leaving the whole function as the suspect.
        std::atomic<int> g_injectStep{0};
        struct MenuEntry {
            void* owner;
            void* button;
            void* handle;
            void* ownerHandle;
        };
        std::vector<MenuEntry> g_entries;

        void LogF(const char* format, ...) {
            char message[1024]{};
            va_list args;
            va_start(args, format);
            std::vsnprintf(message, sizeof(message), format, args);
            va_end(args);
            Log(message);
        }

        void LogErrorF(const char* format, ...) {
            char message[1024]{};
            va_list args;
            va_start(args, format);
            std::vsnprintf(message, sizeof(message), format, args);
            va_end(args);
            LogError(message);
        }

        UnityResolve::Class* FindClassAcrossAssemblies(
            const char* className,
            const char* namespaze,
            std::initializer_list<UnityResolve::Assembly*> preferred) {
            for (const auto candidate : preferred) {
                if (!candidate) continue;
                if (const auto found = candidate->Get(className, namespaze)) {
                    LogF("Mod menu: resolved %s.%s in %s.",
                         namespaze, className, candidate->name.c_str());
                    return found;
                }
            }
            for (const auto candidate : UnityResolve::assembly) {
                if (!candidate) continue;
                if (std::find(preferred.begin(), preferred.end(), candidate) != preferred.end()) {
                    continue;
                }
                if (const auto found = candidate->Get(className, namespaze)) {
                    LogF("Mod menu: resolved %s.%s in %s (fallback scan).",
                         namespaze, className, candidate->name.c_str());
                    return found;
                }
            }
            LogF("Mod menu: class %s.%s was not found in any loaded assembly.",
                 namespaze, className);
            return nullptr;
        }

        const char* ClassNameOf(void* object) {
            if (!object || !g_objectGetClass || !g_classGetName) return "<unknown>";
            const auto klass = g_objectGetClass(object);
            const auto name = klass ? g_classGetName(klass) : nullptr;
            return name ? name : "<unknown>";
        }

        // Exact resolution: name plus parameter count, walking the base chain and
        // skipping open generic definitions (runtime_invoke on one of those
        // faults).  Where a name still has several same-arity overloads, pick a
        // uniquely named entry point instead of guessing here.
        const void* FindMethodInClass(void* klass, const char* name, std::uint32_t argc) {
            if (!klass) return nullptr;
            // On an inflated generic class, iterating the method table can hand
            // back a MethodInfo with no generic context, which faults the moment
            // it is invoked.  The runtime's own lookup sets the class up first
            // and returns the inflated method, so try that before iterating.
            if (g_classInit) g_classInit(klass);
            if (g_methodFromName) {
                if (const auto found = g_methodFromName(klass, name, static_cast<int>(argc))) {
                    return found;
                }
            }
            if (!g_classGetMethods) return nullptr;
            for (; klass; klass = g_classGetParent ? g_classGetParent(klass) : nullptr) {
                void* iterator{};
                while (const auto method = g_classGetMethods(klass, &iterator)) {
                    if (g_methodIsGeneric && g_methodIsGeneric(method)) continue;
                    if (std::strcmp(g_methodGetName(method), name) == 0
                        && g_methodGetParamCount(method) == argc) {
                        return method;
                    }
                }
            }
            return nullptr;
        }

        const void* FindMethodOnObject(void* object, const char* name, std::uint32_t argc) {
            return object && g_objectGetClass
                ? FindMethodInClass(g_objectGetClass(object), name, argc)
                : nullptr;
        }

        // UnityResolve's RuntimeInvoke passes &arg for every argument, which is
        // only correct for value types -- reference arguments end up as a pointer
        // to the pointer and the callee reads garbage without failing.  Pack the
        // array here instead: object pointers go in directly, value types go in
        // as the address of the local holding them.
        // MethodInfo::methodPointer is the first field.  IL2CPP is AOT with
        // stripping, so a method the game never calls can have a live MethodInfo
        // and no compiled body -- invoking that faults instead of failing.
        void* CompiledBodyOf(const void* method) {
            return method ? *reinterpret_cast<void* const*>(method) : nullptr;
        }

        void* Call(
            const void* method,
            void* instance,
            std::initializer_list<void*> params,
            const char* label,
            bool* succeeded = nullptr) {
            if (succeeded) *succeeded = false;
            if (!method || !g_runtimeInvoke) {
                LogF("Mod menu: %s is not resolved.", label);
                return nullptr;
            }
            if (!CompiledBodyOf(method)) {
                LogF("Mod menu: %s has no compiled body (stripped); not called.", label);
                return nullptr;
            }
            void* argv[8]{};
            std::size_t index = 0;
            for (const auto param : params) {
                if (index >= 8) break;
                argv[index++] = param;
            }
            void* exception{};
            const auto result = g_runtimeInvoke(method, instance, argv, &exception);
            if (exception) {
                LogF("Mod menu: %s raised %s.", label, ClassNameOf(exception));
                return nullptr;
            }
            if (succeeded) *succeeded = true;
            return result;
        }

        template <typename TValue>
        bool CallValue(
            const void* method,
            void* instance,
            std::initializer_list<void*> params,
            const char* label,
            TValue& output) {
            const auto boxed = Call(method, instance, params, label);
            if (!boxed) return false;
            const auto value = g_objectUnbox
                ? g_objectUnbox(boxed)
                : static_cast<void*>(static_cast<char*>(boxed) + sizeof(void*) * 2);
            if (!value) return false;
            std::memcpy(&output, value, sizeof(output));
            return true;
        }

        void* ManagedTypeOf(UnityResolve::Class* klass) {
            if (!klass || !g_classGetType || !g_typeGetObject) return nullptr;
            const auto type = g_classGetType(klass->address);
            return type ? g_typeGetObject(type) : nullptr;
        }

        std::vector<void*> ComponentsInChildren(void* component, void* managedType) {
            std::vector<void*> components;
            if (!component || !managedType || !g_getComponentsInChildrenByType) return components;
            bool includeInactive = true;
            const auto array = static_cast<ManagedArray*>(Call(
                g_getComponentsInChildrenByType,
                component,
                {managedType, &includeInactive},
                "Component.GetComponentsInChildren(Type, bool)"));
            if (!array || array->length > 4096) return components;
            components.reserve(static_cast<std::size_t>(array->length));
            for (std::uintptr_t index = 0; index < array->length; ++index) {
                if (array->items[index]) components.push_back(array->items[index]);
            }
            return components;
        }

        void SetCampusText(void* text, const std::string& value, const char* label) {
            if (text) Call(g_localize,text,{UnityResolve::UnityType::String::New("")},"clear locale");
            if (text) Call(g_setText, text, {UnityResolve::UnityType::String::New(value)}, label);
        }

        std::string ManagedStringValue(
            void* instance,
            const void* getter,
            const char* label) {
            const auto managed = static_cast<UnityResolve::UnityType::String*>(
                Call(getter, instance, {}, label));
            if (!managed || managed->length <= 0) return {};
            const auto required = WideCharToMultiByte(
                CP_UTF8,
                WC_ERR_INVALID_CHARS,
                managed->start_char,
                managed->length,
                nullptr,
                0,
                nullptr,
                nullptr);
            if (required <= 0) return {};
            std::string result(static_cast<std::size_t>(required), '\0');
            const auto written = WideCharToMultiByte(
                CP_UTF8,
                WC_ERR_INVALID_CHARS,
                managed->start_char,
                managed->length,
                result.data(),
                required,
                nullptr,
                nullptr);
            if (written != required) return {};
            return result;
        }

        std::vector<void*> ReadManagedList(void* list, const char* label) {
            std::vector<void*> result;
            if (!list) return result;
            const auto getCount = FindMethodOnObject(list, "get_Count", 0);
            const auto getItem = FindMethodOnObject(list, "get_Item", 1);
            std::int32_t count{};
            if (!getCount || !getItem
                || !CallValue(getCount, list, {}, label, count)
                || count < 0 || count > 4096) {
                LogF("Mod menu: %s is not a readable managed list.", label);
                return result;
            }
            result.reserve(static_cast<std::size_t>(count));
            for (std::int32_t index = 0; index < count; ++index) {
                if (const auto item = Call(getItem, list, {&index}, label)) {
                    result.push_back(item);
                }
            }
            return result;
        }

        MasterCatalog LoadMasterCatalog() {
            MasterCatalog catalog;
            std::int32_t ascending = 0;
            const auto costumeMaster = Call(
                g_masterManagerGetCostumeMaster,
                nullptr,
                {},
                "MasterManager.get_CostumeMaster");
            const auto costumeHeadMaster = Call(
                g_masterManagerGetCostumeHeadMaster,
                nullptr,
                {},
                "MasterManager.get_CostumeHeadMaster");
            const auto costumes = Call(
                g_costumeMasterGetAll,
                costumeMaster,
                {&ascending},
                "CostumeMaster.GetAllWithSortByKey");
            const auto costumeHeads = Call(
                g_costumeHeadMasterGetAll,
                costumeHeadMaster,
                {&ascending},
                "CostumeHeadMaster.GetAllWithSortByKey");
            catalog.costumes = ReadManagedList(costumes, "Costume Master list");
            catalog.costumeHeads = ReadManagedList(costumeHeads, "CostumeHead Master list");
            LogF("Mod menu: game target catalog costumes=%zu heads=%zu.",
                 catalog.costumes.size(), catalog.costumeHeads.size());
            return catalog;
        }

        std::string CharacterNameOf(void* masterRecord, const void* getCharacter) {
            const auto character = Call(
                getCharacter, masterRecord, {}, "target Master.GetCharacter");
            return ManagedStringValue(
                character, g_characterGetName, "Character.get_Name");
        }

        std::string JoinGameTargetName(
            std::string characterName,
            std::string targetName,
            const ModCategory category) {
            if (characterName.empty()) characterName = "未知角色";
            if (targetName.empty()) {
                targetName = category == ModCategory::Costume
                    ? "未命名服装"
                    : "未命名发型";
            }
            return characterName + " · " + targetName;
        }

        GameTargetPresentation ResolveGameTarget(
            const ModPresentationItem& item,
            const MasterCatalog& catalog) {
            GameTargetPresentation result;
            if (item.targetMasterKey.empty() && item.targetSource.empty()) return result;

            if (item.category == ModCategory::Costume) {
                if (item.targetMasterKey.empty()) return result;
                for (const auto costume : catalog.costumes) {
                    if (ManagedStringValue(costume, g_costumeGetId, "Costume.get_Id")
                        != item.targetMasterKey) {
                        continue;
                    }
                    result.costume = costume;
                    result.displayText = JoinGameTargetName(
                        CharacterNameOf(costume, g_costumeGetCharacter),
                        ManagedStringValue(costume, g_costumeGetName, "Costume.get_Name"),
                        item.category);
                    return result;
                }
                return result;
            }

            void* matchedHead{};
            const auto targetKey = NormalizeHairAssetKey(
                item.targetMasterKey.empty() ? item.targetSource : item.targetMasterKey);
            std::string nearbyCandidates;
            std::size_t nearbyCandidateCount{};
            const auto characterSeparator = targetKey.find("-hair-");
            const auto characterKey = characterSeparator == std::string::npos
                ? std::string{}
                : targetKey.substr(0, characterSeparator);
            for (const auto head : catalog.costumeHeads) {
                const auto id = ManagedStringValue(
                    head, g_costumeHeadGetId, "CostumeHead.get_Id");
                const auto hairAssetId = ManagedStringValue(
                    head, g_costumeHeadGetHairAssetId, "CostumeHead.get_HairAssetId");
                const auto normalizedId = NormalizeHairAssetKey(id);
                const auto normalizedHairAssetId = NormalizeHairAssetKey(hairAssetId);
                if ((!targetKey.empty() && normalizedId == targetKey)
                    || (!targetKey.empty() && normalizedHairAssetId == targetKey)) {
                    matchedHead = head;
                    LogF(
                        "Mod menu: hair target resolved target=%s head=%s hairAsset=%s.",
                        targetKey.c_str(),
                        id.c_str(),
                        hairAssetId.c_str());
                    break;
                }
                if (!characterKey.empty() && nearbyCandidateCount < 8
                    && (normalizedId.rfind(characterKey, 0) == 0
                        || normalizedHairAssetId.rfind(characterKey, 0) == 0)) {
                    if (!nearbyCandidates.empty()) nearbyCandidates += ", ";
                    nearbyCandidates += id + "|" + hairAssetId;
                    ++nearbyCandidateCount;
                }
            }
            if (!matchedHead) {
                LogF(
                    "Mod menu: hair target unresolved target=%s candidates=%s.",
                    targetKey.c_str(),
                    nearbyCandidates.empty() ? "<none>" : nearbyCandidates.c_str());
                return result;
            }

            const auto headId = ManagedStringValue(
                matchedHead, g_costumeHeadGetId, "CostumeHead.get_Id");
            result.costumeHead = matchedHead;
            result.displayText = JoinGameTargetName(
                CharacterNameOf(matchedHead, g_costumeHeadGetCharacter),
                ManagedStringValue(
                    matchedHead, g_costumeHeadGetName, "CostumeHead.get_Name"),
                item.category);
            for (const auto costume : catalog.costumes) {
                const auto head = ManagedStringValue(
                    costume, g_costumeGetHeadId, "Costume.get_CostumeHeadId");
                const auto defaultHead = ManagedStringValue(
                    costume,
                    g_costumeGetDefaultHeadId,
                    "Costume.get_DefaultCostumeHeadId");
                if (head == headId || defaultHead == headId) {
                    result.costume = costume;
                    break;
                }
            }
            return result;
        }

        std::string TargetDetailPrefix(
            const ModCategory category,
            const std::string& targetDisplayText) {
            const auto prompt = category == ModCategory::Costume
                ? "在换装中选择："
                : "在发型中选择：";
            return std::string(prompt) + "\n" + targetDisplayText;
        }

        bool IsSettledStatus(const std::string& status) {
            return status == "启用中" || status == "已关闭";
        }

        std::string RowDetailText(
            const std::string& detailPrefix,
            const std::string& status) {
            return IsSettledStatus(status)
                ? detailPrefix
                : detailPrefix + "\n" + status;
        }

        void ConfigureThumbnailRect(void* rect) {
            if (!rect) return;
            Vector2 anchor{0.0f, 0.5f};
            Vector2 pivot{0.0f, 0.5f};
            Vector2 position{48.0f, 0.0f};
            Vector2 size{112.0f, 112.0f};
            Call(g_rectSetAnchorMin, rect, {&anchor}, "thumbnail set_anchorMin");
            Call(g_rectSetAnchorMax, rect, {&anchor}, "thumbnail set_anchorMax");
            Call(g_rectSetPivot, rect, {&pivot}, "thumbnail set_pivot");
            Call(g_rectSetAnchoredPosition,
                 rect,
                 {&position},
                 "thumbnail set_anchoredPosition");
            Call(g_rectSetSizeDelta, rect, {&size}, "thumbnail set_sizeDelta");
        }

        struct ThumbnailTemplateCandidate {
            void* component{};
            void* gameObject{};
            bool activeInHierarchy{true};
            Vector2 size{};
            float area{};
        };

        std::vector<ThumbnailTemplateCandidate> CollectThumbnailTemplateCandidates(
            void* managedType,
            const char* label,
            std::size_t& ownedCandidatesSkipped) {
            std::vector<ThumbnailTemplateCandidate> result;
            ownedCandidatesSkipped = 0;
            if (!managedType || !g_resourcesFindObjectsOfTypeAll) return result;

            const auto candidates = static_cast<ManagedArray*>(Call(
                g_resourcesFindObjectsOfTypeAll,
                nullptr,
                {managedType},
                label));
            if (!candidates || candidates->length == 0 || candidates->length > 4096) {
                return result;
            }

            for (std::uintptr_t index = 0; index < candidates->length; ++index) {
                const auto source = candidates->items[index];
                if (!source) continue;
                if (g_ownedThumbnailComponents.contains(source)) {
                    ++ownedCandidatesSkipped;
                    continue;
                }
                const auto sourceObject = Call(
                    g_getGameObject,
                    source,
                    {},
                    "thumbnail candidate get_gameObject");
                if (!sourceObject) continue;

                ThumbnailTemplateCandidate candidate;
                candidate.component = source;
                candidate.gameObject = sourceObject;
                if (g_gameObjectGetActiveInHierarchy) {
                    CallValue(
                        g_gameObjectGetActiveInHierarchy,
                        sourceObject,
                        {},
                        "thumbnail candidate get_activeInHierarchy",
                        candidate.activeInHierarchy);
                }
                const auto rect = Call(
                    g_getTransform,
                    source,
                    {},
                    "thumbnail candidate get_transform");
                if (rect) {
                    CallValue(
                        g_rectGetSizeDelta,
                        rect,
                        {},
                        "thumbnail candidate get_sizeDelta",
                        candidate.size);
                }
                const auto width = candidate.size.x < 0.0f
                    ? -candidate.size.x : candidate.size.x;
                const auto height = candidate.size.y < 0.0f
                    ? -candidate.size.y : candidate.size.y;
                candidate.area = width * height;
                result.push_back(candidate);
            }

            // Outfit screens load many live list cells. Their layout and button
            // state belong to the screen that is about to close, so they are a
            // poor cloning source. Prefer inactive game-owned templates, then
            // the largest original RectTransform for deterministic fallback.
            std::sort(result.begin(), result.end(), [](const auto& left, const auto& right) {
                if (left.activeInHierarchy != right.activeInHierarchy) {
                    return !left.activeInHierarchy;
                }
                if (left.area != right.area) return left.area > right.area;
                return left.component < right.component;
            });
            return result;
        }

        void RestoreThumbnailInteraction(void* thumbnail) {
            if (!thumbnail) return;
            const auto getButton = FindMethodOnObject(thumbnail, "get_Button", 0);
            const auto button = getButton
                ? Call(getButton, thumbnail, {}, "thumbnail get_Button")
                : nullptr;
            const auto setInteractable = FindMethodOnObject(
                button, "set_interactable", 1);
            if (!button || !setInteractable) return;
            bool interactable = true;
            Call(
                setInteractable,
                button,
                {&interactable},
                "restore thumbnail button interaction");
        }

        // Only Campus.Common.UI.CostumeThumbnailView is used as the template.
        // The outfit screen's CostumeListCellThumbnailView is a list-cell
        // wrapper: its RectTransform is driven by the grid layout and its Set
        // only forwards to the inner thumbnail, so cloning it produced a
        // shrunken icon whose long-press detail was never wired.  Set() on this
        // class registers the detail callback itself.
        //
        // Hair rows come through here too: Set takes ICostume, and master
        // CostumeHead implements ICostume just like Costume does.  The earlier
        // head-only path called the ThumbnailViewBase.Set(assetName) base
        // method instead, which swapped the sprite but left the derived view
        // uninitialised -- _emptyRoot stayed visible ("未设置" on top of the
        // correct icon) and no long-press detail callback was ever registered.
        bool AttachOfficialGameThumbnail(
            void* rowTransform,
            void* costume) {
            if (!rowTransform || !costume || !g_commonCostumeThumbnailType
                || !g_commonCostumeThumbnailSet || !g_resourcesFindObjectsOfTypeAll) {
                return false;
            }
            std::size_t ownedCandidatesSkipped = 0;
            const auto candidates = CollectThumbnailTemplateCandidates(
                g_commonCostumeThumbnailType,
                "Resources.FindObjectsOfTypeAll(CostumeThumbnailView)",
                ownedCandidatesSkipped);
            for (const auto& candidate : candidates) {
                const auto source = candidate.component;
                const auto sourceObject = candidate.gameObject;

                bool worldPositionStays = false;
                const auto cloneObject = Call(
                    g_cloneWithParent,
                    nullptr,
                    {sourceObject, rowTransform, &worldPositionStays},
                    "clone official costume thumbnail");
                const auto clone = cloneObject
                    ? Call(
                        g_getComponentByType,
                        cloneObject,
                        {g_commonCostumeThumbnailType},
                        "thumbnail clone GetComponent")
                    : nullptr;
                const auto rect = cloneObject
                    ? Call(
                        g_gameObjectGetTransform,
                        cloneObject,
                        {},
                        "thumbnail clone get_transform")
                    : nullptr;
                if (!clone || !rect) continue;
                g_ownedThumbnailComponents.emplace(clone);
                bool active = true;
                Call(g_setActive,
                     cloneObject,
                     {&active},
                     "activate official thumbnail clone");

                // Set() only registers the long-press detail callback when
                // IsShowDetailEnabled is on, and the outfit-list prefabs ship it
                // off.  Force both gates before Set so the clone owns the
                // interaction instead of inheriting the source screen's state.
                bool on = true;
                Call(g_costumeThumbnailSetShowDetail,
                     clone,
                     {&on},
                     "thumbnail set_IsShowDetailEnabled(true)");
                Call(g_thumbnailSetGestureEnabled,
                     clone,
                     {&on},
                     "thumbnail SetGestureEnabled(true)");

                bool succeeded = false;
                Call(g_commonCostumeThumbnailSet,
                     clone,
                     {costume},
                     "CostumeThumbnailView.Set(costume)",
                     &succeeded);
                if (!succeeded) {
                    active = false;
                    Call(g_setActive,
                         cloneObject,
                         {&active},
                         "hide failed thumbnail clone");
                    continue;
                }

                ConfigureThumbnailRect(rect);
                RestoreThumbnailInteraction(clone);
                LogF(
                    "Mod menu: official costume thumbnail attached source=%s object=%p active=%d sourceSize=%.1fx%.1f skippedOwned=%zu.",
                    ClassNameOf(source),
                    source,
                    candidate.activeInHierarchy ? 1 : 0,
                    candidate.size.x,
                    candidate.size.y,
                    ownedCandidatesSkipped);
                return true;
            }
            if (ownedCandidatesSkipped > 0) {
                LogF(
                    "Mod menu: skipped %zu manager-owned costume thumbnail template candidates.",
                    ownedCandidatesSkipped);
            }
            return false;
        }

        bool LoadPresentationModel(ModPresentationModel& model) {
            RuntimeClient runtime;
            std::string jsonText;
            if (!runtime.Connect() || !runtime.GetModsJson(jsonText)) {
                Log("Mod menu: Runtime snapshot refresh failed.");
                return false;
            }

            RuntimeModSnapshot snapshot;
            std::string parseError;
            if (!ParseRuntimeModSnapshot(jsonText, snapshot, parseError)) {
                LogF("Mod menu: Runtime snapshot parse failed: %s", parseError.c_str());
                return false;
            }

            model = BuildModPresentationModel(snapshot);
            LogF("Mod menu: presentation refreshed mods=%zu costume=%zu hair=%zu invalid=%zu.",
                 model.totalModCount,
                 model.costumeMods.size(),
                 model.hairMods.size(),
                 model.invalidModCount);
            return true;
        }

        void* ReadReferenceField(void* object, UnityResolve::Field* field) {
            return object && field && field->offset >= 0
                ? *reinterpret_cast<void**>(static_cast<char*>(object) + field->offset)
                : nullptr;
        }

        const void* FindNonGenericMethodInClass(
            void* klass,
            const char* name,
            const std::uint32_t argc) {
            if (!klass || !g_classGetMethods) return nullptr;
            for (; klass; klass = g_classGetParent ? g_classGetParent(klass) : nullptr) {
                if (g_classInit) g_classInit(klass);
                void* iterator{};
                while (const auto method = g_classGetMethods(klass, &iterator)) {
                    if (g_methodIsGeneric && g_methodIsGeneric(method)) continue;
                    if (std::strcmp(g_methodGetName(method), name) != 0 || g_methodGetParamCount(method) != argc)
                        continue;
                    // GetComponent(string) has the same arity. All three lookups here
                    // require a System.Type, including inactive-child traversal.
                    const auto type = g_methodGetParam(method, 0);
                    auto typeName = type ? g_typeGetName(type) : nullptr;
                    if (!typeName) continue;
                    const bool matches = std::strcmp(typeName, "System.Type") == 0;
                    g_il2cppFree(typeName);
                    if (matches) return method;
                }
            }
            return nullptr;
        }

        bool Alive(void* obj);

        void* EnsureEntry(void* presenter) {
            g_injectStep.store(1);
            if (!presenter || !g_commonViewField || g_commonViewField->offset < 0
                || !g_subButtonsField || g_subButtonsField->offset < 0
                || !g_buttonField || g_buttonField->offset < 0) {
                LogError("Mod menu: required presenter/view fields are unavailable; entry not injected.");
                return nullptr;
            }
            const auto view = *reinterpret_cast<void**>(
                static_cast<char*>(presenter) + g_commonViewField->offset);
            if (!view) return nullptr;
            std::erase_if(g_entries, [](const MenuEntry& entry) {
                if (Alive(entry.button) && Alive(entry.owner)) return false;
                UnityResolve::Invoke<void>("il2cpp_gchandle_free", entry.handle);
                UnityResolve::Invoke<void>("il2cpp_gchandle_free", entry.ownerHandle);
                return true;
            });
            for (const auto& entry : g_entries)
                if (entry.owner == view) return nullptr;

            g_injectStep.store(2);
            const auto dictionary = *reinterpret_cast<void**>(
                static_cast<char*>(view) + g_subButtonsField->offset);
            if (!dictionary) {
                LogError("Mod menu: MenuView._subButtons is null; entry not injected.");
                return nullptr;
            }
            LogF("Mod menu: step 2 view=%s dictionary=%s", ClassNameOf(view), ClassNameOf(dictionary));

            g_injectStep.store(3);
            std::int32_t templateType = kTemplateButtonType;
            const auto templateButton = Call(g_getSubButton, view, {&templateType},
                                             "MenuView.GetSubButton");
            if (!templateButton) {
                LogError("Mod menu: no template sub button; entry not injected.");
                return nullptr;
            }
            LogF("Mod menu: step 3 template=%s", ClassNameOf(templateButton));
            const auto templateCampusButton = ReadReferenceField(templateButton, g_buttonField);
            if (!templateCampusButton) {
                LogError("Mod menu: template has no CampusButton; entry not injected.");
                return nullptr;
            }

            g_injectStep.store(4);
            const auto templateTransform = Call(g_getTransform, templateButton, {},
                                                "Component.get_transform");
            g_injectStep.store(5);
            const auto parent = templateTransform
                ? Call(g_getParent, templateTransform, {}, "Transform.get_parent")
                : nullptr;
            if (!parent) {
                LogError("Mod menu: sub button parent not found; entry not injected.");
                return nullptr;
            }
            LogF("Mod menu: step 5 parent=%s", ClassNameOf(parent));

            // Object.Instantiate has several two-argument overloads, so go
            // straight to the uniquely named internal the parented overload
            // forwards to.  worldPositionStays=false keeps the layout group in
            // charge of placement.
            g_injectStep.store(6);
            bool worldPositionStays = false;
            const auto clone = Call(g_cloneWithParent, nullptr,
                                    {templateButton, parent, &worldPositionStays},
                                    "Object.Internal_CloneSingleWithParent");
            if (!clone) {
                LogError("Mod menu: clone returned null; entry not injected.");
                return nullptr;
            }
            LogF("Mod menu: step 6 clone=%s", ClassNameOf(clone));

            // Registering the clone in MenuView._subButtons so the game's own
            // SetEvent would wire it turned out to be a dead end: every insertion
            // path faults, including a direct call to Dictionary.Add's compiled
            // body.  It is not needed anyway -- Unity's EventSystem drives the
            // cloned Button regardless of whether the menu knows about it, so we
            // recognise our own Button in Button.Press and skip the menu's
            // bookkeeping entirely.
            g_injectStep.store(7);
            auto button = ReadReferenceField(clone, g_buttonField);
            auto handle = button ? UnityResolve::Invoke<void*>("il2cpp_gchandle_new", button, false) : nullptr;
            auto ownerHandle = UnityResolve::Invoke<void*>("il2cpp_gchandle_new", view, false);
            if (!handle || !ownerHandle) {
                if (handle) UnityResolve::Invoke<void>("il2cpp_gchandle_free", handle);
                if (ownerHandle) UnityResolve::Invoke<void>("il2cpp_gchandle_free", ownerHandle);
                if (const auto cloneObject = Call(g_getGameObject, clone, {}, "clone get_gameObject")) {
                    bool active = false;
                    Call(g_setActive, cloneObject, {&active}, "disable inert clone");
                }
                LogError("Mod menu: cloned entry has no CampusButton; injection disabled for this session.");
                g_injectionFaulted.store(true);
                return nullptr;
            }

            g_entries.push_back({view, button, handle, ownerHandle});
            LogF("Mod menu: entry injected into %s.", ClassNameOf(view));
            return clone;
        }

        // MenuButtonViewBase.SetIcon is private and reads _buttonType, which
        // still says ClearCache on the clone; ask the shared icon ScriptableObject
        // the clone already carries for another type's sprite instead.
        void ApplyIcon(void* button) {
            const auto setting = ReadReferenceField(button, g_menuButtonIconSettingField);
            const auto icon = ReadReferenceField(button, g_menuButtonIconField);
            if (!setting || !icon || !g_menuIconSettingGetSprite || !g_imageSetSprite) return;
            std::int32_t iconType = kEntryIconButtonType;
            const auto sprite = Call(g_menuIconSettingGetSprite,
                                     setting,
                                     {&iconType},
                                     "MenuButtonIconSetting.GetSprite");
            if (!sprite) {
                Log("Mod menu: no entry icon sprite; the template icon is kept.");
                return;
            }
            Call(g_imageSetSprite, icon, {sprite}, "entry Image.set_sprite");
        }

        void ApplyLabel(void* button) {
            if (!button) return;
            Call(g_setCustomText, button,
                 {UnityResolve::UnityType::String::New("MOD 管理")},
                 "MenuButtonViewBase.SetCustomText");
            ApplyIcon(button);
        }

        // ponytail: SEH around the two paths that drive live UI.  A wrong
        // signature here takes the whole game down, which is a terrible way to
        // find out; this turns it into a log line and disables the feature for
        // the session.  Drop the guard once the paths stop changing.
        void* GuardedEnsureEntry(void* presenter) {
            if (g_injectionFaulted.load()) return nullptr;
            __try {
                return EnsureEntry(presenter);
            }
            __except (EXCEPTION_EXECUTE_HANDLER) {
                g_injectionFaulted.store(true);
                LogErrorF("Mod menu: entry injection faulted at step %d; disabled for this session.",
                     g_injectStep.load());
                return nullptr;
            }
        }

        void GuardedApplyLabel(void* button) {
            __try {
                ApplyLabel(button);
            }
            __except (EXCEPTION_EXECUTE_HANDLER) {
                LogError("Mod menu: applying the entry label faulted.");
            }
        }

        const ModPresentationItem* FindPresentedMod(
            const ModPresentationModel& model,
            const std::string& modId) {
            for (const auto& item : model.costumeMods) {
                if (item.modId == modId) return &item;
            }
            for (const auto& item : model.hairMods) {
                if (item.modId == modId) return &item;
            }
            return nullptr;
        }

        void ApplyPresentationModelToToggleBindings(
            const ModPresentationModel& model) {
            for (auto& binding : g_toggleBindings) {
                const auto item = FindPresentedMod(model, binding.modId);
                if (!item) continue;
                binding.enabled = item->configuredEnabled;
                binding.displayedState = item->configuredEnabled;
                binding.visualRefreshPending = true;
                SetCampusText(
                    binding.statusText,
                    RowDetailText(binding.detailPrefix, item->statusText),
                    "refresh Mod row after toggle");
            }
        }

        bool HandleModToggle(ModToggleBinding* binding) {
            const bool desired = !binding->enabled;
            RuntimeClient runtime;
            const auto result = runtime.Connect()
                ? runtime.SetModEnabled(binding->modId, desired)
                : static_cast<GmrResult>(GMR_E_NOT_INITIALIZED);
            if (result != GMR_OK) {
                if (result == GMR_E_TARGET_CONFLICT) {
                    ModPresentationModel refreshed;
                    if (LoadPresentationModel(refreshed)) {
                        ApplyPresentationModelToToggleBindings(refreshed);
                        const auto item = FindPresentedMod(refreshed, binding->modId);
                        LogF(
                            "Mod menu: conflicting enable rejected mod=%s status=%s.",
                            binding->modId.c_str(),
                            item ? item->statusText.c_str() : "conflict");
                        return true;
                    }
                }
                binding->displayedState = binding->enabled;
                binding->visualRefreshPending = true;
                SetCampusText(
                    binding->statusText,
                    RowDetailText(
                        binding->detailPrefix,
                        "写入失败（错误 " + std::to_string(result) + "）"),
                    "set Mod write error");
                LogF("Mod menu: setModEnabled failed mod=%s enabled=%d result=%u.",
                     binding->modId.c_str(), desired, result);
                return true;
            }

            binding->enabled = desired;
            auto displayed = desired;
            std::string status = desired ? "启用中" : "已关闭";
            ModPresentationModel refreshed;
            if (LoadPresentationModel(refreshed)) {
                ApplyPresentationModelToToggleBindings(refreshed);
                if (const auto item = FindPresentedMod(refreshed, binding->modId)) {
                    displayed = item->configuredEnabled;
                    status = item->statusText;
                }
            }
            else {
                binding->displayedState = displayed;
                binding->visualRefreshPending = true;
                SetCampusText(
                    binding->statusText,
                    RowDetailText(binding->detailPrefix, status),
                    "set Mod hot-toggle status");
            }
            LogF("Mod menu: setModEnabled succeeded mod=%s enabled=%d status=%s.",
                 binding->modId.c_str(), displayed, status.c_str());
            GakumasMod::Runtime::AuditLivePatches("just after toggle");
            return true;
        }

#include "ManagerScreen.inl"

        void UNITY_CALLING_CONVENTION SetEventHook(void* self, void* method) {
            // Clone while the menu is being initialised, then re-apply the label
            // after the original call in case it restyles nearby entries.
            const auto injected = GuardedEnsureEntry(self);
            if (g_setEventOriginal) g_setEventOriginal(self, method);
            GuardedApplyLabel(injected);
        }

        bool Install(UnityResolve::Method* target, void* detour, void** original, const char* label) {
            if (!target || !target->function) {
                LogF("Mod menu: %s was not found; that hook is skipped.", label);
                return false;
            }
            if (MH_CreateHook(target->function, detour, original) != MH_OK
                || MH_EnableHook(target->function) != MH_OK) {
                LogF("Mod menu: failed to install the %s hook.", label);
                return false;
            }
            return true;
        }

        void ProbeThread() {
            HMODULE gameAssembly{};
            for (int attempt = 0; attempt < 600 && !gameAssembly; ++attempt) {
                gameAssembly = GetModuleHandleW(L"GameAssembly.dll");
                if (!gameAssembly) std::this_thread::sleep_for(std::chrono::milliseconds(100));
            }
            if (!gameAssembly) {
                Log("Mod menu: GameAssembly.dll was not found.");
                return;
            }

            const auto import = [gameAssembly](const char* name) {
                return GetProcAddress(gameAssembly, name);
            };
            g_objectGetClass = reinterpret_cast<ObjectGetClassFn>(import("il2cpp_object_get_class"));
            g_classGetName = reinterpret_cast<ClassGetNameFn>(import("il2cpp_class_get_name"));
            g_classGetParent = reinterpret_cast<ClassGetParentFn>(import("il2cpp_class_get_parent"));
            g_classGetMethods = reinterpret_cast<ClassGetMethodsFn>(import("il2cpp_class_get_methods"));
            g_methodGetName = reinterpret_cast<MethodGetNameFn>(import("il2cpp_method_get_name"));
            g_methodGetParamCount = reinterpret_cast<MethodGetParamCountFn>(
                import("il2cpp_method_get_param_count"));
            g_methodIsGeneric = reinterpret_cast<MethodIsGenericFn>(import("il2cpp_method_is_generic"));
            g_methodFromName = reinterpret_cast<MethodFromNameFn>(import("il2cpp_class_get_method_from_name"));
            g_classInit = reinterpret_cast<ClassInitFn>(import("il2cpp_runtime_class_init"));
            g_runtimeInvoke = reinterpret_cast<RuntimeInvokeFn>(import("il2cpp_runtime_invoke"));
            g_methodGetParam = reinterpret_cast<MethodGetParamFn>(import("il2cpp_method_get_param"));
            g_typeGetName = reinterpret_cast<TypeGetNameFn>(import("il2cpp_type_get_name"));
            g_il2cppFree = reinterpret_cast<Il2CppFreeFn>(import("il2cpp_free"));
            g_classGetType = reinterpret_cast<ClassGetTypeFn>(import("il2cpp_class_get_type"));
            g_typeGetObject = reinterpret_cast<TypeGetObjectFn>(import("il2cpp_type_get_object"));
            g_objectUnbox = reinterpret_cast<ObjectUnboxFn>(import("il2cpp_object_unbox"));
            if (!g_objectGetClass || !g_classGetMethods || !g_methodGetName
                || !g_methodGetParam || !g_typeGetName || !g_il2cppFree
                || !g_methodGetParamCount || !g_runtimeInvoke || !g_classGetType
                || !g_typeGetObject || !g_objectUnbox) {
                LogError("Mod menu: required il2cpp exports are missing; entry disabled.");
                return;
            }

            UnityResolve::Init(gameAssembly, UnityResolve::Mode::Il2Cpp, false);
            UnityResolve::ThreadAttach();

            const auto assembly = UnityResolve::Get("Assembly-CSharp.dll");
            const auto core = UnityResolve::Get("UnityEngine.CoreModule.dll");
            const auto ui = UnityResolve::Get("UnityEngine.UI.dll");
            const auto submodule = UnityResolve::Get("campus-submodule.Runtime.dll");
            g_menuPresenter = assembly ? assembly->Get("MenuPresenter", "Campus.Common") : nullptr;
            const auto menuView = assembly ? assembly->Get("MenuView", "Campus.Common") : nullptr;
            const auto buttonViewBase = assembly ? assembly->Get("MenuButtonViewBase", "Campus.Common") : nullptr;
            const auto buttonBase = submodule
                ? submodule->Get("CampusButtonBase", "Campus.Common")
                : nullptr;
            if (!g_menuPresenter || !menuView || !buttonViewBase || !buttonBase) {
                LogErrorF("Mod menu: entry classes missing presenter=%d view=%d buttonView=%d "
                     "buttonBase=%d; entry disabled.",
                     g_menuPresenter != nullptr, menuView != nullptr,
                     buttonViewBase != nullptr, buttonBase != nullptr);
                return;
            }

            const auto text=FindClassAcrossAssemblies("CampusText","Campus.Common",{submodule,assembly});
            const auto footerClass=assembly->Get("OutGameFooterPresenter","Campus.OutGame");
            const auto nativeCanvas=FindClassAcrossAssemblies("CampusCanvas","Campus.Common",{assembly,submodule});
            const auto title=FindClassAcrossAssemblies("OverlayTitleView","Campus.Common",{assembly,submodule});
            const auto toggle=FindClassAcrossAssemblies("SwitchButton","Campus.Common",{assembly,submodule});
            const auto rebuild=ui ? ui->Get("LayoutRebuilder","UnityEngine.UI") : nullptr;
            if (!text || !footerClass || !title || !toggle || !nativeCanvas || !rebuild) return;
            g_nativeText=ManagedTypeOf(text);
    uiApi.sceneType=ManagedTypeOf(assembly->Get("OutGameScenePresenter","Campus.OutGame"));
    if (auto home=assembly->Get("Home3DManager","Campus.OutGame"))
        uiApi.homeManager=home->address;
    if (auto fades=assembly->Get("CanvasGroupExtensions","Campus.Common.Extensions"))
        uiApi.fade=FindMethodInClass(fades->address,"DOFadeBlocking",3);
    auto cancel=FindClassAcrossAssemblies("CancellationTokenSource","System.Threading",{UnityResolve::Get("mscorlib.dll")});
    if (!cancel || !uiApi.sceneType) return;
    uiApi.cancelClass=cancel->address;
            g_setText=FindMethodInClass(text->address,"set_text",1);
            g_localize=FindMethodInClass(text->address,"set_LocalizeKey",1);
            uiApi.layout=FindMethodInClass(rebuild->address,"ForceRebuildLayoutImmediate",1);
            uiApi.title=ManagedTypeOf(title);
            uiApi.canvas=ManagedTypeOf(nativeCanvas);
            uiApi.canvasGroup=ManagedTypeOf(FindClassAcrossAssemblies("CanvasGroup","UnityEngine",
                {UnityResolve::Get("UnityEngine.UIModule.dll"),core}));
            uiApi.toggle=ManagedTypeOf(toggle);
            uiApi.switchSet=FindMethodInClass(toggle->address,"SetIsOn",2);
            uiApi.switchDisabled=FindMethodInClass(toggle->address,"SetDisabled",1);
            uiApi.button=ManagedTypeOf(buttonBase);
            uiApi.transition=ManagedTypeOf(FindClassAcrossAssemblies("GlassButtonTransitionView","Campus.Common",{assembly,submodule}));
            auto tabType=[&](const char* name) {
                return ManagedTypeOf(FindClassAcrossAssemblies(name,"Campus.Common.UI",{assembly,submodule}));
            };
            uiApi.tab=tabType("CampusSimpleTab");
            uiApi.group=tabType("CampusSimpleTabButtonGroup");
            uiApi.tabButton=tabType("CampusSimpleTabButton");
            uiApi.page=tabType("CampusSimpleTabPage");
            // OverlayTitleView also has SetTitle(OverlayTitleParam).
            void* iter=nullptr;
            while (auto m=g_classGetMethods(title->address,&iter)) {
                if (std::strcmp(g_methodGetName(m),"SetTitle") || g_methodGetParamCount(m)!=1) continue;
                auto name=g_typeGetName(g_methodGetParam(m,0));
                if (name && std::strcmp(name,"System.String")==0) uiApi.setTitle=m;
                if (name) g_il2cppFree(name);
            }
            const auto menuButtonIconSetting = assembly
                ? assembly->Get("MenuButtonIconSetting", "Campus.Common") : nullptr;
            const auto image = ui ? ui->Get("Image", "UnityEngine.UI") : nullptr;
            uiApi.image=ManagedTypeOf(image);
            uiApi.blur=ManagedTypeOf(FindClassAcrossAssemblies("BackgroundBlur","Campus.Common",{submodule,assembly}));
            uiApi.glass=ManagedTypeOf(FindClassAcrossAssemblies("CampusGlass","Campus.Common",{submodule,assembly}));
            const auto eventSystem = ui
                ? ui->Get("EventSystem", "UnityEngine.EventSystems") : nullptr;
            const auto rectTransform = core
                ? core->Get("RectTransform", "UnityEngine") : nullptr;
            const auto resources = core
                ? core->Get("Resources", "UnityEngine") : nullptr;
            const auto masterManager = assembly
                ? assembly->Get("MasterManager", "Campus.Common.Master") : nullptr;
            const auto costumeMaster = assembly
                ? assembly->Get("CostumeMaster", "Campus.Common.Master") : nullptr;
            const auto costumeHeadMaster = assembly
                ? assembly->Get("CostumeHeadMaster", "Campus.Common.Master") : nullptr;
            const auto costume = assembly
                ? assembly->Get("Costume", "Campus.Common.Proto.Client.Master") : nullptr;
            const auto costumeHead = assembly
                ? assembly->Get("CostumeHead", "Campus.Common.Proto.Client.Master") : nullptr;
            const auto character = assembly
                ? assembly->Get("Character", "Campus.Common.Proto.Client.Master") : nullptr;
            const auto commonCostumeThumbnail = assembly
                ? assembly->Get("CostumeThumbnailView", "Campus.Common.UI")
                : nullptr;
            g_commonViewField = g_menuPresenter->Get<UnityResolve::Field>("_commonView");
            g_subButtonsField = menuView->Get<UnityResolve::Field>("_subButtons");
            g_buttonField = buttonViewBase->Get<UnityResolve::Field>("_button");
            g_menuButtonIconField = buttonViewBase->Get<UnityResolve::Field>("_icon");
            g_menuButtonIconSettingField =
                buttonViewBase->Get<UnityResolve::Field>("_setting");
            g_getSubButton = FindMethodInClass(menuView->address, "GetSubButton", 1);
            g_setCustomText = FindMethodInClass(buttonViewBase->address, "SetCustomText", 1);
            g_menuIconSettingGetSprite = menuButtonIconSetting
                ? FindMethodInClass(menuButtonIconSetting->address, "GetSprite", 1)
                : nullptr;
            g_imageSetSprite = image
                ? FindMethodInClass(image->address, "set_sprite", 1) : nullptr;
            g_resourcesFindObjectsOfTypeAll = resources
                ? FindNonGenericMethodInClass(
                    resources->address, "FindObjectsOfTypeAll", 1)
                : nullptr;
            g_rectSetAnchoredPosition = rectTransform
                ? FindMethodInClass(rectTransform->address, "set_anchoredPosition", 1)
                : nullptr;
            g_rectGetSizeDelta = rectTransform
                ? FindMethodInClass(rectTransform->address, "get_sizeDelta", 0)
                : nullptr;
            g_rectSetSizeDelta = rectTransform
                ? FindMethodInClass(rectTransform->address, "set_sizeDelta", 1)
                : nullptr;
            g_rectSetPivot = rectTransform
                ? FindMethodInClass(rectTransform->address, "set_pivot", 1)
                : nullptr;
            g_rectSetAnchorMin = rectTransform
                ? FindMethodInClass(rectTransform->address, "set_anchorMin", 1)
                : nullptr;
            g_rectSetAnchorMax = rectTransform
                ? FindMethodInClass(rectTransform->address, "set_anchorMax", 1)
                : nullptr;
            g_masterManagerGetCostumeMaster = masterManager
                ? FindMethodInClass(masterManager->address, "get_CostumeMaster", 0)
                : nullptr;
            g_masterManagerGetCostumeHeadMaster = masterManager
                ? FindMethodInClass(masterManager->address, "get_CostumeHeadMaster", 0)
                : nullptr;
            g_costumeMasterGetAll = costumeMaster
                ? FindMethodInClass(
                    costumeMaster->address, "GetAllWithSortByKey", 1)
                : nullptr;
            g_costumeHeadMasterGetAll = costumeHeadMaster
                ? FindMethodInClass(
                    costumeHeadMaster->address, "GetAllWithSortByKey", 1)
                : nullptr;
            g_costumeGetId = costume
                ? FindMethodInClass(costume->address, "get_Id", 0) : nullptr;
            g_costumeGetName = costume
                ? FindMethodInClass(costume->address, "get_Name", 0) : nullptr;
            g_costumeGetCharacter = costume
                ? FindMethodInClass(costume->address, "GetCharacter", 0) : nullptr;
            g_costumeGetHeadId = costume
                ? FindMethodInClass(costume->address, "get_CostumeHeadId", 0) : nullptr;
            g_costumeGetDefaultHeadId = costume
                ? FindMethodInClass(
                    costume->address, "get_DefaultCostumeHeadId", 0)
                : nullptr;
            g_costumeHeadGetId = costumeHead
                ? FindMethodInClass(costumeHead->address, "get_Id", 0) : nullptr;
            g_costumeHeadGetName = costumeHead
                ? FindMethodInClass(costumeHead->address, "get_Name", 0) : nullptr;
            g_costumeHeadGetCharacter = costumeHead
                ? FindMethodInClass(costumeHead->address, "GetCharacter", 0) : nullptr;
            g_costumeHeadGetHairAssetId = costumeHead
                ? FindMethodInClass(costumeHead->address, "get_HairAssetId", 0) : nullptr;
            g_characterGetName = character
                ? FindMethodInClass(character->address, "get_Name", 0) : nullptr;
            g_commonCostumeThumbnailSet = commonCostumeThumbnail
                ? FindMethodInClass(commonCostumeThumbnail->address, "Set", 1)
                : nullptr;
            g_costumeThumbnailSetShowDetail = commonCostumeThumbnail
                ? FindMethodInClass(
                    commonCostumeThumbnail->address, "set_IsShowDetailEnabled", 1)
                : nullptr;
            g_thumbnailSetGestureEnabled = commonCostumeThumbnail
                ? FindMethodInClass(
                    commonCostumeThumbnail->address, "SetGestureEnabled", 1)
                : nullptr;
            g_commonCostumeThumbnailType = ManagedTypeOf(commonCostumeThumbnail);
            if (core) {
                const auto objectClass = core->Get("Object");
                const auto componentClass = core->Get("Component");
                const auto transformClass = core->Get("Transform");
                const auto gameObjectClass = core->Get("GameObject");
                g_cloneWithParent = objectClass
                    ? FindMethodInClass(objectClass->address, "Internal_CloneSingleWithParent", 3) : nullptr;
                if (!objectClass || !transformClass || !gameObjectClass) return;
                if (!resources || !rectTransform) return;
                uiApi.gameClass=gameObjectClass->address;
                uiApi.gameType=ManagedTypeOf(gameObjectClass);
                uiApi.rect=ManagedTypeOf(rectTransform);
                uiApi.load=FindMethodInClass(resources->address,"Load",2);
                uiApi.add=FindNonGenericMethodInClass(gameObjectClass->address,"AddComponent",1);
                uiApi.setParent=FindMethodInClass(transformClass->address,"SetParent",2);
                uiApi.child=FindMethodInClass(transformClass->address,"GetChild",1);
                uiApi.count=FindMethodInClass(transformClass->address,"get_childCount",0);
                uiApi.setName=FindMethodInClass(objectClass->address,"set_name",1);
                uiApi.getPosition=FindMethodInClass(rectTransform->address,"get_anchoredPosition",0);
                uiApi.getPivot=FindMethodInClass(rectTransform->address,"get_pivot",0);
                uiApi.getRect=FindMethodInClass(rectTransform->address,"get_rect",0);
                g_destroy = FindMethodInClass(objectClass->address, "Destroy", 1);
                g_alive = FindMethodInClass(objectClass->address, "IsNativeObjectAlive", 1);
                g_find = FindMethodInClass(transformClass->address, "Find", 1);
                g_getTransform = componentClass
                    ? FindMethodInClass(componentClass->address, "get_transform", 0) : nullptr;
                g_getGameObject = componentClass
                    ? FindMethodInClass(componentClass->address, "get_gameObject", 0) : nullptr;
                g_gameObjectGetTransform = gameObjectClass
                    ? FindMethodInClass(gameObjectClass->address, "get_transform", 0) : nullptr;
                g_gameObjectGetActiveInHierarchy = gameObjectClass
                    ? FindMethodInClass(
                        gameObjectClass->address, "get_activeInHierarchy", 0)
                    : nullptr;
                g_getComponentByType = gameObjectClass
                    ? FindNonGenericMethodInClass(gameObjectClass->address, "GetComponent", 1)
                    : nullptr;
                g_getComponentsInChildrenByType = componentClass
                    ? FindNonGenericMethodInClass(
                          componentClass->address, "GetComponentsInChildren", 2)
                    : nullptr;
                g_getParent = transformClass
                    ? FindMethodInClass(transformClass->address, "get_parent", 0) : nullptr;
                g_setActive = gameObjectClass
                    ? FindMethodInClass(gameObjectClass->address, "SetActive", 1) : nullptr;
            }
            if (!g_commonViewField || !g_subButtonsField || !g_buttonField || !g_nativeText || !eventSystem ||
                !uiApi.page || !uiApi.group || !uiApi.tabButton || !uiApi.tab || !uiApi.button || !uiApi.rect) {
                LogError("Mod menu: missing menu or UI components.");
                return;
            }
            for (auto method : {g_getSubButton, g_setCustomText, g_cloneWithParent, g_getTransform,
                    g_getParent, g_getGameObject, g_setActive, g_getComponentByType, g_getComponentsInChildrenByType,
                    g_gameObjectGetTransform, g_gameObjectGetActiveInHierarchy, g_find,
                    g_destroy, g_alive, g_localize, g_setText, g_rectGetSizeDelta,
                    uiApi.load,uiApi.add,uiApi.setParent,uiApi.child,uiApi.count,uiApi.setName,
                    uiApi.setTitle,uiApi.getPosition,uiApi.getPivot,uiApi.getRect,uiApi.layout,uiApi.switchSet,uiApi.switchDisabled,
                    g_rectSetSizeDelta, g_rectSetAnchoredPosition}) {
                if (!CompiledBodyOf(method)) {
                    LogError("Mod menu: required UI method missing or stripped. Entry disabled.");
                    return;
                }
            }

            const auto initStatus = MH_Initialize();
            if (initStatus != MH_OK && initStatus != MH_ERROR_ALREADY_INITIALIZED) {
                Log("Mod menu: MinHook initialization failed.");
                return;
            }
            if (!Install(eventSystem->Get<UnityResolve::Method>("Update"),
                    reinterpret_cast<void*>(&EventSystemUpdateHook),
                    reinterpret_cast<void**>(&g_eventSystemUpdateOriginal), "EventSystem.Update")) return;
            if (!Install(buttonBase->Get<UnityResolve::Method>("OnClicked"),
                    reinterpret_cast<void*>(&PressHook),
                    reinterpret_cast<void**>(&g_pressOriginal), "CampusButtonBase.OnClicked")) return;
            if (Install(g_menuPresenter->Get<UnityResolve::Method>("SetEvent"),
                    reinterpret_cast<void*>(&SetEventHook),
                    reinterpret_cast<void**>(&g_setEventOriginal), "MenuPresenter.SetEvent"))
                Log("Mod menu: RC5 native5 async controls installed.");
        }
    }

    void StartCampusUiProbe() {
        if (g_started.exchange(true)) return;
        std::thread(ProbeThread).detach();
    }
}
