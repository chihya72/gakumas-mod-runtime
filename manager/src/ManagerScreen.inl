// Native display layer only. Never open a system window or take an object
// from an active settings screen. The instance root stays inactive until
// the configuration pages have been removed and both data sets are bound.
struct NativeUi {
    void *gameClass{}, *gameType{}, *rect{}, *tab{}, *page{}, *tabButton{}, *group{},
        *toggle{}, *button{}, *canvas{}, *title{}, *transition{}, *canvasGroup{};
    const void *load{}, *add{}, *setParent{}, *child{}, *count{}, *setName{},
        *setTitle{}, *getPosition{}, *getPivot{}, *getRect{}, *layout{}, *switchSet{}, *switchDisabled{};
} uiApi;

struct NativeView {
    void *root{}, *tab{}, *title{}, *group{}, *footer{}, *canvas{}, *bar{},
        *home{}, *help{}, *back{}, *menu{}, *content[2]{}, *buttons[2]{};
    std::vector<void*> handles;
    int delay{}, waiting{}, index{-1};
    bool ready{}, escapeHeld{};
    enum Action { None, Back, Home, Help, Menu } action{};
};
NativeView g_view;
void* g_footerHandle{};
SetEventFn g_footerOriginal{};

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
    return parent ? Call(g_find, parent, {UnityResolve::UnityType::String::New(path)}, path) : nullptr;
}

void* ObjectOf(void* component) {
    return component ? Call(g_getGameObject, component, {}, "get_gameObject") : nullptr;
}

void* TransformOf(void* component) {
    return component ? Call(g_getTransform, component, {}, "get_transform") : nullptr;
}

void* Component(void* transform, void* type) {
    auto go = ObjectOf(transform);
    return go && type ? Call(g_getComponentByType, go, {type}, "GetComponent(Type)") : nullptr;
}

bool Active(void* obj, bool value) {
    bool ok{};
    if (obj) Call(g_setActive, obj, {&value}, "SetActive", &ok);
    return ok;
}

bool Run(void* obj, const char* name, std::initializer_list<void*> args = {}) {
    if (!obj) return false;
    bool ok{};
    Call(FindMethodOnObject(obj,name,static_cast<uint32_t>(args.size())),obj,args,name,&ok);
    return ok;
}

void* Get(void* obj, const char* name) {
    return obj ? Call(FindMethodOnObject(obj,name,0),obj,{},name) : nullptr;
}

bool Number(void* obj, const char* name, int& number) {
    return obj && CallValue(FindMethodOnObject(obj,name,0),obj,{},name,number);
}

void* NewObject(const char* name) {
    auto obj=UnityResolve::Invoke<void*>("il2cpp_object_new",uiApi.gameClass);
    if (!obj || !Run(obj,".ctor")) return nullptr;
    Call(uiApi.setName,obj,{UnityResolve::UnityType::String::New(name)},"name manager node");
    return obj;
}

void* CloneUnder(void* tr, void* parent) {
    if (!tr || !parent) return nullptr;
    bool world=false;
    return Call(g_cloneWithParent,nullptr,{tr,parent,&world},"clone native child");
}

bool Discard(void* tr) {
    auto obj=ObjectOf(tr);
    if (!Active(obj,false)) return false;
    bool ok{};
    Call(g_destroy,nullptr,{obj},"discard unused clone",&ok);
    return ok;
}

bool ClearChildren(void* tr) {
    int count{};
    if (!tr || !CallValue(uiApi.count,tr,{},"child count",count) || count<0 || count>4096) return false;
    for (int i=count-1;i>=0;--i)
        if (!Discard(Call(uiApi.child,tr,{&i},"old child"))) return false;
    return true;
}

// Read field offsets from the loaded class hierarchy, including inflated
// generic bases. Only references on our inactive clone are ever replaced.
void* Field(void* klass, const char* key) {
    for (;klass;klass=g_classGetParent(klass)) {
        auto field=UnityResolve::Invoke<void*>("il2cpp_class_get_field_from_name",klass,key);
        if (field) return field;
    }
    return nullptr;
}

void** RefSlot(void* obj,const char* key) {
    if (!obj) return nullptr;
    auto field=Field(g_objectGetClass(obj),key);
    if (!field) return nullptr;
    auto offset=UnityResolve::Invoke<size_t>("il2cpp_field_get_offset",field);
    if (offset<2*sizeof(void*) || offset>=65536) return nullptr;
    return reinterpret_cast<void**>(static_cast<char*>(obj)+offset);
}

