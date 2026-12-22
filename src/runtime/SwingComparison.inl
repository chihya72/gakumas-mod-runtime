// Included inside the runtime's anonymous namespace. Main-thread sampling is
// opt-in. The templates contain names only, never pointers to a live avatar.
using SwingTransform = UnityResolve::UnityType::Transform;
using SwingObject = UnityResolve::UnityType::GameObject;
using ProbeSpec = LocalIpBoneSwing::Measurement;
struct SwingProbe {
    SwingTransform *node, *base, *original, *originalBase;
    std::string name, donor, role;
    std::string rows;
};
struct SwingCapture {
    std::vector<SwingProbe> probes;
    unsigned id{}, frames{};
    std::chrono::steady_clock::time_point start;
};
std::unordered_map<std::string, ProbeSpec> g_probeSpecs;
std::unordered_map<void*, SwingCapture> g_captures;
std::atomic_bool g_measuring{false};
unsigned g_captureSerial{};
std::ofstream g_captureLog;

// Caller owns g_swingStateMutex.
void ResetSwingMeasurement(bool forget) {
    g_captures.clear();
    if (forget) {
        g_probeSpecs.clear();
        if (g_captureLog.is_open()) g_captureLog.close();
    }
    g_measuring.store(!g_probeSpecs.empty(), std::memory_order_relaxed);
}

std::unordered_map<std::string, void*> UniqueSwingNodes(SwingObject* root, UnityResolve::Class* cls) {
    std::unordered_map<std::string, void*> result;
    if (root && cls && IsNativeObjectAlive(root)) {
        for (auto node : root->GetComponentsInChildren<void*>(cls,true)) {
            if (!node || !IsNativeObjectAlive(node)) continue;
            auto [it, inserted] = result.emplace(GetUnityObjectNameString(node),node);
            if (!inserted) it->second = nullptr;
        }
    }
    return result;
}

// Second pass: both forward and backward references are now resolvable.
// Never write a component that came from the target costume.
void LinkSwingReferences(void* renderer, const std::vector<void*>& created,
    const std::vector<LocalIpBone>& bones, const std::vector<LocalIpExtraBone>& tips) {
    std::unordered_map<std::string, const LocalIpBoneSwing*> links;
    std::unordered_map<std::string, ProbeSpec> requests;
    auto collect = [&](const auto& items) {
        for (const auto& b : items) {
            if (!b.swing) continue;
            if (!b.swing->referenceName.empty()) links.emplace(b.name, &*b.swing);
            if (b.swing->measurement) requests.emplace(b.name, *b.swing->measurement);
        }
    };
    collect(bones);
    collect(tips);
    if (!requests.empty()) {
        std::lock_guard lock(g_swingStateMutex);
        for (const auto& [name, spec] : requests) g_probeSpecs.insert_or_assign(name,spec);
        ResetSwingMeasurement(false);
    }
    if (links.empty()) return;
    auto cls = FindClassByName("ActorSwingDynamicBone");
    auto info = FindClassByName("ReferenceLimitInfo");
    auto root = reinterpret_cast<SwingObject*>(GetHierarchyRootGameObject(renderer));
    auto nodes = UniqueSwingNodes(root, cls);
    auto target = info ? info->Get<UnityResolve::Field>("bone") : nullptr;
    auto lo = info ? info->Get<UnityResolve::Field>("min") : nullptr;
    auto hi = info ? info->Get<UnityResolve::Field>("max") : nullptr;
    size_t count = 0;
    for (auto node : created) {
        const auto name = GetUnityObjectNameString(node);
        auto it = links.find(name);
        if (it == links.end()) continue;
        const auto& s = *it->second;
        auto source = nodes.find(s.referenceName);
        if (!cls || !target || !lo || !hi || source == nodes.end() ||
            !source->second || source->second == node) {
            Log::WarnFmt("[ModAsset] Missing/ambiguous reference limit: %s -> %s",
                name.c_str(),s.referenceName.c_str());
            continue;
        }
        auto ref = EnsureReferenceField(node,cls,"referenceLimitInfo","ReferenceLimitInfo");
        if (!ref) continue;
        SetManagedReferenceField(ref,target->offset,source->second);
        // Unity.Mathematics.bool3 consists of three consecutive Boolean fields.
        for (int i=0; i<3; ++i) {
            static_cast<unsigned char*>(ref)[lo->offset+i] = s.referenceMin[i];
            static_cast<unsigned char*>(ref)[hi->offset+i] = s.referenceMax[i];
        }
        ++count;
    }
    Log::InfoFmt("[ModAsset] Linked reference limits: %zu/%zu",count,links.size());
}

