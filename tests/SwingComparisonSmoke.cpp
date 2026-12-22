// Offline smoke test of the actual second pass and sampler. The fake objects
// model the subset of Unity used here, not IL2CPP layout or solver dynamics.
#include <algorithm>
#include <array>
#include <atomic>
#include <cassert>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <optional>
#include <sstream>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>

namespace Paths {
    std::filesystem::path output;
    auto Root() { return output; }
}
namespace Log {
    void WarnFmt(const char*, ...) {}
    void InfoFmt(const char*, ...) {}
    void Error(const char*) { assert(false); }
}
struct Limit {
    void* bone{};
    bool low[3]{},high[3]{};
};
struct Vec { float x{},y{},z{},w{1}; };
Vec InvertQuaternion(Vec q) { return q; }
Vec RotateVectorByQuaternion(Vec,Vec v) { return v; } // identity mounts
namespace UnityResolve {
    struct Field { size_t offset; };
    struct Class {
        template<class T> T* Get(std::string key) {
            static T bone{offsetof(Limit,bone)},lower{offsetof(Limit,low)},upper{offsetof(Limit,high)};
            return key=="bone" ? &bone : key=="min" ? &lower : &upper;
        }
    };
    namespace UnityType {
        struct GameObject {
            std::vector<void*> nodes;
            template<class T> auto GetComponentsInChildren(Class*,bool) { return nodes; }
        };
        struct Transform {
            std::string name;
            Transform* parent{};
            Limit limit;
            Vec pos,rot;
            GameObject go;
            auto GetParent() {return parent;}
            auto GetPosition() {return pos;}
            auto GetRotation() {return rot;}
            auto GetLocalRotation() {return rot;}
            auto GetGameObject() {return &go;}
        };
    }
}
struct LocalIpBoneSwing {
    struct Measurement { std::string donor,role; int depth{},donorDepth{}; };
    std::optional<Measurement> measurement;
    std::string referenceName;
    std::array<bool,3> referenceMin{},referenceMax{};
};
struct LocalIpBone { std::string name; std::optional<LocalIpBoneSwing> swing; };
using LocalIpExtraBone=LocalIpBone;
std::mutex g_swingStateMutex;
auto FindClassByName(const char*) { static UnityResolve::Class c; return &c; }
bool IsNativeObjectAlive(void* p) {return p!=nullptr;}
auto GetComponentTransform(void* p) {return static_cast<UnityResolve::UnityType::Transform*>(p);}
auto GetHierarchyRootGameObject(void* p) {return GetComponentTransform(p)->GetGameObject();}
auto GetUnityObjectNameString(void* p) {return GetComponentTransform(p)->name;}
void* EnsureReferenceField(void* node,UnityResolve::Class*,const char*,const char*) {
    return &GetComponentTransform(node)->limit;
}
void SetManagedReferenceField(void* info,size_t,void* node) {static_cast<Limit*>(info)->bone=node;}

#include "../src/runtime/SwingComparison.inl"
#include <utility>
#include <type_traits>

int activeHandles{}, timingCalls{};
namespace UnityResolve {
    template<class T> T Invoke(std::string api,void* target,bool=false) {
        if (api=="il2cpp_gchandle_new") ++activeHandles;
        if (api=="il2cpp_gchandle_free") --activeHandles;
        if constexpr (!std::is_void_v<T>) return static_cast<T>(target);
    }
}
namespace Il2cppUtils {
    auto GetClass(const char*,const char*,const char* name) { return FindClassByName(name); }
}
template<class T> struct UnityArray {
    unsigned max_length{33};
    std::array<T,33> nodes;
    T At(unsigned i) {return nodes.at(i);}
};
UnityArray<void*> joints;
auto GetSkinnedMeshRendererBones(void*) {return &joints;}
void* GetSkinnedMeshRendererSharedMesh(void* r) {return r;}
void ReadJointTiming(unsigned,unsigned) {++timingCalls;}
#include "../src/runtime/JointComparison.inl"

int main(int argc,char** argv) {
    assert(argc==2);
    Paths::output=argv[1];
    SwingTransform actor{"actor"},a{"new",&actor},b{"old",&actor},dup{"old",&actor};
    actor.go.nodes={&a,&b};
    LocalIpBoneSwing spec;
    spec.referenceName="old";
    spec.referenceMin[0]=true;
    spec.referenceMax[2]=true;
    LinkSwingReferences(&actor,{&a},{{"new",spec}},{});
    assert(a.limit.bone==&b && !b.limit.bone && a.limit.low[0] && a.limit.high[2] && !a.limit.high[1]);
    assert(!g_measuring);
    a.limit={};
    actor.go.nodes.push_back(&dup);
    LinkSwingReferences(&actor,{&a},{{"new",spec}},{});
    assert(!a.limit.bone);
    actor.go.nodes.pop_back();
    spec.measurement=ProbeSpec{"old","tip",1,1};
    g_probeSpecs.emplace("other-actor",*spec.measurement);
    LinkSwingReferences(&actor,{&a},{},{{"new",spec}});
    for(int i=0;i<306;++i) {
        actor.pos.x=static_cast<float>(i);
        a.pos.x=b.pos.x=actor.pos.x+1;
        a.rot.z=b.rot.z=.001f*i;
        MeasureSwing(&actor);
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    assert(!g_measuring);
    std::ifstream in(Paths::output/"swing-compare.log");
    std::string line;
    int frames=0;
    bool scoped=false;
    while(std::getline(in,line)) {
        if(line.starts_with("[SwingFrame]")) frames+=4;
        if(line.starts_with("[SwingPairs]") && line.ends_with("paired=1 requested=1")) scoped=true;
    }
    assert(scoped);
    assert(frames==300);
    ResetSwingMeasurement(true);
    assert(g_captures.empty() && g_probeSpecs.empty());
    SwingTransform hips{"Hips"},hand{"RightHand"},arm{"RightForeArm"};
    joints.nodes={&hips,&arm,&hand};
    std::array<SwingTransform,30> fingers{};
    int slot=0;
    for(std::string side:{"Left","Right"})
        for(std::string digit:{"Thumb","Index","Middle","Ring","Pinky"})
            for(int j=1;j<=3;++j) {
                fingers[slot].name=side+"Hand"+digit+std::to_string(j);
                joints.nodes[3+slot]=&fingers[slot];
                ++slot;
            }
    ScheduleJointCapture(&dup,"unused");
    MeasureJoints(&actor);
    assert(!activeHandles);
    ScheduleJointCapture(&a,"outfit");
    MeasureJoints(&actor);
    assert(activeHandles==1);
    ClearJointCapture(false);
    assert(!activeHandles);
    for(int i=0;i<310;++i) MeasureJoints(&actor);
    assert(!g_jointPending && activeHandles==0 && timingCalls==21);
    ClearJointCapture(true);
    std::ifstream probe(Paths::output/"joint-compare.log");
    int complete=0;
    while(std::getline(probe,line)) {
        if(line.starts_with("[JointDone]")) ++complete;
        if(line.starts_with("[JointStart]")) {
            assert(line.ends_with("RightHandPinky3"));
            for(auto& finger:fingers) assert(line.find(finger.name)!=std::string::npos);
        }
    }
    assert(complete==1);
}
