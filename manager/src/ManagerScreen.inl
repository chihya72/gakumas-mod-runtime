// Native display layer only. Never open a system window or take an object
// from an active settings screen. The instance root stays inactive until
// the configuration pages have been removed and both data sets are bound.
struct NativeUi {
    void *homeManager{}, *image{}, *blur{}, *glass{}, *sceneType{}, *cancelClass{}, *gameClass{}, *gameType{}, *rect{}, *tab{}, *page{}, *tabButton{}, *group{},
        *toggle{}, *button{}, *canvas{}, *title{}, *transition{}, *canvasGroup{};
    const void *fade{}, *load{}, *add{}, *setParent{}, *child{}, *count{}, *setName{},
        *setTitle{}, *getPosition{}, *getPivot{}, *getRect{}, *layout{}, *switchSet{}, *switchDisabled{};
} uiApi;

struct NativeView {
    void *root{}, *tab{}, *title{}, *group{}, *footer{}, *canvas{}, *bar{},
        *home{}, *help{}, *back{}, *menu{}, *content[2]{}, *buttons[2]{};
    std::vector<void*> handles;
    void *page[2]{}, *scene{}, *origin{}, *cancel{}, *awaiter{}, *gate{};
    enum Phase { Construct, Initializing, Opening, Interactive, Returning, GoingHome } phase{};
    void *reloadTask{}, *homeManager{};
    int situation{};
    ModToggleBinding* reloading{};
    ULONGLONG retryAt{}, verifyUntil{};
    bool reloadStarted{};
    bool waitingForIdle{}, recovered{};
    ULONGLONG deadline{};
    void *emptyTitle[2]{}, *emptyDetail[2]{};
    int firstLayoutFrames{};
    int delay{}, index{-1};
    bool ready{}, escapeHeld{};
    enum Action { None, Back, Home, Help, Menu } action{};
};
NativeView g_view;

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
    g_view.page[index]=Hold(page);
    if (!g_view.page[index]) return nullptr;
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
            g_view.emptyTitle[index]=Hold(title);
            g_view.emptyDetail[index]=Hold(detail);
            SetCampusText(title,index ? "暂无发型 MOD" : "暂无服装 MOD","empty title");
            SetCampusText(detail,"请将 MOD 放入 gakumas-mod\\mods 后重新启动游戏。","empty detail");
            Active(ObjectOf(toggle),false);
            continue;
        }
        const auto& item=items[i];
        auto target=ResolveGameTarget(item,catalog);
        const auto& prefix=target.displayText;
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
    for (auto part:{home,help}) {
        auto separator=Node(part,"Separator");
        if (!Active(ObjectOf(separator),true) || !Active(ObjectOf(Node(separator,"Image")),true)) return false;
    }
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
    if (v.cancel) {
        Run(v.cancel,"Cancel");
        Run(v.cancel,"Dispose");
    }
    if (Alive(v.tab)) {
        if (auto controller=Ref(v.tab,"_tabController")) Run(controller,"Dispose");
    }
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

bool InHierarchy(void* component) {
    bool active{};
    auto obj=Alive(component) ? ObjectOf(component) : nullptr;
    return obj && CallValue(g_gameObjectGetActiveInHierarchy,obj,{},"active hierarchy",active) && active;
}

// Observe the public navigation result, never the type of the underlying
// screen. Dialog cancellation and rejected destinations leave this intact.
void CaptureOrigin() {
    auto& v=g_view;
    auto scenes=static_cast<ManagedArray*>(Call(g_resourcesFindObjectsOfTypeAll,nullptr,
        {uiApi.sceneType},"find active scene"));
    if (!scenes || scenes->length>128) return;
    for (uintptr_t i=0;i<scenes->length;++i) {
        auto scene=scenes->items[i];
        if (!InHierarchy(scene)) continue;
        auto footer=Get(scene,"get_FooterPresenter");
        auto top=Get(scene,"get_TopNode");
        if (!Alive(footer) || !top) continue;
        v.footer=Hold(footer);
        v.scene=Hold(scene);
        v.origin=Hold(top);
        break;
    }
}