void* Ref(void* obj,const char* key) {
    auto slot=RefSlot(obj,key);
    return slot ? *slot : nullptr;
}

void AssignRef(void* owner,void** slot,void* value) {
    UnityResolve::Invoke<void>("il2cpp_gc_wbarrier_set_field",owner,slot,value);
}

// Replace a serialized array (or the backing array of a private List<T>).
// Never trim a live game's list or rely on the original number of tabs.
bool ReplaceItems(void* clone, void* original, const char* field,
                  void* page0=nullptr, void* page1=nullptr) {
    auto slot=RefSlot(clone,field);
    if (!slot || !*slot) return false;
    void* owner=clone;
    int* size=nullptr;
    if (auto items=RefSlot(*slot,"_items")) {
        if (*slot==Ref(original,field)) return false;
        owner=*slot;
        slot=items;
        size=reinterpret_cast<int*>(RefSlot(owner,"_size"));
        if (!size || !*slot) return false;
    }
    auto klass=g_objectGetClass(*slot);
    if (UnityResolve::Invoke<int>("il2cpp_class_get_rank",klass)!=1) return false;
    auto element=UnityResolve::Invoke<void*>("il2cpp_class_get_element_class",klass);
    if (!element) return false;
    const uintptr_t length=page0 ? 2 : 0;
    auto array=static_cast<ManagedArray*>(Hold(UnityResolve::Invoke<void*>("il2cpp_array_new",element,length)));
    if (!array || array->length!=length) return false;
    if (length) {
        if (!page1 || std::strcmp(g_classGetName(element),"TabPageButtonPair")!=0 ||
            !UnityResolve::Invoke<bool>("il2cpp_class_is_valuetype",element)) return false;
        uint32_t alignment{};
        if (UnityResolve::Invoke<int>("il2cpp_class_value_size",element,&alignment)!=2*sizeof(void*)) return false;
        auto p=Field(element,"page"), b=Field(element,"button");
        if (!p || !b) return false;
        auto po=UnityResolve::Invoke<size_t>("il2cpp_field_get_offset",p);
        auto bo=UnityResolve::Invoke<size_t>("il2cpp_field_get_offset",b);
        if (bo!=po+sizeof(void*)) return false;
        auto data=reinterpret_cast<void**>(reinterpret_cast<char*>(array)+offsetof(ManagedArray,items));
        for (size_t i=0;i<length;i++) {
            AssignRef(array,data+2*i,i ? page1 : page0);
            AssignRef(array,data+2*i+1,g_view.buttons[i]);
        }
    }
    AssignRef(owner,slot,array);
    if (size) *size=static_cast<int>(length);
    return true;
}

void* BuildPage(void* parent, void* scrollTemplate, int index) {
    auto obj=NewObject(index ? "GmiHair" : "GmiCostume");
    if (!obj) return nullptr;
    auto rect=Call(uiApi.add,obj,{uiApi.rect},"new page rect");
    if (!rect) return nullptr;
    bool world=false;
    Call(uiApi.setParent,rect,{parent,&world},"parent page");
    Vector2 zero{}, one{1,1};
    Call(g_rectSetAnchorMin,rect,{&zero},"page min");
    Call(g_rectSetAnchorMax,rect,{&one},"page max");
    Call(g_rectSetSizeDelta,rect,{&zero},"page size");
    Call(g_rectSetAnchoredPosition,rect,{&zero},"page position");
    auto page=Call(uiApi.add,obj,{uiApi.page},"new CampusSimpleTabPage");
    auto scroll=CloneUnder(scrollTemplate,rect);
    auto content=Node(scroll,"Viewport/Content");
    if (!page || !ClearChildren(content)) return nullptr;
    g_view.content[index]=Hold(content);
    Call(g_rectSetAnchoredPosition,content,{&zero},"reset scroll");
    return page;
}

void ConfigureTitleAutoSize(void* campusText) {
    if (!campusText) return;
    bool enabled = true;
    float minimum = 24.0f;
    float maximum = 38.0f;
    Call(FindMethodOnObject(campusText, "set_enableAutoSizing", 1),
         campusText,
         {&enabled},
         "Mod title enableAutoSizing");
    Call(FindMethodOnObject(campusText, "set_fontSizeMin", 1),
         campusText,
         {&minimum},
         "Mod title fontSizeMin");
    Call(FindMethodOnObject(campusText, "set_fontSizeMax", 1),
         campusText,
         {&maximum},
         "Mod title fontSizeMax");
}