SwingTransform* ProbeBase(SwingTransform* t, int depth) {
    while (t && depth-- > 0) t = t->GetParent();
    return t;
}

void AppendProbe(std::ostream& out, SwingTransform* t, SwingTransform* base) {
    auto q = t->GetLocalRotation();
    auto p = t->GetPosition();
    auto b = base->GetPosition();
    auto v = RotateVectorByQuaternion(InvertQuaternion(base->GetRotation()),
        {p.x-b.x,p.y-b.y,p.z-b.z});
    out << ',' << q.x << ',' << q.y << ',' << q.z << ',' << q.w
        << ',' << v.x << ',' << v.y << ',' << v.z;
}

void MeasureSwing(void* actor) {
    if (!g_measuring.load(std::memory_order_relaxed) || !actor) return;
    std::lock_guard lock(g_swingStateMutex);
    if (g_probeSpecs.empty()) return;
    auto [entry, fresh] = g_captures.try_emplace(actor);
    auto& capture = entry->second;
    if (fresh) {
        auto root = GetComponentTransform(actor);
        auto nodes = UniqueSwingNodes(root ? root->GetGameObject() : nullptr,
            FindClassByName("ActorSwingDynamicBone"));
        auto find = [&](const std::string& key) -> SwingTransform* {
            auto i = nodes.find(key);
            return i != nodes.end() && i->second ? GetComponentTransform(i->second) : nullptr;
        };
        size_t requested = 0;
        for (const auto& [name, spec] : g_probeSpecs) {
            if (!nodes.count(name)) continue;
            ++requested;
            auto node = find(name), original = find(spec.donor);
            auto base = ProbeBase(node,spec.depth), other = ProbeBase(original,spec.donorDepth);
            if (node && original && node != original && base && other)
                capture.probes.push_back({node,base,original,other,name,spec.donor,spec.role,{}});
        }
        if (!capture.probes.empty()) {
            if (!g_captureLog.is_open()) {
                g_captureLog.open(Paths::Root() / "swing-compare.log",std::ios::app);
                if (!g_captureLog) {
                    Log::Error("[ModAsset] Cannot write swing-compare.log");
                    ResetSwingMeasurement(true);
                    return;
                }
            }
        }
        capture.id = ++g_captureSerial;
        capture.start = std::chrono::steady_clock::now();
        if (capture.probes.empty()) return;
        g_captureLog << "[SwingPairs] id=" << capture.id << " paired=" << capture.probes.size()
            << " requested=" << requested << '\n';
    }
    if (capture.frames >= 300 || capture.probes.empty()) return;
    const auto seconds = std::chrono::duration<double>(
        std::chrono::steady_clock::now()-capture.start).count();
    ++capture.frames;
    for (auto& p : capture.probes) {
        if (!IsNativeObjectAlive(p.node) || !IsNativeObjectAlive(p.original) ||
            !IsNativeObjectAlive(p.base) || !IsNativeObjectAlive(p.originalBase)) {
            g_captures.erase(entry);
            return;
        }
        std::ostringstream row;
        row << seconds;
        AppendProbe(row,p.node,p.base);
        AppendProbe(row,p.original,p.originalBase);
        p.rows += row.str() + ";";
        if (capture.frames % 4 == 0) {
            g_captureLog << "[SwingFrame] " << capture.id << ' ' << capture.frames << ' '
                << p.name << ' ' << p.donor << ' ' << p.role << ' ' << p.rows << '\n';
            p.rows.clear();
        }
    }
    if (capture.frames == 300) {
        g_captureLog << "[SwingDone] id=" << capture.id << " pairs=" << capture.probes.size() << std::endl;
        capture.probes.clear();
        if (std::none_of(g_captures.begin(),g_captures.end(),
                [](const auto& item){return !item.second.probes.empty();})) {
            g_captureLog.close();
            g_measuring.store(false,std::memory_order_relaxed);
        }
    }
}