bool MenuVisible() {
    for (const auto& entry:g_entries)
        if (InHierarchy(entry.button)) return true;
    return false;
}

// UniTask and its Awaiter are boxed value types returned by runtime_invoke.
// Keep the box rooted, pass its payload as 'this', consume each result once.
bool BeginTabTask(NativeView::Phase phase) {
    auto& v=g_view;
    void* token{};
    if (!CallValue(FindMethodOnObject(v.cancel,"get_Token",0),v.cancel,{},"page cancellation token",token)) return false;
    int index=0;
    auto task=phase==NativeView::Initializing ?
        Call(FindMethodOnObject(v.tab,"InitializeAsync",1),v.tab,{&token},"initialize tabs") :
        Call(FindMethodOnObject(v.tab,"OpenByIndexAsync",2),v.tab,{&index,&token},"open costume tab");
    if (!task || std::strcmp(ClassNameOf(task),"UniTask")!=0) return false;
    v.awaiter=Hold(Call(FindMethodOnObject(task,"GetAwaiter",0),g_objectUnbox(task),{},"UniTask.GetAwaiter"));
    if (!v.awaiter) return false;
    v.phase=phase;
    v.deadline=GetTickCount64()+10000;
    return true;
}

bool GateScreen(bool visible) {
    auto gate=g_view.gate;
    float alpha=visible ? 1.f : 0.f;
    return Run(gate,"set_alpha",{&alpha}) && Run(gate,"set_interactable",{&visible}) &&
           Run(gate,"set_blocksRaycasts",{&visible});
}