bool GetRectValues(
    void* rect,
    Vector2& position,
    Vector2& size,
    Vector2& pivot) {
    return rect
        && CallValue(
            uiApi.getPosition,
            rect,
            {},
            "RectTransform.get_anchoredPosition",
            position)
        && CallValue(
            g_rectGetSizeDelta,
            rect,
            {},
            "RectTransform.get_sizeDelta",
            size)
        && CallValue(
            uiApi.getPivot,
            rect,
            {},
            "RectTransform.get_pivot",
            pivot);
}

void InsetTextForThumbnail(void* campusText, const float inset) {
    const auto rect = Call(
        g_getTransform, campusText, {}, "row text get_transform");
    Vector2 position;
    Vector2 size;
    Vector2 pivot;
    if (!GetRectValues(rect, position, size, pivot)) return;
    position.x += inset * (1.0f - pivot.x);
    size.x -= inset;
    Call(g_rectSetAnchoredPosition,
         rect,
         {&position},
         "inset Mod row text position");
    Call(g_rectSetSizeDelta,
         rect,
         {&size},
         "inset Mod row text width");
}

bool BuildRows(int index, void* rowTemplate,const MasterCatalog& catalog,
               const std::vector<ModPresentationItem>& items) {
    auto content=g_view.content[index];
    for (size_t i=0;i<std::max<size_t>(items.size(),1);++i) {
        auto row=CloneUnder(rowTemplate,content);
        auto title=Component(Node(row,"Daily"),g_nativeText);
        auto detail=Component(Node(row,"Description"),g_nativeText);
        auto toggle=Component(Node(row,"VSyncSwitch"),uiApi.toggle);
        if (!title || !detail || !toggle || !Active(ObjectOf(row),true)) return false;
        if (items.empty()) {
            SetCampusText(title,index ? "暂无发型 MOD" : "暂无服装 MOD","empty title");
            SetCampusText(detail,"请将 MOD 放入 gakumas-mod\\mods 后重新启动游戏。","empty detail");
            Active(ObjectOf(toggle),false);
            continue;
        }
        const auto& item=items[i];
        auto target=ResolveGameTarget(item,catalog);
        auto prefix=TargetDetailPrefix(item.category,target.displayText);
        SetCampusText(title,item.title,"mod title");
        SetCampusText(detail,RowDetailText(prefix,item.statusText),"mod detail");
        ConfigureTitleAutoSize(title);
        if (AttachOfficialGameThumbnail(row,index ? target.costumeHead : target.costume)) {
            InsetTextForThumbnail(title,136);
            InsetTextForThumbnail(detail,136);
        }
        bool on=item.configuredEnabled, animate=false;
        bool disabled=item.state==ModDisplayState::ConfigurationError;
        Call(uiApi.switchSet,toggle,{&on,&animate},"initial toggle");
        Call(uiApi.switchDisabled,toggle,{&disabled},"enable row");
        auto button=Ref(toggle,"_button");
        if (!disabled) {
            if (!button || !Hold(button) || !Hold(toggle) || !Hold(detail)) return false;
            g_toggleBindings.push_back({button,toggle,detail,item.modId,prefix,on,on,false,false});
        }
    }
    return true;
}

bool PlaceCanvas(void* target, void* reference, int delta) {
    int layer{}, order{};
    if (!Number(reference,"get_LayerId",layer) || !Number(reference,"get_OrderInLayer",order)) return false;
    order+=delta;
    return Run(target,"set_LayerId",{&layer}) && Run(target,"set_OrderInLayer",{&order});
}

