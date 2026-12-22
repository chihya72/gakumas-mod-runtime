// Bounded, read-only sampling after native animation. Match the actual shared
// mesh on each live actor, including outfits with no new dynamic bones.
struct JointCapture {
    void* arrayHandle{};
    std::vector<std::pair<std::string,unsigned>> joints;
    unsigned base{}, frames{}, id{};
    std::string mod;
    std::chrono::steady_clock::time_point start;
    void release() {
        if (arrayHandle) UnityResolve::Invoke<void>("il2cpp_gchandle_free",std::exchange(arrayHandle,nullptr));
    }
};
std::atomic_bool g_jointPending{};
std::unordered_map<void*,std::string> g_jointMeshes;
std::unordered_map<void*,JointCapture> g_jointSamples;
unsigned g_jointSerial{};
std::ofstream g_jointLog;

// Called with g_swingStateMutex held.
void ClearJointCapture(bool forget) {
    for (auto& [_,sample] : g_jointSamples) sample.release();
    g_jointSamples.clear();
    if (forget) g_jointMeshes.clear();
    if (g_jointLog.is_open()) g_jointLog.close();
    g_jointPending.store(!g_jointMeshes.empty(),std::memory_order_relaxed);
}

void ScheduleJointCapture(void* mesh,const std::string& mod) {
    std::lock_guard lock(g_swingStateMutex);
    if (g_jointMeshes.size()>=64) g_jointMeshes.clear();
    g_jointMeshes[mesh]=mod;
    ClearJointCapture(false);
}

void ReadJointTiming(unsigned id,unsigned frame);

void MeasureJoints(void* actor) {
    if (!actor || !g_jointPending.load(std::memory_order_relaxed)) return;
    std::unique_lock lock(g_swingStateMutex,std::try_to_lock);
    if (!lock || g_jointMeshes.empty()) return;
    auto [it,fresh]=g_jointSamples.try_emplace(actor);
    auto& s=it->second;
    if (fresh) {
        auto t=GetComponentTransform(actor);
        auto root=t?t->GetGameObject():nullptr;
        static auto cls=Il2cppUtils::GetClass("UnityEngine.CoreModule.dll","UnityEngine","SkinnedMeshRenderer");
        if (!root || !cls) return;
        for (auto r : root->GetComponentsInChildren<void*>(cls,true)) {
            if (!IsNativeObjectAlive(r)) continue;
            auto hit=g_jointMeshes.find(GetSkinnedMeshRendererSharedMesh(r));
            if (hit==g_jointMeshes.end()) continue;
            auto bones=GetSkinnedMeshRendererBones(r);
            if (!bones || bones->max_length>4096) continue;
            std::unordered_map<std::string,unsigned> indices;
            for (unsigned j=0;j<bones->max_length;++j) {
                auto node=bones->At(j);
                if (IsNativeObjectAlive(node)) indices.emplace(GetUnityObjectNameString(node),j);
            }
            if (!indices.contains("Hips")) continue;
            s.base=indices.at("Hips");
            for (std::string side : {"Left","Right"}) {
                std::vector<std::string> labels{"Arm","ForeArm","ForeArm_Roll_H","Hand_H","Hand"};
                for (std::string finger : {"Thumb","Index","Middle","Ring","Pinky"})
                    for (int joint=1;joint<=3;++joint)
                        labels.push_back("Hand"+finger+std::to_string(joint));
                for (const auto& name : labels) {
                    auto p=indices.find(side+name);
                    if (p!=indices.end()) s.joints.emplace_back(p->first,p->second);
                }
            }
            if (s.joints.empty()) continue;
            s.arrayHandle=UnityResolve::Invoke<void*>("il2cpp_gchandle_new",bones,false);
            if (!s.arrayHandle) return;
            s.id=++g_jointSerial;
            s.mod=hit->second;
            s.start=std::chrono::steady_clock::now();
            if (!g_jointLog.is_open()) g_jointLog.open(Paths::Root()/"joint-compare.log",std::ios::app);
            if (!g_jointLog) { s.release(); return; }
            g_jointLog<<"[JointStart] id="<<s.id<<" mod="<<s.mod<<" columns=time";
            for (const auto& [key,index] : s.joints) g_jointLog<<' '<<key;
            g_jointLog<<'\n';
            break;
        }
    }
    if (!s.arrayHandle) return;
    auto bones=UnityResolve::Invoke<UnityArray<void*>*>("il2cpp_gchandle_get_target",s.arrayHandle);
    auto base=bones?static_cast<SwingTransform*>(bones->At(s.base)):nullptr;
    if (!base || !IsNativeObjectAlive(base)) { s.release(); return; }
    ++s.frames;
    std::ostringstream row;
    row<<"[JointFrame] "<<s.id<<' '<<s.frames<<' '
       <<std::chrono::duration<double>(std::chrono::steady_clock::now()-s.start).count();
    for (const auto& [key,index] : s.joints) {
        auto node=static_cast<SwingTransform*>(bones->At(index));
        if (!node || !IsNativeObjectAlive(node)) { s.release(); return; }
        AppendProbe(row,node,base);
    }
    g_jointLog<<row.str()<<'\n';
    if (s.frames%30==1 || s.frames%30==2) ReadJointTiming(s.id,s.frames);
    if (s.frames>=300) {
        g_jointLog<<"[JointDone] id="<<s.id<<std::endl;
        s.release();
        if (std::none_of(g_jointSamples.begin(),g_jointSamples.end(),
                [](const auto& p){return p.second.arrayHandle!=nullptr;}))
            g_jointPending.store(false,std::memory_order_relaxed);
    }
}
