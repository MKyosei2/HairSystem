#include "Foundation.h"
#include "../../../include/hairgpu/SegmentGroupAdaptivePayload.h"
#include <algorithm>
#include <cctype>
#include <regex>
#include <set>
#include <sstream>
#include <stdexcept>
#define WIN32_LEAN_AND_MEAN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
namespace experiment {
namespace {
constexpr const char* baseline="4f4c6210d7be40a0b5d522789d2684ade86d3de9";
const std::vector<std::string> required={".github/workflows/windows-build-test.yml",".github/workflows/novelty01-formal-gate.yml","include/hairgpu/SegmentGroupAdaptivePayload.h","apps/dx11_viewer/shaders/HairSegmentGroupAdaptivePayloadRuntime.hlsl","apps/dx11_viewer/shaders/HairNovelty01RenderDirtyCache.hlsl","apps/dx11_viewer/src/GpuHairViewer.h","apps/dx11_viewer/src/GpuHairViewer.cpp","apps/dx11_viewer/src/GpuHairViewer_parts/16_segment_group_adaptive_payload_complete.inl","apps/dx11_viewer/src/GpuHairViewer_parts/17_novelty01_formal_evidence.inl","apps/dx11_viewer/src/GpuHairViewer_parts/18_novelty01_render_dirty_range_consumer.inl","tools/final_stage/native/RuntimeCase.cpp","tools/final_stage/native/AssetBinding.cpp","tools/final_stage/native/Readiness.cpp","tools/final_stage/Run_Novelty01_Readiness_Smoke.ps1","tools/final_stage/native/NoveltySourceContracts.cpp","tools/final_stage/native/AssetBinding.cpp","tools/final_stage/native/NativePreflight.cpp"};
const std::vector<std::string> obsolete={"overlay","replacement","tools/apply_novelty01_69_3_complete.py","tools/apply_novelty01_69_4_complete.py","tools/apply_novelty01_complete.py","tools/apply_novelty01_sgapt.py","tools/final_stage/apply_formal_asset_binding_patch.py","patches/hairgpu_final_run_formal_asset_binding.patch","files","tools/repair_novelty01_premerge.py","tools/verify_novelty01_sgapt.py"};
const std::vector<std::pair<std::string,unsigned>> entries={{"N01InitializeCS",0},{"N01BuildBlocksCS",0},{"N01InvalidateBlocksCS",0},{"N01DescribeClassifyCS",0},{"N01ApplyTransitionsFinalFlagsCS",0},{"N01FinalizeBlocksCS",0},{"N01ScanLocalCS",1},{"N01ScanBlocksCS",1},{"N01ScatterListsCS",1},{"N01BuildSleepingIdentityListCS",1},{"N01CarryNonOptionalPayloadsCS",2},{"N01RemapPayloadCS",2},{"N01ApplyStaticCS",2},{"N01RepairCS",2},{"N01UpdateCacheCS",2},{"N01ShadowValidateCS",2},{"N01ClearDynamicGuideLambdasCS",3},{"N01IntegrateDynamicGuidesCS",3},{"N01DistanceDynamicGuidesCS",3},{"N01BendDynamicGuidesCS",3},{"N01CollisionDynamicGuidesCS",3},{"N01StabilityGuardDynamicGuidesCS",3},{"N01IntegrateDynamicCS",3},{"N01DistanceConstraintCS",3},{"N01BendConstraintCS",3},{"N01CollisionCS",3},{"N01ClearHashCS",3},{"N01BuildHashCS",3},{"N01SelfCollisionCS",3},{"N01VelocityRecoveryCS",3},{"N01WatchdogCS",3},{"N01RootBindCS",4},{"N01FollowerLocalCS",4},{"N01BuildFollowerFlagsCS",5},{"N01BuildSharedCandidatesCS",6},{"N01ResolveSharedPointsCS",6},{"N01ValidatePayloadOwnersCS",7},{"N01WritePayloadOwnersCS",7},{"N01RetirePayloadOwnersCS",7},{"N01ClearGuideDirtyRangesCS",8},{"N01ReduceGuideDirtyRangesCS",8},{"N01BuildRootFramesCS",13},{"N01BuildGuideDirtyRangesCS",8},{"N01PropagateFollowerRenderRangesCS",8},{"N01FinalizeGuideDirtyRangeCountersCS",8},{"N01CompareGroundTruthCS",9},{"N01VerifyInvariantsCS",9},{"N01BuildIndirectArgumentsCS",10},{"N01MigrateCoreBuffersCS",10},{"N01ClearAtomicCompactionCountersCS",11},{"N01AtomicCompactCS",11},{"N01InjectDesignScenarioCS",12}};
const std::vector<std::string> render={"N01CopyGuideRenderCacheCS","N01CopyFollowerRenderCacheCS","N01ValidateRenderCacheCS"};
const std::vector<std::pair<std::string,std::vector<std::string>>> checklist={{"fixed_core_index",{"Feature_FixedGroupIndex","SegmentGroupCore","ownerGroupIndex"}},{"separate_dynamic_payload",{"DynamicPayload","payloads[","Feature_OptionalPayload"}},{"static_invalid_payload",{"payloadIndex = N01_INVALID","N01_CORE_PAYLOAD_VALID"}},{"dynamic_only_payload_access",{"N01RemapPayloadCS","extension.payloadIndex","N01Payloads[payloadIndex]"}},{"promote_to_dynamic",{"N01ApplyTransitionsFinalFlagsCS","N01_STATE_FORCED_DYNAMIC"}},{"demote_to_static",{"N01_STATE_STATIC_REUSE","N01RetirePayloadOwnersCS"}},{"final_shape_saved",{"N01UpdateCacheCS","cache.rootLocalEnd"}},{"epoch_or_fence_release",{"payloadRetireDelayFrames","safeReuseEpoch","kPayloadGenerationCount"}},{"pool_overflow_fallback",{"Counter_PayloadOverflow","N01_CORE_BASELINE_FALLBACK"}},{"version_rejects_cache",{"Feature_VersionCheck","N01_DIRTY_TOPOLOGY","dependencyVersion"}},{"rigid_root_transform",{"N01GetRootFrame","N01FromFrameLocal","currentTangent"}},{"no_index_scaled_xyz",{"rootLocalEnd","N01FromFrameLocal"}},{"hysteresis",{"Feature_Hysteresis","gStaticPositionThresholdMm","gDynamicPositionThresholdMm"}},{"minimum_residence",{"Feature_MinimumResidence","minimumResidenceEndFrame"}},{"transition_budget",{"Feature_TransitionBudget","gStaticTransitionBudget"}},{"hard_soft_split",{"hardFlags","softFlags","Feature_HardSoftDescriptor"}},{"positional_units",{"velocityDisplacementMm","accelerationDisplacementMm","rootRotationDisplacementMm"}},{"descriptor_age",{"ageFrames","gDescriptorMaximumAge"}},{"incremental_block_invalidation",{"N01InvalidateBlocksCS","Feature_IncrementalBlocks"}},{"root_not_all_dirty",{"gSweptRootBoundsMin","N01AabbIntersects"}},{"block_skip_dispatch",{"Counter_BlockSkipped","block.validFlags"}},{"shared_single_writer",{"N01ResolveSharedPointsCS","targetPointIndex"}},{"stable_reduce",{"N01CandidateBetter","sourceGroupIndex <"}},{"baseline_equivalent_solver",{"Feature_BaselineEquivalentSolve","N01IntegrateDynamicGuidesCS","N01DistanceDynamicGuidesCS","N01BendDynamicGuidesCS","N01CollisionDynamicGuidesCS","RunNovelty01GroundTruth","StepSimulation(dt)"}},{"follower_dependency_precomputed",{"followerOffsets","followerEntries","dependencyVersion"}},{"follower_local_reconstruct",{"N01FollowerLocalCS","FollowerDirtyRange"}},{"render_dirty_range",{"RenderDirtyRange","Counter_RenderRegeneratedVertices","N01CopyFollowerRenderCacheCS","runtime->renderDirtyRanges.srv.Get()","linearPointIndex / gParticlesPerStrand","N01DispatchGroups(followerPointCount, 256u)","D3D11_CS_DISPATCH_MAX_THREAD_GROUPS_PER_DIMENSION"}},{"measured_fast_path",{"proposalMillisecondsEwma","fullDynamicMillisecondsEwma","Feature_FullDynamicFastPath"}},{"watchdog_fallback",{"N01WatchdogCS","N01_CORE_BASELINE_FALLBACK"}},{"ground_truth",{"N01CompareGroundTruthCS","RunNovelty01GroundTruth"}},{"shadow_dynamic",{"N01ShadowValidateCS","Feature_ShadowDynamic"}},{"false_static_metric",{"Counter_GroundTruthFalseStatic","FalseStaticGroundTruth"}},{"false_dynamic_metric",{"Counter_FalseDynamic","N01_COUNTER_FALSE_DYNAMIC","false_dynamic_samples"}},{"payload_usage_metric",{"Counter_PayloadActive","Counter_PayloadAllocated"}},{"byte_metric",{"Counter_GroupReadBytes","Counter_PayloadWriteBytes"}},{"transition_metric",{"Counter_Transitions","Counter_TransitionBytes"}},{"follower_points_metric",{"Counter_FollowerRebuiltPoints"}},{"render_vertices_metric",{"Counter_RenderRegeneratedVertices"}},{"B2_B8",{"B2_SleepingFlag","B8_StrongestPractical"}},{"A1_A15",{"A1_NoOptionalPayload","A15_NoStableCompaction"}},{"thirty_minute",{"108000","soak"}},{"determinism",{"determinism","stateSequenceHash","compactionSequenceHash"}},{"gtx1660",{"GTX1660","hardware_profile"}},{"design_scenarios",{"ApplyNovelty01DesignScenarioForTick","N01InjectDesignScenarioCS","S17 Payload pool stress","S18 Version/descriptor fault injection"}},{"main_foundation",{"02a_required_runtime_foundation.inl"}},{"formal_asset_binding",{"HAIRGPU_FORMAL_ASSET_PATH","HAIRGPU_FORMAL_ASSET_SHA256","HAIRGPU_FORMAL_TOPOLOGY_SHA256","HAIRGPU_GENERATOR_SETTINGS_SHA256"}},{"formal_header_integration",{"struct Novelty01RuntimeState;","struct Novelty01RenderCacheState;","void ExecuteNovelty01ExperimentTick(float dt);","void RenderLegacy();"}}};
static_assert(sizeof(hairgpu::novelty01::RuntimeConstants)>0,"C++ header compile probe");
std::string trim(std::string s){auto n=s.find_first_not_of(" \r\n\t");return n==std::string::npos?"":s.substr(n,s.find_last_not_of(" \r\n\t")-n+1);}
std::string norm(std::string s){s.erase(std::remove(s.begin(),s.end(),'\r'),s.end());return s;}
std::string upper(std::string s){for(auto& c:s)c=static_cast<char>(std::toupper(static_cast<unsigned char>(c)));return s;}
std::string pathstr(const fs::path& p){return utf8(p.wstring());}
std::string read(const fs::path& p){return fs::is_regular_file(p)?norm(readFile(p)):"";}
bool has(const std::string& s,const std::string& x){return s.find(x)!=std::string::npos;}
bool hex(const std::string& s,unsigned n){return s.size()==n&&s.find_first_not_of("0123456789abcdefABCDEF")==std::string::npos;}
std::vector<std::string> matches(const std::string& s,const std::string& pattern,unsigned group=1){
    std::regex re(pattern);std::vector<std::string> v;for(std::sregex_iterator i(s.begin(),s.end(),re),e;i!=e;++i)v.push_back((*i)[group].str());return v;
}
std::set<std::string> setof(const std::vector<std::string>& a){return {a.begin(),a.end()};}
std::string join(const std::vector<std::string>& a){std::string s;for(auto& v:a){if(!s.empty())s+=", ";s+=v;}return s;}
struct Findings{
    std::vector<Json> errors,warnings;
    void add(std::string code,std::string msg,std::string path="",bool warning=false){
        (warning?warnings:errors).push_back(Json::record({{"severity",Json::string(warning?"warning":"error")},{"code",Json::string(code)},{"message",Json::string(msg)},{"path",Json::string(path)}}));
    }
    void check(bool ok,const std::string& code,const std::string& msg,const std::string& path=""){if(!ok)add(code,msg,path);}
    void markers(const std::string& s,const std::vector<std::string>& keys,const std::string& code,const std::string& p=""){for(auto& k:keys)check(has(s,k),code,"Missing marker: "+k,p);}
};
fs::path env(const wchar_t* name){DWORD n=GetEnvironmentVariableW(name,nullptr,0);if(!n)return {};std::wstring s(n,L'\0');auto got=GetEnvironmentVariableW(name,s.data(),n);if(!got||got>=n)return {};s.resize(got);return fs::path(s);}
fs::path search(const wchar_t* name){wchar_t b[32768];auto n=SearchPathW(nullptr,name,nullptr,32768,b,nullptr);return n&&n<32768?fs::path(b):fs::path{};}
fs::path findFxc(){
    auto explicitPath=env(L"FXC");if(fs::is_regular_file(explicitPath))return fs::canonical(explicitPath);
    auto direct=search(L"fxc.exe");if(!direct.empty())return direct;
    auto base=env(L"ProgramFiles(x86)");if(base.empty())base=env(L"ProgramFiles");auto kits=base/L"Windows Kits/10/bin";
    std::vector<fs::path> choices;if(fs::is_directory(kits))for(auto& e:fs::directory_iterator(kits)){auto p=e.path()/L"x64/fxc.exe";if(fs::is_regular_file(p))choices.push_back(p);}
    std::sort(choices.rbegin(),choices.rend());return choices.empty()?fs::path{}:choices.front();
}
void csv(const fs::path& p,Findings& f){
    if(!fs::is_regular_file(p)){f.add("E_TELEMETRY_MISSING","Formal telemetry CSV is missing.",pathstr(p));return;}
    auto rows=parseCsv(readFile(p));
    std::vector<std::string> requiredColumns={"schema_version","frame","source_frame","variant","feature_mask","proposal_ms_ewma","full_dynamic_ms_ewma","used_full_dynamic","ground_truth_samples","false_static_samples","false_dynamic_samples","position_rmse_mm","position_max_mm","follower_error_mm","render_error_mm"};
    for(unsigned i=0;i<64;++i)requiredColumns.push_back("counter_"+std::to_string(i));
    auto cols=rows.empty()?std::set<std::string>{}:setof(rows.front());std::vector<std::string> missing;for(auto& k:requiredColumns)if(!cols.count(k))missing.push_back(k);
    if(!missing.empty())f.add("E_TELEMETRY_COLUMNS","Missing columns: "+join(missing),pathstr(p));
    if(rows.size()<2)f.add("E_TELEMETRY_EMPTY","Formal telemetry has no rows.",pathstr(p));
}
void layout(const fs::path& repo,Findings& f){
    for(auto& p:obsolete)if(fs::exists(repo/wide(p)))f.add("E_OBSOLETE_DUPLICATE_TREE","Obsolete overlay/replacement/application artifact must be removed.",p);
    auto cpp=read(repo/L"apps/dx11_viewer/src/GpuHairViewer.cpp"),h=read(repo/L"apps/dx11_viewer/src/GpuHairViewer.h");
    if(!cpp.empty()){
        f.check(!has(cpp,"#define private")&&!has(cpp,"#undef private"),"E_ACCESS_MACRO_REWRITE","Viewer rewrites private access");
        f.check(has(cpp,"#include \"GpuHairViewer.h\""),"E_VIEWER_HEADER_INCLUDE","Missing real header");
    }
    if(!h.empty())f.markers(h,{"struct Novelty01RuntimeState;","struct Novelty01RenderCacheState;","void ExecuteNovelty01ExperimentTick(float dt);","void StepNovelty01SingleFrame();","void RenderLegacy();","void ShutdownNovelty01Routed();"},"E_FORMAL_HEADER_DECLARATION");
    for(auto p:{".github/workflows/windows-build-test.yml",".github/workflows/novelty01-formal-gate.yml"}){
        auto s=read(repo/wide(p));if(s.empty())continue;
        for(auto k:{"path.write_text(text","apply_viewer_dedup.py","chatgpt/stable-benchmark-wig","chatgpt/inextensible-stretch-guard","replacement/","overlay/"})f.check(!has(s,k),"E_WORKFLOW_RUNTIME_PATCH",k,p);
        f.markers(s,{"actions/checkout@v4","fetch-depth: 0"},"E_WORKFLOW_CHECKOUT",p);
    }
}
void shaderContract(const fs::path& repo,Findings& f){
    const auto hp=repo/L"include/hairgpu/SegmentGroupAdaptivePayload.h",sp=repo/L"apps/dx11_viewer/shaders/HairSegmentGroupAdaptivePayloadRuntime.hlsl",rp=repo/L"apps/dx11_viewer/src/GpuHairViewer_parts/16_segment_group_adaptive_payload_complete.inl";
    auto h=read(hp),s=read(sp),r=read(rp);if(h.empty()||s.empty()||r.empty())return;
    auto names=matches(s,R"(\bvoid\s+(N01[A-Za-z0-9_]+CS)\s*\()");auto actual=setof(names);
    std::set<std::string> mapped;for(auto& e:entries)mapped.insert(e.first);
    f.check(names.size()==actual.size(),"E_ENTRYPOINT_DUPLICATE","Duplicate shader entry point",pathstr(sp));
    f.check(actual==mapped,"E_ENTRYPOINT_MAP","Entry-point map mismatch",pathstr(sp));
    f.check(setof(matches(r,R"re(load\("(N01[A-Za-z0-9_]+CS)")re"))==actual,"E_ENTRYPOINT_LOAD","Runtime shader-load mismatch",pathstr(rp));
    for(unsigned mode=0;mode<14;++mode){
        auto m=std::to_string(mode),start="#if N01_BINDING_MODE == "+m+"\n",end="\n#endif // mode "+m;auto a=s.find(start),b=a==std::string::npos?a:s.find(end,a+start.size());
        if(a==std::string::npos||b==std::string::npos){f.add("E_BINDING_MODE","Missing mode "+m,pathstr(sp));continue;}
        auto body=s.substr(a+start.size(),b-a-start.size());
        auto u=matches(body,R"(register\(u(\d+)\))"),t=matches(body,R"(register\(t(\d+)\))");
        f.check(setof(u).size()==u.size(),"E_UAV_REGISTER_DUPLICATE","Duplicate UAV in mode "+m,pathstr(sp));
        f.check(setof(t).size()==t.size(),"E_SRV_REGISTER_DUPLICATE","Duplicate SRV in mode "+m,pathstr(sp));
        for(auto& v:u)f.check(std::stoul(v)<=7,"E_D3D11_UAV_LIMIT","UAV limit in mode "+m,pathstr(sp));
    }
    auto cpp=matches(h,R"(struct\s+alignas\(16\)\s+RuntimeConstants\s*\{([\s\S]*?)\n\s*\};)");
    auto hlsl=matches(s,R"(cbuffer\s+Novelty01Constants\s*:\s*register\(b0\)\s*\{([\s\S]*?)\n\};)");
    if(cpp.size()!=1||hlsl.size()!=1)f.add("E_CONSTANT_BUFFER_DECLARATION","Missing C++/HLSL constants");
    else{
        auto a=matches(cpp[0],R"((?:uint32_t|float)\s+([A-Za-z_][A-Za-z0-9_]*)(?:\[[^\]]+\])?(?:\[[^\]]+\])?\s*(?:=[^;\n]*)?;)");
        auto b=matches(hlsl[0],R"((?:uint|float|float2|float3|float4|uint4)\s+(g[A-Za-z_][A-Za-z0-9_]*)(?:\[[^\]]+\])?\s*;)");
        for(auto& v:b){v.erase(0,1);v[0]=static_cast<char>(std::tolower(static_cast<unsigned char>(v[0])));}
        f.check(a==b,"E_CONSTANT_BUFFER_LAYOUT","C++/HLSL field order differs",pathstr(sp));
    }
    auto en=matches(h,R"(enum\s+CounterIndex\s*:\s*uint32_t\s*\{([\s\S]*?)\n\s*\};)");
    if(en.size()!=1)f.add("E_COUNTER_ENUM","CounterIndex missing",pathstr(hp));
    else{auto v=matches(en[0],R"((Counter_[A-Za-z0-9_]+)\s*=\s*([0-9]+)u)",2);bool ok=v.size()==64;for(unsigned i=0;i<v.size();++i)ok=ok&&v[i]==std::to_string(i);f.check(ok,"E_COUNTER_LAYOUT","CounterIndex must be 0..63",pathstr(hp));}
    for(auto& v:matches(s,R"(\b(Feature_[A-Za-z0-9_]+)\b)"))f.check(has(h,v),"E_FEATURE_CONTRACT","Undeclared feature: "+v,pathstr(sp));
    auto rs=read(repo/L"apps/dx11_viewer/shaders/HairNovelty01RenderDirtyCache.hlsl"),rc=read(repo/L"apps/dx11_viewer/src/GpuHairViewer_parts/18_novelty01_render_dirty_range_consumer.inl");
    f.check(setof(matches(rs,R"(\bvoid\s+(N01[A-Za-z0-9_]+CS)\s*\()"))==setof(render),"E_RENDER_CACHE_ENTRYPOINT_MAP","Render cache entry point mismatch");
    f.markers(rs,{"[numthreads(256, 1, 1)]","SV_DispatchThreadID","linearPointIndex / gParticlesPerStrand","gFollowerCount * gParticlesPerStrand"},"E_RENDER_CACHE_FLATTENED_DISPATCH");
    f.markers(rc,{"followerPointCount64","N01DispatchGroups(followerPointCount, 256u)","D3D11_CS_DISPATCH_MAX_THREAD_GROUPS_PER_DIMENSION","followerDispatchGroups"},"E_RENDER_CACHE_DISPATCH_GUARD");
    for(auto k:{"m_context->Dispatch(\n            m_asset.followerStrandCount","const uint followerIndex = groupId.x;"})f.check(!has(rc,k)&&!has(rs,k),"E_RENDER_CACHE_96000_GROUP_DISPATCH","Forbidden dispatch");
}
}
Json nativePreflight(const fs::path& input,bool requireFxc,bool requireClean,const fs::path& telemetry){
    auto repo=fs::canonical(input);Findings f;
    auto scratch=fs::temp_directory_path()/(L"HairPreflight_"+std::to_wstring(GetCurrentProcessId())+L"_"+std::to_wstring(GetTickCount64()));
    if(!fs::create_directory(scratch))throw std::runtime_error("Preflight scratch exists");
    auto git=search(L"git.exe");unsigned calls=0;
    auto invoke=[&](const fs::path& exe,std::vector<std::wstring> a){
        auto dir=scratch/std::to_wstring(++calls);
        auto r=runProcess({fs::canonical(exe),repo,dir,std::move(a),300000});
        return std::make_pair(r.exitCode,trim(readFile(dir/L"stdout.log")+" "+readFile(dir/L"stderr.log")));
    };
    Json identity=Json::record({{"available",Json::boolean(false)},{"branch",Json::string("")},{"head",Json::string("")},{"mergeBase",Json::string("")},{"mainRef",Json::string("")},{"worktreeDirty",Json::boolean(false)},{"sourceBaselineCommit",Json::string(baseline)},{"sourceBaselineIsAncestor",Json::boolean(false)}});
    if(git.empty())f.add("E_GIT_REPOSITORY","Git missing");
    else{
        auto g=[&](std::vector<std::wstring> a){return invoke(git,std::move(a));};
        auto inside=g({L"rev-parse",L"--is-inside-work-tree"});
        if(inside.first!=0||inside.second!="true")f.add("E_GIT_REPOSITORY","Not a Git worktree");
        else{
            identity.object["available"]=Json::boolean(true);
            auto branch=g({L"branch",L"--show-current"}).second,head=g({L"rev-parse",L"HEAD"}).second;
            if(branch.empty())branch=utf8(env(L"GITHUB_HEAD_REF").wstring());if(branch.empty())branch=utf8(env(L"GITHUB_REF_NAME").wstring());
            identity.object["branch"]=Json::string(branch);identity.object["head"]=Json::string(head);
            f.check(hex(head,40),"E_GIT_HEAD","Invalid HEAD");
            f.check(branch=="main"||branch=="Novelty01"||branch=="thesis-final-qualification-20261205"||branch=="cpp-experiment-migration"||branch.rfind("integration/novelty01-safe",0)==0,"E_GIT_BRANCH","Unexpected branch "+branch);
            auto anc=g({L"merge-base",L"--is-ancestor",wide(baseline),L"HEAD"}).first==0;identity.object["sourceBaselineIsAncestor"]=Json::boolean(anc);f.check(anc,"E_GIT_SOURCE_BASELINE","Required baseline not ancestor");
            for(auto candidate:{L"origin/main",L"main"}){auto m=g({L"merge-base",L"HEAD",candidate});if(m.first==0&&hex(m.second,40)){identity.object["mainRef"]=Json::string(utf8(candidate));identity.object["mergeBase"]=Json::string(m.second);break;}}
            auto status=g({L"status",L"--porcelain",L"--untracked-files=all"});bool dirty=status.first!=0||!status.second.empty();identity.object["worktreeDirty"]=Json::boolean(dirty);if(dirty)f.add(requireClean?"E_GIT_DIRTY":"W_GIT_DIRTY","Dirty worktree",pathstr(repo),!requireClean);
        }
    }
    std::string all;
    for(auto& p:required){
        auto path=repo/wide(p);if(!fs::is_regular_file(path)){f.add("E_REQUIRED_FILE","Required file missing",p);continue;}
        if(p=="tools/final_stage/native/NativePreflight.cpp"||p=="tools/final_stage/native/NoveltySourceContracts.cpp"||p=="tools/final_stage/native/AssetBinding.cpp")continue; // checker contains its own forbidden tokens
        auto text=read(path);if(p.rfind("tests/",0)!=0)all+="\n"+text;
        auto ext=path.extension().wstring();if(ext==L".h"||ext==L".hpp"||ext==L".cpp"||ext==L".inl"||ext==L".hlsl"){
            for(auto ab:{std::pair<char,char>{'{','}'},{'(',')'},{'[',']'}})f.check(std::count(text.begin(),text.end(),ab.first)==std::count(text.begin(),text.end(),ab.second),"E_DELIMITER_BALANCE","Unbalanced delimiters",p);
        }
        for(auto re:{R"(\bTODO\b)",R"(\bFIXME\b)",R"(not\s+implemented)",R"re(throw\s+std::logic_error\s*\(\s*".*not)re"})f.check(!std::regex_search(text,std::regex(re,std::regex::icase)),"E_PLACEHOLDER","Placeholder matched",p);
    }
    layout(repo,f);
    for(auto& kv:checklist){
        if(kv.first=="formal_asset_binding"){
            f.markers(read(repo/L"tools/final_stage/native/AssetBinding.cpp"),kv.second,"E_CHECKLIST_FORMAL_ASSET_BINDING","tools/final_stage/native/AssetBinding.cpp");
        }else if(kv.first=="gtx1660"){
            try{
                auto profiles=parseJson(readFile(repo/L"benchmarks/novelty01/hardware_profiles.json"));
                const auto& low=profiles.object.at("profiles").object.at("low_gtx1660_reference");
                const auto& actual=profiles.object.at("profiles").object.at("measurement_rtx4070ti_super");
                const auto& limit=low.object.at("executionContract").object.at("maximumDxgiLocalUsageMiB");
                const auto& model=profiles.object.at("projectionModels").object.at("rtx4070ti_super_to_gtx1660_conservative_v1");
                const auto p="benchmarks/novelty01/hardware_profiles.json";
                f.check(low.object.at("role").scalar=="theoretical_low_end_target_until_measured","E_CHECKLIST_GTX1660","Incorrect theoretical target role",p);
                f.check(low.object.at("target").object.at("gpuNameRegex").scalar.find("GTX 1660")!=std::string::npos,"E_CHECKLIST_GTX1660","Incorrect target GPU",p);
                // JSON numbers 6144 and 6144.0 represent the same budget.
                double budget=0;std::size_t consumed=0;
                if(limit.kind==Json::Kind::Number)budget=std::stod(limit.scalar,&consumed);
                f.check(limit.kind==Json::Kind::Number&&consumed==limit.scalar.size()&&budget==6144.0,"E_CHECKLIST_GTX1660","Incorrect 6 GiB target budget",p);
                f.check(actual.object.at("role").scalar=="actual_measurement_source","E_CHECKLIST_GTX1660","Incorrect actual source role",p);
                f.check(model.object.at("sourceProfile").scalar=="measurement_rtx4070ti_super"&&model.object.at("targetProfile").scalar=="low_gtx1660_reference"&&model.object.at("status").scalar=="theoretical_projection_only"&&model.object.at("formalEvidence").kind==Json::Kind::Bool&&model.object.at("formalEvidence").scalar=="false"&&model.object.at("mustValidateOnTargetHardware").scalar=="true","E_CHECKLIST_GTX1660","Projection must remain nonformal until measured",p);
            }catch(const std::exception& ex){f.add("E_CHECKLIST_GTX1660",ex.what(),"benchmarks/novelty01/hardware_profiles.json");}
        }else f.markers(all,kv.second,"E_CHECKLIST_"+upper(kv.first));
    }
    f.markers(read(repo/L"apps/dx11_viewer/src/GpuHairViewer.cpp"),{"ExecuteExperimentSimulationTickLegacy","ExecuteNovelty01ExperimentTick","16_segment_group_adaptive_payload_complete.inl","17_novelty01_formal_evidence.inl","18_novelty01_render_dirty_range_consumer.inl","02a_required_runtime_foundation.inl"},"E_VIEWER_ROUTE");
    shaderContract(repo,f);
    auto runner=read(repo/L"tools/final_stage/native/RuntimeCase.cpp"),binding=read(repo/L"tools/final_stage/native/AssetBinding.cpp");
    f.markers(runner,{"checkedAssetBinding(manifest","verifyMember(asset,manifest","captureNativeCase","runNativeFormalMatrix"},"E_FORMAL_RUNNER_ASSET_BINDING");
    f.markers(binding,{"HAIRGPU_FORMAL_ASSET_PATH","HAIRGPU_FORMAL_ASSET_SHA256","HAIRGPU_FORMAL_TOPOLOGY_SHA256","HAIRGPU_GENERATOR_SETTINGS_SHA256","sha256File(path)==hash"},"E_FORMAL_RUNNER_ASSET_BINDING");
    // Header is compiled into this native executable. Rebuild is mandatory at callers.
    auto fxc=findFxc();unsigned compiled=0;std::vector<Json> compileResults;
    if(fxc.empty())f.add(requireFxc?"E_FXC_UNAVAILABLE":"W_FXC_UNAVAILABLE","FXC unavailable",{},!requireFxc);
    else{
        auto compile=[&](const std::string& name,const fs::path& shader,int mode){
            auto out=scratch/(wide(name)+L".cso");std::vector<std::wstring> args={L"/nologo",L"/T",L"cs_5_0",L"/E",wide(name)};
            if(mode>=0){args.push_back(L"/D");args.push_back(L"N01_BINDING_MODE="+std::to_wstring(mode));}
            args.insert(args.end(),{L"/Fo",out.wstring(),shader.wstring()});
            auto r=invoke(fxc,std::move(args));bool ok=r.first==0&&fs::is_regular_file(out)&&fs::file_size(out)>0;
            if(ok)++compiled;else f.add(mode>=0?"E_HLSL_COMPILE":"E_RENDER_CACHE_HLSL_COMPILE",name+" failed: "+r.second,pathstr(shader));
            compileResults.push_back(Json::record({{"entry",Json::string(name)},{"passed",Json::boolean(ok)},{"exitCode",Json::number(r.first)},{"output",Json::string(r.second)}}));
        };
        for(auto& e:entries)compile(e.first,repo/L"apps/dx11_viewer/shaders/HairSegmentGroupAdaptivePayloadRuntime.hlsl",e.second);
        for(auto& e:render)compile(e,repo/L"apps/dx11_viewer/shaders/HairNovelty01RenderDirtyCache.hlsl",-1);
    }
    if(!telemetry.empty())csv(telemetry,f);
    auto result=Json::record({{"schema",Json::string("novelty01-preflight-v5")},{"sourceBaselineCommit",Json::string(baseline)},{"baseCommit",identity.object.at("mergeBase")},{"noveltySourceCommit",identity.object.at("head")},{"git",identity},{"root",Json::string(pathstr(repo))},{"passed",Json::boolean(f.errors.empty())},{"checklistCount",Json::number(checklist.size())},{"shaderEntryPointCount",Json::number(entries.size())},{"renderCacheShaderEntryPointCount",Json::number(render.size())},{"formalFollowerRenderDispatchGroups",Json::number(48000)},{"compiledShaderCount",Json::number(compiled)},{"shaderCompilation",Json::list(compileResults)},{"errors",Json::list(f.errors)},{"warnings",Json::list(f.warnings)}});
    fs::remove_all(scratch);return result;
}
void preflightSelfTest(){
    if(entries.size()!=52||render.size()!=3||checklist.size()!=47)throw std::runtime_error("Preflight contract count");
    std::set<std::string> unique;for(auto& e:entries)if(!unique.insert(e.first).second)throw std::runtime_error("Duplicate preflight entry");
    auto dir=fs::temp_directory_path()/(L"HairPreflightTest_"+std::to_wstring(GetCurrentProcessId())+L"_"+std::to_wstring(GetTickCount64()));if(!fs::create_directory(dir))throw std::runtime_error("Preflight test directory");
    try{
        Findings f;csv(dir/L"missing.csv",f);if(f.errors.size()!=1||f.errors[0].object.at("code").scalar!="E_TELEMETRY_MISSING")throw std::runtime_error("Missing CSV accepted");
        writeNewFile(dir/L"empty.csv","frame\n");Findings e;csv(dir/L"empty.csv",e);if(e.errors.size()!=2)throw std::runtime_error("Empty CSV accepted");
        fs::create_directory(dir/L"overlay");Findings l;layout(dir,l);if(l.errors.empty()||l.errors[0].object.at("code").scalar!="E_OBSOLETE_DUPLICATE_TREE")throw std::runtime_error("Obsolete overlay accepted");
    }catch(...){std::error_code e;fs::remove_all(dir,e);throw;}fs::remove_all(dir);
}
}