bool BuildFooter(void* holder) {
    auto& v=g_view;
    auto source=Node(TransformOf(v.footer),"Canvas");
    auto clone=CloneUnder(source,holder);
    if (!clone) return false;
    v.bar=Hold(Component(clone,uiApi.canvas));
    auto area=Node(clone,"ContentArea");
    auto footer=Node(area,"FooterRoot");
    auto layout=Node(footer,"FooterTransitionRoot/HorizontalLayout");
    auto home=Node(layout,"HomeButtonRoot");
    auto help=Node(layout,"HelpButtonRoot");
    auto menu=Node(area,"MenuButtonRoot");
    if (!Active(ObjectOf(clone),true) || !Active(ObjectOf(footer),true) ||
        !Active(ObjectOf(menu),true) || !Active(ObjectOf(home),true) || !Active(ObjectOf(help),true)) return false;
    v.home=Hold(Component(Node(home,"HomeButton"),uiApi.button));
    v.help=Hold(Component(Node(help,"HelpButton"),uiApi.button));
    v.back=Hold(Component(Node(layout,"BackButton"),uiApi.button));
    v.menu=Hold(Component(Node(menu,"MenuButton"),uiApi.button));
    for (auto b : {v.home,v.help,v.back,v.menu})
        if (!b || !Active(ObjectOf(b),true)) return false;
    return v.bar!=nullptr;
}

void CloseManager() {
    auto& v=g_view;
    if (Alive(v.root)) {
        Active(v.root,false);
        Call(g_destroy,nullptr,{v.root},"destroy independent screen");
    }
    g_toggleBindings.clear();
    g_ownedThumbnailComponents.clear();
    for(auto h:v.handles) UnityResolve::Invoke<void>("il2cpp_gchandle_free",h);
    v={};
    Log("Mod menu: native manager closed.");
}

bool BuildManager() {
    auto& v=g_view;
    if (v.root) return true;
    ModPresentationModel model;
    if (!LoadPresentationModel(model) || !g_footerHandle) return false;
    auto footer=UnityResolve::Invoke<void*>("il2cpp_gchandle_get_target",g_footerHandle);
    if (!Alive(footer) || !(v.footer=Hold(footer))) return false;
    auto source=Call(uiApi.load,nullptr,{UnityResolve::UnityType::String::New("prefabs/screen/settingtopscreen"),
        uiApi.gameType},"read native screen prefab");
    if (!source) return false;
    auto sourceRoot=Call(g_gameObjectGetTransform,source,{},"screen prefab transform");
    auto screen=Node(sourceRoot,"ScreenCanvas");
    auto templateTab=Node(screen,"ContentArea/CampusSimpleTab");
    auto scroll=Node(templateTab,"TabPageGroup/Preference/CampusVerticalScrollView");
    auto row=Node(scroll,"Viewport/Content/FPS/StandaloneVsync");
    if (!row) { LogError("Mod menu: native switch template not found."); return false; }
    v.root=Hold(NewObject("GmiNativeManager"));
    if (!Active(v.root,false)) return false;
    auto holder=Call(g_gameObjectGetTransform,v.root,{},"holder transform");
    auto canvas=CloneUnder(screen,holder);
    v.canvas=Hold(Component(canvas,uiApi.canvas));
    auto tr=Node(canvas,"ContentArea/CampusSimpleTab");
    auto pages=Node(tr,"TabPageGroup");
    v.tab=Hold(Component(tr,uiApi.tab));
    v.group=Hold(Component(Node(tr,"CampusSimpleTabButtonGroup"),uiApi.group));
    v.title=Hold(Component(Node(canvas,"ContentArea/OverlayTitle"),uiApi.title));
    if (!v.tab || !v.group || !v.title || !v.canvas || !pages) return false;
    if (auto selector=Node(canvas,"ContentArea/NumberSelector")) Discard(selector);
    // Remove every cloned settings page while the hierarchy is inactive.
    // No SettingTopScreenPresenter, settings model, or settings callbacks.
    if (!ClearChildren(pages)) return false;
    v.buttons[0]=Hold(Ref(v.group,"_firstTabButton"));
    v.buttons[1]=Hold(Ref(v.group,"_lastTabButton"));
    auto buttons=ComponentsInChildren(v.group,uiApi.tabButton);
    if (!v.buttons[0] || !v.buttons[1] || v.buttons[0]==v.buttons[1]) return false;
    for (auto button:v.buttons) {
        if (std::find(buttons.begin(),buttons.end(),button)==buttons.end()) return false;
        Active(ObjectOf(button),true);
    }
    for(auto button:buttons)
        if(button!=v.buttons[0] && button!=v.buttons[1] && !Discard(TransformOf(button))) return false;
    auto originGroup=Component(Node(templateTab,"CampusSimpleTabButtonGroup"),uiApi.group);
    auto originTab=Component(templateTab,uiApi.tab);
    if (!originGroup || !originTab || originGroup==v.group || originTab==v.tab ||
        !ReplaceItems(v.group,originGroup,"_middleTabButtons")) {
        LogError("Mod menu: cannot isolate native tab buttons."); return false;
    }
    auto first=BuildPage(pages,scroll,0);
    auto second=BuildPage(pages,scroll,1);
    if (!first || !second || !ReplaceItems(v.tab,originTab,"_prepareTabs",first,second)) {
        LogError("Mod menu: cannot create two independent native tab pairs."); return false;
    }
    if (!BuildFooter(holder)) { LogError("Mod menu: footer hierarchy mismatch."); return false; }
    auto catalog=LoadMasterCatalog();
    if (!BuildRows(0,row,catalog,model.costumeMods) || !BuildRows(1,row,catalog,model.hairMods)) return false;
    v.escapeHeld=(GetKeyState(VK_ESCAPE)&0x8000)!=0;
    v.delay=2; // Unity destroys discarded children at end of frame.
    LogF("Mod menu: native view prepared tabs=2 rows=%zu originalButtons=%zu",g_toggleBindings.size(),buttons.size());
    return true;
}

