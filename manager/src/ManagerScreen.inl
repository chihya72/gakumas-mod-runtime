// The owning menu stays in place underneath this modal. Only the entry and
// the fonts/thumbnails come from the game. All actions target our own objects.
struct ManagerView {
    void* root{};
    void* pending{};
    void* back{};
    void* body{};
    void* hair{};
    void* bodyMark{};
    void* hairMark{};
    void* bodyClick{};
    void* hairClick{};
    void* count{};
    void* owner{};
    void* font{};
    size_t bodyCount{}, hairCount{};
    bool escapeHeld{};
    std::vector<void*> handles;
};
ManagerView g_view;

void* Hold(void* obj) {
    if (!obj) return nullptr;
    auto h = UnityResolve::Invoke<void*>("il2cpp_gchandle_new", obj, false);
    if (!h) return nullptr;
    g_view.handles.push_back(h);
    return obj;
}

bool Alive(void* obj) {
    bool alive{};
    return obj && CallValue(g_alive, nullptr, {obj}, "Object.IsNativeObjectAlive", alive) && alive;
}

void* Node(void* parent, const char* path) {
    if (!parent) return nullptr;
    auto node = Call(g_find, parent, {UnityResolve::UnityType::String::New(path)}, path);
    if (!node) LogErrorF("Mod menu: missing manager node %s", path);
    return node;
}

void* GameObjectOf(void* component) {
    return component ? Call(g_getGameObject, component, {}, "get_gameObject") : nullptr;
}

void* Control(void* parent, const char* path) {
    return Hold(GameObjectOf(Node(parent, path)));
}

bool Active(void* obj, bool value) {
    bool ok{};
    if (obj) Call(g_setActive, obj, {&value}, "SetActive", &ok);
    return ok;
}

bool Flag(void* obj) {
    bool value{};
    return obj && CallValue(g_activeSelf, obj, {}, "get_activeSelf", value) && value;
}

void* Label(void* parent, const char* path) {
    auto obj = GameObjectOf(Node(parent, path));
    return obj ? Call(g_getComponentByType, obj, {g_tmpType}, "GetComponent(TMP_Text)") : nullptr;
}

bool SetFonts(void* root) {
    auto texts = ComponentsInChildren(root, g_tmpType);
    if (texts.empty()) return false;
    for (auto text : texts) {
        bool ok{};
        Call(g_setFont, text, {g_view.font}, "TMP_Text.set_font", &ok);
        if (!ok) return false;
    }
    return true;
}

void ShowCategory(bool hair) {
    Active(g_view.body, !hair);
    Active(g_view.hair, hair);
    Active(g_view.bodyMark, !hair);
    Active(g_view.hairMark, hair);
    SetCampusText(g_view.count, std::to_string(hair ? g_view.hairCount : g_view.bodyCount) + " 个 MOD", "category count");
}

void ShowSwitch(ModToggleBinding& b) {
    Active(b.on, b.displayedState);
    Active(b.off, !b.displayedState);
    b.visualRefreshPending = false;
}

bool BuildList(void* root, void* rowTemplate, const MasterCatalog& catalog,
               const std::vector<ModPresentationItem>& items, bool hair) {
    auto content = Node(root, hair ? "Panel/Hair/Viewport/Content" : "Panel/Body/Viewport/Content");
    if (!content || !rowTemplate) return false;
    Vector2 rowSize{};
    if (!CallValue(g_rectGetSizeDelta, rowTemplate, {}, "row height", rowSize) || rowSize.y <= 0) return false;
    auto count = std::max<size_t>(1, items.size());
    Vector2 size{0, rowSize.y * static_cast<float>(count)};
    Call(g_rectSetSizeDelta, content, {&size}, "list height");
    for (size_t i = 0; i < count; ++i) {
        bool world = false;
        auto row = Call(g_cloneWithParent, nullptr, {rowTemplate, content, &world}, "clone manager row");
        if (!row) return false;
        Vector2 position{0, -rowSize.y * static_cast<float>(i)};
        Call(g_rectSetAnchoredPosition, row, {&position}, "row position");
        auto title = Label(row, "Name");
        auto detail = Label(row, "Detail");
        auto icon = Label(row, "Fallback/Label");
        if (!title || !detail || !icon) return false;
        SetCampusText(icon, hair ? "发型" : "服装", "category");
        if (items.empty()) {
            Active(GameObjectOf(Node(row, "Switch")), false);
            SetCampusText(title, hair ? "暂无发型 MOD" : "暂无服装 MOD", "empty title");
            SetCampusText(detail, "将 MOD 放入 gakumas-mod\\mods 后重新启动游戏。", "empty instructions");
        } else {
            const auto& item = items[i];
            auto target = ResolveGameTarget(item, catalog);
            auto prefix = TargetDetailPrefix(item.category, target.displayText);
            SetCampusText(title, item.title, "row name");
            SetCampusText(detail, RowDetailText(prefix, item.statusText), "row state");
            if (item.state == ModDisplayState::ConfigurationError) {
                Active(GameObjectOf(Node(row, "Switch")), false);
            } else {
                ModToggleBinding b{};
                b.signal = Control(row, "Switch/Signal");
                b.on = Control(row, "Switch/On");
                b.off = Control(row, "Switch/Off");
                b.statusText = Hold(detail);
                if (!b.signal || !b.on || !b.off || !b.statusText) return false;
                b.modId = item.modId;
                b.detailPrefix = prefix;
                b.enabled = b.displayedState = item.configuredEnabled;
                ShowSwitch(b);
                g_toggleBindings.push_back(std::move(b));
            }
            if (AttachOfficialGameThumbnail(row, hair ? target.costumeHead : target.costume))
                Active(GameObjectOf(Node(row, "Fallback")), false);
        }
        if (!Active(GameObjectOf(row), true)) return false;
    }
    return true;
}

