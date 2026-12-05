#include "Foundation.h"
#include <algorithm>
#include <iostream>
#include <stdexcept>
#include <set>
namespace experiment {
namespace {
void need(bool ok,const std::string& msg){if(!ok)throw std::runtime_error("Novelty source contract: "+msg);}
std::string load(const fs::path& p){auto s=readFile(p);s.erase(std::remove(s.begin(),s.end(),'\r'),s.end());return s;}
void has(const std::string& s,const std::string& k){need(s.find(k)!=std::string::npos,"Missing "+k);}
void lacks(const std::string& s,const std::string& k){need(s.find(k)==std::string::npos,"Forbidden "+k);}
void all(const std::string& s,std::initializer_list<const char*> ks){for(auto k:ks)has(s,k);}
std::string block(const std::string& s,const std::string& a,const std::string& b){auto p=s.find(a);need(p!=std::string::npos,"Missing block "+a);auto q=s.find(b,p+a.size());need(q!=std::string::npos,"Missing block "+b);return s.substr(p,q-p);}
void ownerRepair(const fs::path& repo){
    auto shader=load(repo/L"apps/dx11_viewer/shaders/HairSegmentGroupAdaptivePayloadRuntime.hlsl");
    auto writer=block(shader,"void N01WritePayloadOwnersCS","void N01RetirePayloadOwnersCS");
    all(writer,{"bool oldOwnerStillClaimsTarget = false;","oldOwnerExtension.payloadIndex == targetPayloadIndex","oldOwnerExtension.payloadGeneration == newOwner.generation","if (oldOwnerStillClaimsTarget &&","N01_COUNTER_DUPLICATE_PAYLOAD_OWNER"});
    lacks(writer,"if (oldSlot.state == 1u &&\n        oldSlot.groupIndex != groupIndex &&\n        gFrameIndex < oldSlot.safeReuseEpoch)");
}
std::string trim(std::string s){auto a=s.find_first_not_of(" \r\n\t");return a==std::string::npos?"":s.substr(a,s.find_last_not_of(" \r\n\t")-a+1);}
}
void noveltySourceContracts(const fs::path& repo){
    const auto src=repo/L"apps/dx11_viewer/src",parts=src/L"GpuHairViewer_parts";
    auto pre=load(repo/L"tools/final_stage/native/NativePreflight.cpp"),cpp=load(src/L"GpuHairViewer.cpp"),header=load(src/L"GpuHairViewer.h"),layout=load(repo/L"include/hairgpu/SegmentGroupAdaptivePayload.h");
    all(pre,{"entries.size()!=52","checklist.size()!=47","render.size()!=3","{\"N01ReduceGuideDirtyRangesCS\",8}","{\"N01BuildRootFramesCS\",13}","N01CopyGuideRenderCacheCS","N01CopyFollowerRenderCacheCS","N01ValidateRenderCacheCS","\"overlay\"","\"replacement\"","tools/final_stage/apply_formal_asset_binding_patch.py","patches/hairgpu_final_run_formal_asset_binding.patch","4f4c6210d7be40a0b5d522789d2684ade86d3de9","merge-base","sourceBaselineIsAncestor","worktreeDirty","E_GIT_DIRTY"});
    all(cpp,{"02a_required_runtime_foundation.inl","16_segment_group_adaptive_payload_complete.inl","17_novelty01_formal_evidence.inl","18_novelty01_render_dirty_range_consumer.inl","#define Render RenderLegacy","#define StepNovelty01SingleFrame StepNovelty01SingleFrameCore","#include \"GpuHairViewer.h\""});lacks(cpp,"#define private");lacks(cpp,"#undef private");
    all(header,{"struct Novelty01RuntimeState;","struct Novelty01RenderCacheState;","void ExecuteNovelty01ExperimentTick(float dt);","void StepNovelty01SingleFrame();","void RenderLegacy();","void ShutdownNovelty01Routed();"});
    all(layout,{"struct alignas(16) SegmentGroupCore","struct alignas(16) CoreExtension","struct alignas(16) StaticCache","struct alignas(16) DynamicPayload","struct alignas(16) PayloadOwner","Feature_OptionalPayload","Feature_FixedGroupIndex","Feature_DelayedPayloadReuse","Feature_FollowerDependency","Feature_RenderDirtyRange","Counter_PayloadOwnerMismatch","Counter_DuplicatePayloadOwner","Counter_InvalidPayloadIndex","Counter_NaN","Counter_Inf","Counter_SafeStop"});
    auto runtime=load(parts/L"16_segment_group_adaptive_payload_complete.inl"),evidence=load(parts/L"17_novelty01_formal_evidence.inl"),consumer=load(parts/L"18_novelty01_render_dirty_range_consumer.inl");
    auto shader=load(repo/L"apps/dx11_viewer/shaders/HairSegmentGroupAdaptivePayloadRuntime.hlsl"),cache=load(repo/L"apps/dx11_viewer/shaders/HairNovelty01RenderDirtyCache.hlsl");
    all(runtime,{"ExperimentMethodId::P_IntegratedSegmentGroup","ExecuteExperimentSimulationTickLegacy(dt);"});has(load(repo/L"tools/final_stage/hairgpu_novelty01_matrix.py"),"baseline_contract.get(\"method\", \"P\")");
    auto contract=parseJson(load(repo/L"docs/experiments/NOVELTY01_FORMAL_CONTRACT.json"));for(auto k:{"B1","B8"})need(contract.object.at("baselines").object.at(k).object.at("method").scalar==k,"Independent baseline method");
    all(evidence,{"StepSimulation(dt);","groundTruthPositions"});has(shader,"N01CompareGroundTruthCS");
    all(consumer,{"runtime->renderDirtyRanges.srv.Get()","cache->renderPositions.uav.Get()","Feature_RenderDirtyRange","CopyResource","RenderLegacy();","N01DispatchGroups(followerPointCount, 256u)","D3D11_CS_DISPATCH_MAX_THREAD_GROUPS_PER_DIMENSION","ConfigureNovelty01FormalTelemetryOutput();","HAIRGPU_N01_TELEMETRY_DIR","HAIRGPU_TELEMETRY_DIR","HAIRGPU_TELEMETRY_RUN_NAME","if (runtime->sameFollowerReference)","CreateStructuredBuffer","CSSetShaderResources","CSSetUnorderedAccessViews","Dispatch("});
    all(cache,{"N01CopyGuideRenderCacheCS","N01CopyFollowerRenderCacheCS","N01RenderDirtyRanges[followerIndex]","SV_DispatchThreadID","linearPointIndex / gParticlesPerStrand"});
    lacks(consumer,"m_context->Dispatch(\n            m_asset.followerStrandCount");lacks(cache,"const uint followerIndex = groupId.x;");
    constexpr unsigned dispatch=(4000u*24u*128u+255u)/256u;static_assert(dispatch==48000&&dispatch<=65535,"Formal dispatch");
    all(shader,{"N01ValidatePayloadOwnersCS","N01WritePayloadOwnersCS","N01RetirePayloadOwnersCS","safeReuseEpoch","N01_COUNTER_PAYLOAD_OVERFLOW","N01_CORE_BASELINE_FALLBACK","N01_COUNTER_DUPLICATE_PAYLOAD_OWNER","N01_COUNTER_INVALID_PAYLOAD_INDEX"});
    auto legacy=load(repo/L"tools/final_stage/hairgpu_final_run.py");
    all(legacy,{"asset_manifest.get(\"_resolvedMembers\", {})","\"HAIRGPU_FORMAL_ASSET_PATH\": formal_asset_path","\"HAIRGPU_FORMAL_ASSET_SHA256\": formal_asset_sha256","\"HAIRGPU_FORMAL_TOPOLOGY_SHA256\": formal_topology_sha256","\"HAIRGPU_GENERATOR_SETTINGS_SHA256\": generator_settings_sha256"});lacks(legacy,"apply_formal_asset_binding_patch");
    for(auto p:{L".github/workflows/windows-build-test.yml",L".github/workflows/novelty01-formal-gate.yml"}){auto w=load(repo/p);all(w,{"actions/checkout@v4","fetch-depth: 0"});for(auto k:{"path.write_text(text","apply_viewer_dedup.py","replacement/","overlay/"})lacks(w,k);}
    for(auto p:{L"overlay",L"replacement",L"tools/apply_novelty01_69_3_complete.py",L"tools/apply_novelty01_69_4_complete.py",L"tools/apply_novelty01_complete.py",L"tools/apply_novelty01_sgapt.py",L"tools/final_stage/apply_formal_asset_binding_patch.py",L"patches/hairgpu_final_run_formal_asset_binding.patch"})need(!fs::exists(repo/p),"Obsolete distribution artifact");
    auto readiness=load(repo/L"tools/final_stage/native/Readiness.cpp");
    for(unsigned n:{35u,36u,37u,38u,47u,48u,49u,58u,59u,60u,62u,63u})has(readiness,"{"+std::to_string(n)+",");
    all(readiness,{"payloadActiveMax","payloadOverflowMax","renderRegeneratedVerticesMax","groundTruthSamplesMax","fullCpuGroupUploadCount","sameFrameReadbackCount","branch.rfind(\"integration/novelty01-safe-\",0)==0"});
    auto launch=load(repo/L"tools/final_stage/Run_Novelty01_Readiness_Smoke.ps1");all(launch,{"--readiness","'600'","'120'","NOVELTY01_READINESS_RESULT.json","--preflight","'required'","--self-test"});lacks(launch,"git push");lacks(launch,"git commit");
    auto update=block(consumer,"void GpuHairViewer::UpdateNovelty01RenderCache()","void GpuHairViewer::ReleaseNovelty01RenderCache()");
    for(auto k:{"D3D11_USAGE_STAGING","D3D11_MAP_READ","ReadBackCurrentParticlePositions","Map(cache->renderPositions"})lacks(update,k);
    lacks(consumer,"ReadBackCurrentParticlePositions");lacks(consumer,"Map(cache->renderPositions");
    auto shutdown=block(consumer,"void GpuHairViewer::ReleaseNovelty01RenderCache()","void GpuHairViewer::StepNovelty01SingleFrame()");
    all(shutdown,{"cache->validation.buffer","runtime->renderValidationFrames > 0u","CopyResource(staging.Get(), cache->validation.buffer.Get())","uint32_t values[4]"});lacks(shutdown,"CopyResource(staging.Get(), cache->renderPositions");
    auto before=block(evidence,"void GpuHairViewer::ExecuteNovelty01PreClassificationValidation()","void GpuHairViewer::ExecuteNovelty01PostCompactionLifecycle()"),after=block(evidence,"void GpuHairViewer::ExecuteNovelty01PostCompactionLifecycle()","void GpuHairViewer::ExecuteNovelty01DirtyRangePropagation()");
    lacks(before,"runtime.counters.srv.Get()");lacks(after,"runtime.counters.srv.Get()");
    auto writer=block(shader,"void N01WritePayloadOwnersCS","void N01RetirePayloadOwnersCS");
    all(writer,{"const uint groupIndex = optionalPayload ? N01LifecycleDynamicList[rank] : rank;","const uint targetPayloadIndex = extension.payloadIndex;","const bool dynamicState","const bool payloadValid","if (rank >= count) return;","if (groupIndex >= gGroupCount)","min(N01LifecycleCounters[N01_COUNTER_DYNAMIC], gGroupCount)"});lacks(writer,"N01LifecycleCountersIn[N01_COUNTER_DYNAMIC]");
    all(after,{"publish ? runtime.dynamicList.srv.Get() : nullptr","bindLifecycle(true);","DispatchIndirect(runtime.indirectArguments.Get(), 0u)"});
    auto remap=block(shader,"void N01RemapPayloadCS","void N01ApplyStaticCS");
    all(remap,{"const uint targetPayloadIndex = groupIndex;","N01OldPayloadOwnersForRemap[targetPayloadIndex]","if (!ownerFree && !ownerReusable && !sameActiveOwner)","N01_COUNTER_DUPLICATE_PAYLOAD_OWNER","N01NewPayloads[targetPayloadIndex] = payload;"});lacks(remap,"? compactedIndex");
    need(remap.find("N01OldPayloadOwnersForRemap[targetPayloadIndex]")<remap.find("N01NewPayloads[targetPayloadIndex] = payload;"),"Owner check must precede payload write");
    auto helper=block(shader,"uint N01DynamicPayloadIndex","bool N01GuideRangeValid");has(helper,"return groupIndex;");lacks(helper,"? compactedIndex");
    auto bind=block(runtime,"const auto bindMode2 =","updateConstants(0u, 0u, 0u);");all(bind,{"ID3D11ShaderResourceView* srvs[12]","runtime.payloadOwners[oldPayloadIndex].srv.Get()","CSSetShaderResources(0u, 12u, srvs)"});
    auto lifecycle=block(shader,"void N01ValidatePayloadOwnersCS","void N01WritePayloadOwnersCS");
    all(lifecycle,{"const bool expectedLifecycleRetirement","core.state == N01_STATE_REPAIR","core.state == N01_STATE_INVALID","extension.lastPayloadRetireFrame = gFrameIndex;","if (!expectedLifecycleRetirement)\n            {\n                N01LifecycleCounter(\n                    N01_COUNTER_DESCRIPTOR_VIOLATION,\n                    1u);\n            }"});
    // The current generation-local path is distinct from the historical owner-fix package.
    all(writer,{"extension.payloadGeneration != gPayloadGeneration","N01_FEATURE_GENERATION_LOCAL_PAYLOAD","N01NewPayloadOwners[targetPayloadIndex] = newOwner;"});
    std::cout<<"novelty01_complete_runtime_source_contracts: PASS\n";
}
void ownerSourceArchive(const fs::path& input,const fs::path& gitInput,const fs::path& output){
    auto repo=fs::canonical(input),git=fs::canonical(gitInput),out=fs::absolute(output);need(!fs::exists(out),"Archive output already exists");ownerRepair(repo);noveltySourceContracts(repo);
    fs::create_directories(out);auto logs=out/L"logs";fs::create_directory(logs);
    auto call=[&](const wchar_t* label,std::vector<std::wstring> args){auto d=logs/label;auto r=runProcess({git,repo,d,std::move(args),600000});need(!r.timedOut&&r.exitCode==0,"Git archive command failed");return readFile(d/L"stdout.log");};
    auto sha=trim(call(L"head",{L"rev-parse",L"HEAD"}));need(sha.size()==40&&sha.find_first_not_of("0123456789abcdef")==std::string::npos,"Invalid HEAD");
    need(trim(call(L"status",{L"status",L"--porcelain",L"--untracked-files=no"})).empty(),"Archive requires committed source");
    auto tree=trim(call(L"tree",{L"rev-parse",L"HEAD^{tree}"}));need(tree.size()==40,"Invalid tree");
    auto archive=out/L"HairSystem_Novelty01_OwnerFixed_FullSource.zip";
    call(L"archive",{L"archive",L"--format=zip",L"--output="+archive.wstring(),wide(sha)});
    need(fs::is_regular_file(archive)&&fs::file_size(archive)>0,"Missing Git archive");
    auto list=call(L"tracked",{L"ls-tree",L"-r",L"--name-only",wide(sha)});need(!list.empty(),"Empty source tree");
    writeNewFile(out/L"tracked_source_paths.txt",list);
    need(trim(call(L"head_after",{L"rev-parse",L"HEAD"}))==sha&&trim(call(L"status_after",{L"status",L"--porcelain",L"--untracked-files=no"})).empty(),"Source changed while archiving");
    auto j=Json::record({{"schema",Json::string("hairsystem-owner-fixed-source-archive-v2")},{"commit",Json::string(sha)},{"tree",Json::string(tree)},{"zip",Json::string(utf8(archive.filename().wstring()))},{"sha256",Json::string(sha256File(archive))},{"sizeBytes",Json::number(fs::file_size(archive))},{"sourceContracts",Json::string("PASS")},{"gpuReadiness",Json::string("NOT_RUN")},{"formalEvidence",Json::boolean(false)}});
    writeNewJson(out/L"HairSystem_Novelty01_OwnerFixed_FullSource.manifest.json",j);
}
}