// All switch and tab input goes through CampusButtonBase.OnClicked first.
// Unity's switch player owns sound and timeline playback. Reconcile only
// after the callback, and only if Runtime reports a different final state.
bool EnterNativeScreen() {
    auto& v=g_view;
    if (!Active(v.root,true)) return false;
    auto layer=Component(Node(TransformOf(v.footer),"Canvas"),uiApi.canvas);
    if (!PlaceCanvas(v.canvas,layer,1) || !PlaceCanvas(v.bar,layer,2)) return false;
    for(auto transition:ComponentsInChildren(v.bar,uiApi.transition)) Run(transition,"ShowImmediate");
    // The live footer can be faded out underneath the menu at clone time.
    // Restore only the three groups on the private copy.
    for (auto group : ComponentsInChildren(v.bar,uiApi.canvasGroup)) {
        float alpha=1.f;
        bool enabled=true;
        Run(group,"set_alpha",{&alpha});
        Run(group,"set_interactable",{&enabled});
        Run(group,"set_blocksRaycasts",{&enabled});
    }
    bool titleOk{};
    Call(uiApi.setTitle,v.title,{UnityResolve::UnityType::String::New("MOD 管理")},"OverlayTitleView.SetTitle",&titleOk);
    if (!titleOk) return false;
    Run(v.title,"PlayInAnimation");
    // CancellationToken.None, a value type with a null source.
    void* token=nullptr;
    if (!Run(v.tab,"InitializeAsync",{&token})) return false;
    v.waiting=1;
    return true;
}

bool FinishTabs() {
    auto& v=g_view;
    int count{};
    if (!Number(v.tab,"get_TabCount",count) || count!=2 || !Ref(v.tab,"_tabController")) {
        if (++v.waiting<90) return true;
        LogErrorF("Mod menu: native tab initialization incomplete count=%d",count);
        return false;
    }
    auto bar=TransformOf(v.group);
    Call(uiApi.layout,nullptr,{bar},"measure native bar");
    struct Rect { float x,y,w,h; } rect{};
    if (!CallValue(uiApi.getRect,bar,{},"bar dimensions",rect) || rect.w<=0) return false;
    float width=rect.w*.5f;
    for(int i=0;i<2;++i) {
        if (!Run(v.buttons[i],"SetText",{UnityResolve::UnityType::String::New(i ? "发型" : "服装")}) ||
            !Run(v.buttons[i],"SetForceWidth",{&width})) return false;
        Call(uiApi.layout,nullptr,{v.content[i]},"layout native rows");
    }
    for (auto& b:g_toggleBindings) {
        bool animate=false;
        Call(uiApi.switchSet,b.toggle,{&b.displayedState,&animate},"synchronize active switch");
    }
    Call(uiApi.layout,nullptr,{TransformOf(v.group)},"layout native tabs");
    int index=0;
    if (!Run(v.tab,"OpenByIndexImmediate",{&index})) return false;
    Run(v.group,"SetSelectIndex",{&index});
    if (!Run(v.footer,"CloseGlobalMenu")) return false;
    v.ready=true;
    LogF("Mod menu: native manager ready pages=%d switches=%zu footer=1 tabWidth=%.1f",count,g_toggleBindings.size(),width);
    GakumasMod::Runtime::AuditLivePatches("mod menu opened");
    return true;
}