void CloseManager() {
    if (Alive(g_view.root)) {
        Active(g_view.root, false);
        Call(g_destroy, nullptr, {g_view.root}, "Destroy manager");
    }
    g_toggleBindings.clear();
    g_ownedThumbnailComponents.clear();
    for (auto h : g_view.handles) UnityResolve::Invoke<void>("il2cpp_gchandle_free", h);
    g_view = {};
    Log("Mod menu: independent screen closed.");
}

bool OpenManager(const MenuEntry& entry) {
    if (g_view.root) return true;
    ModPresentationModel model;
    if (!LoadPresentationModel(model)) return false;
    auto prefab = GakumasMod::Runtime::ManagerPrefab();
    if (!prefab) return false;
    auto& v = g_view;
    v.owner = Hold(GameObjectOf(entry.button));
    if (!v.owner) return false;
    auto labels = ComponentsInChildren(entry.button, g_tmpType);
    if (labels.empty()) labels = ComponentsInChildren(entry.owner, g_tmpType);
    for (auto label : labels) {
        v.font = Hold(Call(g_getFont, label, {}, "menu font"));
        if (v.font) break;
    }
    if (!v.font) { LogError("Mod menu: missing menu font."); return false; }
    v.root = Hold(Call(g_cloneRoot, nullptr, {prefab}, "clone manager canvas"));
    if (!v.root) return false;
    auto root = Call(g_gameObjectGetTransform, v.root, {}, "manager transform");
    if (!root || !SetFonts(root)) return false;
    v.pending = Control(root,"Pending");
    v.back = Control(root,"Panel/Back/Signal");
    v.body = Control(root,"Panel/Body");
    v.hair = Control(root,"Panel/Hair");
    v.bodyClick = Control(root,"Panel/Tabs/Body/Signal");
    v.hairClick = Control(root,"Panel/Tabs/Hair/Signal");
    v.bodyMark = Control(root,"Panel/Tabs/Body/Selected");
    v.hairMark = Control(root,"Panel/Tabs/Hair/Selected");
    v.count = Hold(Label(root,"Panel/Count"));
    if (!v.pending || !v.back || !v.body || !v.hair || !v.bodyClick || !v.hairClick ||
        !v.bodyMark || !v.hairMark || !v.count) return false;
    auto catalog = LoadMasterCatalog();
    auto row = Node(root, "Row");
    if (!BuildList(root, row, catalog, model.costumeMods, false) ||
        !BuildList(root, row, catalog, model.hairMods, true)) return false;
    v.bodyCount = model.costumeMods.size();
    v.hairCount = model.hairMods.size();
    ShowCategory(!v.bodyCount && v.hairCount);
    v.escapeHeld = (GetKeyState(VK_ESCAPE) & 0x8000) != 0;
    if (!Active(v.root,true)) return false;
    LogF("Mod menu: independent canvas ready body=%zu hair=%zu", v.bodyCount, v.hairCount);
    GakumasMod::Runtime::AuditLivePatches("mod menu opened");
    return true;
}

void ProcessManager() {
    auto& v = g_view;
    if (!v.root) return;
    bool visible{};
    bool escape = (GetKeyState(VK_ESCAPE) & 0x8000) != 0 && GetActiveWindow() == GetForegroundWindow();
    if (!Alive(v.root) || !Alive(v.owner) ||
        !CallValue(g_gameObjectGetActiveInHierarchy, v.owner, {}, "menu visible", visible) ||
        !visible || (escape && !v.escapeHeld)) {
        CloseManager();
        return;
    }
    v.escapeHeld = escape;
    // No per-row polling on idle frames. Buttons have two local UnityEvents:
    // mark their own signal, then wake the view.
    if (!Flag(v.pending)) return;
    Active(v.pending,false);
    if (Flag(v.back)) { CloseManager(); return; }
    if (Flag(v.bodyClick)) { Active(v.bodyClick,false); ShowCategory(false); }
    if (Flag(v.hairClick)) { Active(v.hairClick,false); ShowCategory(true); }
    for (auto& b : g_toggleBindings) {
        if (!Flag(b.signal)) continue;
        Active(b.signal,false);
        HandleModToggle(&b);
    }
    for (auto& b : g_toggleBindings) if (b.visualRefreshPending) ShowSwitch(b);
}

void GuardedManager(const MenuEntry* entry) {
    __try {
        if (!entry) ProcessManager();
        else if (!OpenManager(*entry)) {
            LogError("Mod menu: could not open independent manager. Check gakumas-mod/gmi_manager.bundle.");
            CloseManager();
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        LogError("Mod menu: independent UI fault, closing overlay.");
        __try { CloseManager(); } __except (EXCEPTION_EXECUTE_HANDLER) { g_view.root = nullptr; }
    }
}

void UNITY_CALLING_CONVENTION EventSystemUpdateHook(void* self, void* method) {
    if (g_eventSystemUpdateOriginal) g_eventSystemUpdateOriginal(self, method);
    if (g_view.root) GuardedManager(nullptr);
}

void UNITY_CALLING_CONVENTION PressHook(void* self, void* method) {
    for (const auto& entry : g_entries) {
        if (!self || self != entry.button) continue;
        GuardedManager(&entry);
        return;
    }
    if (g_pressOriginal) g_pressOriginal(self,method);
}