bool BuildManager() {
    auto& v=g_view;
    if (v.root) {
        if (v.ready && v.phase==NativeView::Interactive) {
            Run(v.footer,"CloseGlobalMenu");
        }
        return true;
    }
    ModPresentationModel model;
    if (!LoadPresentationModel(model)) return false;
    CaptureOrigin();
    LogF("Mod menu: independent navigation origin=%d",v.origin!=nullptr);
    if (!v.origin || !v.footer || !v.scene) return false;
    auto cancel=UnityResolve::Invoke<void*>("il2cpp_object_new",uiApi.cancelClass);
    if (!cancel || !Run(cancel,".ctor") || !(v.cancel=Hold(cancel))) return false;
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
    v.gate=Hold(Call(uiApi.add,v.root,{uiApi.canvasGroup},"private page visibility"));
    if (!v.gate || !GateScreen(false)) return false;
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
// These glass components sample the scene beneath our independent canvas.
// Keep the sliced native sprites and tap effects, isolate the three fills.
bool IsolateGlass(void* tr, bool title) {
    if (!tr || !uiApi.image || !uiApi.glass || !uiApi.blur) return false;
    auto image=Component(tr,uiApi.image);
    bool off=false;
    struct Tint { float r,g,b,a; };
    auto color=title ? Tint{1,1,1,1} : Tint{.656f,.608f,.608f,1};
    return image && Run(Component(tr,uiApi.glass),"set_enabled",{&off})
        && Run(Component(tr,uiApi.blur),"set_enabled",{&off})
        && Run(image,"set_material",{nullptr}) && Run(image,"set_color",{&color})
        && Run(image,"SetMaterialDirty");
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
    auto area=Node(TransformOf(v.bar),"ContentArea");
    auto strip=Node(area,"FooterRoot/FooterTransitionRoot");
    bool heading=IsolateGlass(Node(TransformOf(v.canvas),"ContentArea/OverlayTitle/Background"),true);
    bool left=IsolateGlass(Node(strip,"Glass"),false);
    bool right=IsolateGlass(Node(area,"MenuButtonRoot/MenuButton/ButtonRoot/Glass"),false);
    Call(uiApi.layout,nullptr,{strip},"rebuild private footer layout");
    LogF("Mod menu: isolated backgrounds title=%d footer=%d menu=%d",heading,left,right);
    return BeginTabTask(NativeView::Initializing);
}

bool FinishTabs() {
    auto& v=g_view;
    bool done{};
    if (!v.awaiter || !CallValue(FindMethodOnObject(v.awaiter,"get_IsCompleted",0),
        g_objectUnbox(v.awaiter),{},"UniTask.IsCompleted",done)) return false;
    if (!done) {
        if (GetTickCount64()<v.deadline) return true;
        LogErrorF("Mod menu: tab task timed out phase=%d",int(v.phase));
        return false;
    }
    bool ok{};
    auto completed=v.awaiter;
    v.awaiter=nullptr;
    Call(FindMethodOnObject(completed,"GetResult",0),g_objectUnbox(completed),{},"UniTask.GetResult",&ok);
    if (!ok) return false;
    LogF("Mod menu: native task completed phase=%d",int(v.phase));
    int count{};
    if (!Number(v.tab,"get_TabCount",count) || count!=2 || !Ref(v.tab,"_tabController")) {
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
    if (v.phase==NativeView::Initializing) return BeginTabTask(NativeView::Opening);
    if (v.phase!=NativeView::Opening) return false;
    Call(uiApi.layout,nullptr,{TransformOf(v.page[0])},"layout visible page");
    Call(uiApi.layout,nullptr,{v.content[0]},"layout visible rows");
    int selected=-1;
    if (!Number(v.tab,"get_CurrentIndex",selected) || selected!=0 ||
        !InHierarchy(v.content[0])) {
        LogErrorF("Mod menu: initial page activation failed index=%d",selected);
        return false;
    }
    bool titleOk{};
    Call(uiApi.setTitle,v.title,{UnityResolve::UnityType::String::New("MOD 管理")},"OverlayTitleView.SetTitle",&titleOk);
    if (!titleOk || !Run(v.footer,"CloseGlobalMenu")) return false;
    float alpha=1.f, duration=.18f;
    bool allow=true;
    Run(v.gate,"set_interactable",{&allow});
    if (!uiApi.fade || !Call(uiApi.fade,nullptr,{v.gate,&alpha,&duration},"native page fade"))
        if (!GateScreen(true)) return false;
    Run(v.title,"PlayInAnimation");
    v.phase=NativeView::Interactive;
    v.firstLayoutFrames=2;
    v.ready=true;
    LogF("Mod menu: native manager ready pages=%d switches=%zu footer=1 tabWidth=%.1f",count,g_toggleBindings.size(),width);
    GakumasMod::Runtime::AuditLivePatches("mod menu opened");
    return true;
}

void LeaveNative(NativeView::Action action) {
    auto& v=g_view;
    v.action=NativeView::None;
    if (v.phase!=NativeView::Interactive) return;
    LogF("Mod menu: navigation action=%d",int(action));
    void* token{};
    if (!CallValue(FindMethodOnObject(v.cancel,"get_Token",0),v.cancel,{},"navigation token",token)) return;
    if (action==NativeView::Help) { Run(v.footer,"OpenHelpAsync",{&token}); return; }
    if (action==NativeView::Menu || action==NativeView::Back) {
        // The menu opened by Back must outlive this page.
        if (action==NativeView::Back) token=nullptr;
        if (!Run(v.footer,"OpenGlobalMenuAsync",{&token}) || action==NativeView::Menu) return;
        v.phase=NativeView::Returning;
    } else if (action==NativeView::Home) {
        auto button=Get(Get(v.footer,"get_View"),"get_HomeButton");
        if (!Alive(button) || !Run(button,"OnClickedHandler")) return;
        v.phase=NativeView::GoingHome;
    }
    v.deadline=GetTickCount64()+(v.phase==NativeView::GoingHome ? 450 : 2000);
}

// A vanilla actor has no graft skeleton. Only the game's scene owner
// can replace that actor. Do not edit actor dictionaries or call save APIs.

void* ActorScreen(void* origin) {
    auto current=origin;
    for (int i=0;current && i<5;++i) {
        auto name=ClassNameOf(current);
        if (!std::strcmp(name,"HomeTopScreenPresenter") ||
            !std::strcmp(name,"CostumeSelectScreenPresenter")) break;
        auto next=Get(current,"get_TopScreen");
        if (!next || next==current) next=Get(current,"get_TopNode");
        if (!next || next==current) break;
        current=next;
    }
    return current;
}

void FinishActorReload(bool ok) {
    auto& v=g_view;
    auto& row=*v.reloading;
    if (!ok && v.reloadStarted)
        ok=GakumasMod::Runtime::VerifyActorReload(row.modId,row.enabled);
    const bool failed=v.reloadStarted && !ok;
    SetCampusText(row.statusText,RowDetailText(row.detailPrefix,
        failed ? "重载失败，请重新进入换装" : ""),"actor reload status");
    LogF("Mod menu: actor refresh mod=%s started=%d verified=%d",row.modId.c_str(),v.reloadStarted,ok);
    v.reloadStarted=false;
    GakumasMod::Runtime::AuditLivePatches("after actor reload");
    v.homeManager=v.reloadTask=nullptr;
    v.reloading=nullptr;
    v.waitingForIdle=v.recovered=false;
    v.retryAt=v.verifyUntil=0;
    bool input=true;
    Run(v.gate,"set_interactable",{&input});
}

bool AwaitActor(void* task) {
    auto& v=g_view;
    if (!task || std::strcmp(ClassNameOf(task),"UniTask")) return false;
    v.reloadTask=Hold(Call(FindMethodOnObject(task,"GetAwaiter",0),g_objectUnbox(task),{},"reload awaiter"));
    if (!v.reloadTask) return false;
    v.deadline=GetTickCount64()+15000;
    return true;
}

bool RecoverHome() {
    auto& v=g_view;
    if (!v.homeManager || v.recovered) return false;
    v.recovered=true;
    void* token=nullptr;
    LogF("Mod menu: recovering home actor situation=%d",v.situation);
    return AwaitActor(Call(FindMethodOnObject(v.homeManager,"UpdateCharactersAsync",1),
        v.homeManager,{&token},"recover home actors"));
}

void StartActorReload() {
    auto& v=g_view;
    v.waitingForIdle=false;
    if (!Alive(v.origin) || Get(v.scene,"get_TopNode")!=v.origin) return;
    auto presenter=ActorScreen(v.origin);
    if (!presenter) return;
    auto screen=ClassNameOf(presenter);
    LogF("Mod menu: actor route origin=%s screen=%s mod=%s",ClassNameOf(v.origin),screen,v.reloading->modId.c_str());
    void* token=nullptr;
    void* task=nullptr;
    if ((!std::strcmp(screen,"HomeTopScreenPresenter") || !std::strcmp(screen,"HomeWindowPresenter")) && uiApi.homeManager) {
        auto manager=Call(FindMethodInClass(uiApi.homeManager,"get_Instance",0),nullptr,{},"home manager");
        auto layout=Get(manager,"get_SceneLayout");
        bool busy=true, alive=false;
        if (!layout || !Number(layout,"get_CurrentType",v.situation) ||
            !CallValue(FindMethodOnObject(manager,"get_IsWaitTransitionMotion",0),manager,{},"home motion",busy)) return;
        if (busy || !v.situation) { v.waitingForIdle=true; return; }
        if (!CallValue(FindMethodOnObject(manager,"IsActorAlive",1),manager,{&v.situation},"home actor",alive)) return;
        if (!alive) { v.waitingForIdle=true; return; }
        auto load=FindMethodOnObject(manager,"TryLoadActorAsync",2);
        if (!CompiledBodyOf(load) || !CompiledBodyOf(FindMethodOnObject(manager,"ResetCurrentSituationType",0)) ||
            !CompiledBodyOf(FindMethodOnObject(manager,"UpdateCharactersAsync",1)) ||
            !CompiledBodyOf(FindMethodOnObject(manager,"DestroyActor",1))) return;
        v.homeManager=Hold(manager);
        if (!v.homeManager) return;
        Run(manager,"TryCancelTapReactionCancellationToken");
        v.reloadStarted=true;
        if (!Run(manager,"DestroyActor",{&v.situation})) return;
        task=Call(load,manager,{&v.situation,&token},"recreate current home actor");
    } else if (!std::strcmp(screen,"CostumeSelectScreenPresenter")) {
        auto controller=Ref(presenter,"_costume3DController");
        bool busy=true;
        if (!controller || !CallValue(FindMethodOnObject(controller,"get_IsChangeCostume",0),
            controller,{},"costume motion",busy)) return;
        if (busy) { v.waitingForIdle=true; return; }
        auto bodyId=ManagedStringValue(controller,FindMethodOnObject(controller,"get_CurrentActorBodyCostumeId",0),"body id");
        auto headId=ManagedStringValue(controller,FindMethodOnObject(controller,"get_CurrentActorHeadCostumeId",0),"head id");
        if (bodyId.empty() || headId.empty()) return;
        auto catalog=LoadMasterCatalog();
        void *body=nullptr,*head=nullptr;
        for (auto o:catalog.costumes)
            if (ManagedStringValue(o,g_costumeGetId,"body key")==bodyId) { body=o; break; }
        for (auto o:catalog.costumeHeads)
            if (ManagedStringValue(o,g_costumeHeadGetId,"head key")==headId) { head=o; break; }
        if (!body || !head) return;
        bool idle=true;
        v.reloadStarted=true;
        task=Call(FindMethodOnObject(controller,"CreateActorAsync",4),controller,
            {body,head,&idle,&token},"recreate current preview actor");
    } else {
        LogF("Mod menu: deferred actor reload on %s",screen);
        return;
    }
    if (!task && v.homeManager) { RecoverHome(); return; }
    AwaitActor(task);
}

void RequestActorReload(ModToggleBinding& row) {
    auto& v=g_view;
    if (v.reloading) return;
    v.reloading=&row;
    v.waitingForIdle=true;
    v.deadline=GetTickCount64()+4000;
    bool input=false;
    Run(v.gate,"set_interactable",{&input});
    LogF("Mod menu: actor refresh requested mod=%s",row.modId.c_str());
}

void PollActorReload() {
    auto& v=g_view;
    auto now=GetTickCount64();
    if (now<v.retryAt) return;
    if (v.waitingForIdle) {
        if (now>=v.deadline) { FinishActorReload(false); return; }
        v.retryAt=now+150;
        StartActorReload();
        if (!v.waitingForIdle && !v.reloadTask) FinishActorReload(false);
        return;
    }
    if (v.verifyUntil) {
        if (GakumasMod::Runtime::VerifyActorReload(v.reloading->modId,v.reloading->enabled))
            FinishActorReload(true);
        else if (now>=v.verifyUntil) FinishActorReload(false);
        else v.retryAt=now+150;
        return;
    }
    auto a=v.reloadTask;
    bool done=false,ok=false;
    if (CallValue(FindMethodOnObject(a,"get_IsCompleted",0),g_objectUnbox(a),{},"actor task",done) &&
        !done && GetTickCount64()<v.deadline) return;
    if (done) Call(FindMethodOnObject(a,"GetResult",0),g_objectUnbox(a),{},"actor task result",&ok);
    if (ok && v.homeManager) {
        int current{};
        bool alive=false;
        ok=Number(Get(v.homeManager,"get_SceneLayout"),"get_CurrentType",current) &&
           current==v.situation && CallValue(FindMethodOnObject(v.homeManager,"IsActorAlive",1),
             v.homeManager,{&current},"reloaded actor alive",alive) && alive &&
           Run(v.homeManager,"ResetCurrentSituationType");
    }
    v.reloadTask=nullptr;
    if (!ok) {
        if (done && v.homeManager && Get(v.scene,"get_TopNode")==v.origin && RecoverHome()) return;
        FinishActorReload(false);
        return;
    }
    v.verifyUntil=now+2000;
}

void ProcessManager() {
    auto& v=g_view;
    if (!v.root) return;
    bool escape=(GetKeyState(VK_ESCAPE)&0x8000)!=0 && GetActiveWindow()==GetForegroundWindow();
    if (!Alive(v.root) || !Alive(v.footer)) { CloseManager(); return; }
    if (!Alive(v.scene)) { CloseManager(); return; }
    {
        auto top=Get(v.scene,"get_TopNode");
        if (top && top!=v.origin) {
            Log("Mod menu: scene navigation committed.");
            CloseManager();
            return;
        }
        if (v.reloading) { PollActorReload(); return; }
        if (v.phase==NativeView::Returning || v.phase==NativeView::GoingHome) {
            if (v.phase==NativeView::Returning && MenuVisible()) CloseManager();
            else if (GetTickCount64()>=v.deadline) {
                if (v.phase==NativeView::GoingHome) CloseManager();
                else {
                    Log("Mod menu: menu did not open, retaining current page.");
                    v.phase=NativeView::Interactive;
                }
            }
            return;
        }
    }
    bool back=escape && !v.escapeHeld;
    v.escapeHeld=escape;
    if (back && v.ready) {
        if (!MenuVisible()) LeaveNative(NativeView::Back);
        return;
    }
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
        if (current>=0 && current<2 && v.emptyTitle[current]) {
            SetCampusText(v.emptyTitle[current],current ? "暂无发型 MOD" : "暂无服装 MOD","active empty title");
            SetCampusText(v.emptyDetail[current],"请将对应类型的 MOD 放入 gakumas-mod\\mods 后重新启动游戏。","active empty detail");
        }
        LogF("Mod menu: native tab selected index=%d",current);
    }
    if (v.firstLayoutFrames && --v.firstLayoutFrames==0 && v.index==0) {
        auto rect=TransformOf(v.page[0]);
        Call(uiApi.layout,nullptr,{rect},"settled costume layout");
        Vector2 pos{};
        CallValue(uiApi.getPosition,rect,{},"settled page position",pos);
        float alpha=1.f;
        if (auto fade=Get(v.page[0],"get_RootFade"))
            CallValue(FindMethodOnObject(fade,"get_alpha",0),fade,{},"settled page opacity",alpha);
        LogF("Mod menu: settled costume content active=%d x=%.1f y=%.1f alpha=%.2f",
            InHierarchy(v.content[0]),pos.x,pos.y,alpha);
    }
    for (auto& b:g_toggleBindings) {
        if (!b.clicked) continue;
        b.clicked=false;
        bool actual{};
        if (CallValue(FindMethodOnObject(b.toggle,"get_IsOn",0),b.toggle,{},"native click result",actual)
            && actual==b.enabled) continue;
        if (HandleModToggle(&b) && GakumasMod::Runtime::NeedsActorReload(b.modId))
            RequestActorReload(b);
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
    auto& v=g_view;
    if (g_pressOriginal) g_pressOriginal(self,method);
    if (!self || v.reloading || !v.ready || v.phase!=NativeView::Interactive) return;
    if (self==v.back) v.action=NativeView::Back;
    else if (self==v.home) v.action=NativeView::Home;
    else if (self==v.menu) v.action=NativeView::Menu;
    else if (self==v.help) v.action=NativeView::Help;
    else for (auto& b:g_toggleBindings)
        if (b.button==self) { b.clicked=true; break; }
}