void LeaveNative(NativeView::Action action) {
    auto footer=g_view.footer;
    CloseManager();
    if (!Alive(footer)) return;
    void* token=nullptr;
    if (action==NativeView::Menu) Run(footer,"OpenGlobalMenuAsync",{&token});
    if (action==NativeView::Help) Run(footer,"OpenHelpAsync",{&token});
    if (action==NativeView::Home) {
        auto home=Get(Get(footer,"get_View"),"get_HomeButton");
        if (home) Run(home,"OnClickedHandler");
    }
}

void ProcessManager() {
    auto& v=g_view;
    if (!v.root) return;
    bool escape=(GetKeyState(VK_ESCAPE)&0x8000)!=0 && GetActiveWindow()==GetForegroundWindow();
    if (!Alive(v.root) || !Alive(v.footer) || (escape && !v.escapeHeld)) {
        CloseManager();
        return;
    }
    v.escapeHeld=escape;
    if (v.delay>0) {
        if (--v.delay==0 && !EnterNativeScreen()) {
            LogError("Mod menu: native screen initialization failed."); CloseManager();
        }
        return;
    }
    if (!v.ready) {
        if (!FinishTabs()) { LogError("Mod menu: native tabs failed."); CloseManager(); }
        return;
    }
    if (v.action!=NativeView::None) { LeaveNative(v.action); return; }
    int current{};
    if (Number(v.tab,"get_CurrentIndex",current) && current!=v.index) {
        v.index=current;
        LogF("Mod menu: native tab selected index=%d",current);
    }
    for (auto& b:g_toggleBindings) {
        if (!b.clicked) continue;
        b.clicked=false;
        HandleModToggle(&b);
    }
    for (auto& b:g_toggleBindings) {
        if (!b.visualRefreshPending) continue;
        bool visible{}, animate=true;
        if (!CallValue(FindMethodOnObject(b.toggle,"get_IsOn",0),b.toggle,{},"switch readback",visible)
            || visible!=b.displayedState)
            Call(uiApi.switchSet,b.toggle,{&b.displayedState,&animate},"animate native switch");
        b.visualRefreshPending=false;
    }
}

void GuardedManager(bool open) {
    __try {
        if (!open) ProcessManager();
        else if (!BuildManager()) {
            LogError("Mod menu: native composition failed; normal menu retained.");
            CloseManager();
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        LogError("Mod menu: native UI fault, closing overlay.");
        __try { CloseManager(); } __except (EXCEPTION_EXECUTE_HANDLER) { g_view.root=nullptr; }
    }
}

void UNITY_CALLING_CONVENTION EventSystemUpdateHook(void* self, void* method) {
    if (g_eventSystemUpdateOriginal) g_eventSystemUpdateOriginal(self,method);
    if (g_view.root) GuardedManager(false);
}

void UNITY_CALLING_CONVENTION FooterSetEventHook(void* self, void* method) {
    if (g_footerOriginal) g_footerOriginal(self,method);
    if (!self) return;
    if (g_footerHandle) UnityResolve::Invoke<void>("il2cpp_gchandle_free",g_footerHandle);
    g_footerHandle=UnityResolve::Invoke<void*>("il2cpp_gchandle_new",self,false);
}

void UNITY_CALLING_CONVENTION PressHook(void* self, void* method) {
    for (const auto& entry:g_entries) {
        if (!self || self!=entry.button) continue;
        // The cloned entry is outside MenuView's dictionary. Never invoke
        // callbacks from the donor (ClearCache) if a game update adds any.
        if (g_pressOriginal && RefSlot(self,"onClickedCallback") && !Ref(self,"onClickedCallback"))
            g_pressOriginal(self,method);
        GuardedManager(true);
        return;
    }
    if (g_pressOriginal) g_pressOriginal(self,method);
    auto& v=g_view;
    if (!self || !v.ready) return;
    if (self==v.back) v.action=NativeView::Back;
    else if (self==v.home) v.action=NativeView::Home;
    else if (self==v.menu) v.action=NativeView::Menu;
    else if (self==v.help) v.action=NativeView::Help;
    else for (auto& b:g_toggleBindings)
        if (b.button==self) { b.clicked=true; break; }
}
