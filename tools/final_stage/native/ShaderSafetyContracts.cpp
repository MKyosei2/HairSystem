#include "Foundation.h"
#include <iostream>
#include <regex>
#include <stdexcept>
namespace experiment {
namespace {
void require(bool b,const std::string& s){if(!b)throw std::runtime_error("Shader safety: "+s);}
std::string read(const fs::path& p){auto s=readFile(p);std::string r;for(std::size_t i=0;i<s.size();++i)if(s[i]!='\r'||i+1==s.size()||s[i+1]!='\n')r+=s[i];return r;}
std::size_t at(const std::string& s,const std::string& token,std::size_t start=0){auto p=s.find(token,start);require(p!=std::string::npos,"missing "+token);return p;}
void has(const std::string& s,const std::string& t){at(s,t);}
void lacks(const std::string& s,const std::string& t){require(s.find(t)==std::string::npos,"unexpected "+t);}
void all(const std::string& s,std::initializer_list<const char*> ts){for(auto t:ts)has(s,t);}
void none(const std::string& s,std::initializer_list<const char*> ts){for(auto t:ts)lacks(s,t);}
std::size_t count(const std::string& s,const std::string& t){std::size_t n=0,p=0;while((p=s.find(t,p))!=std::string::npos){++n;p+=t.size();}return n;}
std::string between(const std::string& s,const std::string& a,const std::string& b){auto p=at(s,a)+a.size();return s.substr(p,at(s,b,p)-p);}
std::string after(const std::string& s,const std::string& a){return s.substr(at(s,a)+a.size());}
std::string before(const std::string& s,const std::string& b){return s.substr(0,at(s,b));}
}
void shaderSafetyContracts(const fs::path& repo){
    auto src=repo/L"apps/dx11_viewer/src",parts=src/L"GpuHairViewer_parts";
    auto shader=read(repo/L"apps/dx11_viewer/shaders/HairSegmentGroupAdaptivePayloadRuntime.hlsl"),host=read(parts/L"16_segment_group_adaptive_payload_complete.inl"),life=read(parts/L"17_novelty01_formal_evidence.inl");
    auto section=[&](const std::string& a,const std::string& b){return between(shader,"void "+a+"(","void "+b+"(");};
    auto classify=section("N01DescribeClassifyCS","N01FinalizeBlocksCS");
    auto cache=between(classify,"const bool shortcutEligible =","uint4 cachedFlags");
    for(auto field:{"rootTransformVersion","topologyVersion","forceVersion","colliderVersion","editVersion","dependencyVersion"})has(cache,std::string("extension.")+field);
    all(cache,{"cache.valid != 0u","cache.sourceFrame <= gFrameIndex","gFrameIndex - cache.sourceFrame <= gDescriptorMaximumAge","extension.lastValidatedFrame <= gFrameIndex","N01Finite3(cache.rootLocalEnd)","N01Finite3(cache.previousRootLocalEnd)","cachedCertificateCurrent)","(gRuntimeFlags & (1u << 7u)) == 0u"});has(classify,"N01Finite3(previousStart)");
    for(auto kv:std::vector<std::pair<std::string,unsigned>>{{"remapPayloadCS",0},{"applyStaticCS",12},{"repairCS",24},{"velocityRecoveryCS",0},{"shadowValidateCS",12}})has(host,"dispatchCompacted(runtime."+kv.first+".Get(), "+std::to_string(kv.second)+"u)");
    all(host,{"dispatch(shader, runtime.groupCount, 64u)","ExecuteNovelty01BuildGuideDirtyRanges();"});require(count(host,"ExecuteNovelty01DirtyRangePropagation();")==1,"dirty propagation count");
    auto guide=between(life,"void GpuHairViewer::ExecuteNovelty01BuildGuideDirtyRanges(","void GpuHairViewer::ExecuteNovelty01DirtyRangePropagation()");has(guide,"buildGuideDirtyRangesCS");lacks(guide,"propagateFollowerRenderRangesCS");
    all(host,{"const bool needDebugLists = !IsExperimentModeEnabled()","slot.debugListsIssued = needDebugLists","if (slot.debugListsIssued)","get(hairgpu::novelty01::Counter_DirtyFollowers)","if (formalResult != S_OK)"});lacks(host,"runtime.activeFollowers");
    has(section("N01BuildBlocksCS","N01InvalidateBlocksCS"),"N01InvalidateBlock(block)");lacks(host,"dispatch(runtime.invalidateBlocksCS.Get()");
    auto reduce=section("N01ReduceGuideDirtyRangesCS","N01PropagateFollowerRenderRangesCS");all(reduce,{"GroupMemoryBarrierWithGroupSync()","N01GuideGroupChanged(core)","N01GuideRangesOut[guide] = range","gPassKind == 1u"});has(host,"strand.pointCount == particlesPerStrand");
    auto owner=section("N01WritePayloadOwnersCS","N01RetirePayloadOwnersCS");all(owner,{"N01LifecycleDynamicList[rank]","min(N01LifecycleCounters[N01_COUNTER_DYNAMIC], gGroupCount)"});all(host,{"runtime->formalGroundTruthEnabled || runtime->sameFollowerReference","writeBuffer(\"guideRootFrames\""});has(classify,"sqrt(max((1.0f - directionCosine) * 0.5f, 0.0f))");
    all(after(shader,"void N01BuildRootFramesCS("),{"N01BuildFrame(a, b, c","guide * 8u + previous * 4u"});require(count(host,"BuildNovelty01RootFrames();")==2,"root frame calls");has(host,"runtime.guideRootFrames.srv.Get()");
    auto scan=section("N01ScanBlocksCS","N01ScatterListsCS");all(scan,{"N01ScanValues[lane] - subtotal","if (lane != 255u) return","GroupMemoryBarrierWithGroupSync()"});
    has(between(classify,"const bool cacheValid =","const bool stablePreconditions"),"gFrameIndex - cache.sourceFrame <= gDescriptorMaximumAge");
    auto update=section("N01UpdateCacheCS","N01ShadowValidateCS");has(after(update,"cache.previousRootLocalEnd ="),"cache.topologyVersion = gTopologyVersion");all(update,{"cache.valid = N01Finite3(cache.rootLocalEnd)","core.flags &= ~N01_CORE_CACHE_VALID"});
    all(section("N01ShadowValidateCS","N01ClearDynamicGuideLambdasCS"),{"!(shadowErrorMm <= gShadowErrorThresholdMm)","!N01Finite3(predicted)"});
    has(between(shader,"bool N01GuideGroupChanged(","void N01BuildGuideDirtyRangesCS("),"(core.flags & N01_CORE_BASELINE_FALLBACK) != 0u");
    std::regex indices(R"(const uint groupIndex = N01(?:Dynamic|Static|Repair)ListIn\[compactedIndex\];)");for(std::sregex_iterator i(shader.begin(),shader.end(),indices),e;i!=e;++i)has(shader.substr(i->position()+i->length(),100),"if (groupIndex >= gGroupCount)");
    all(shader,{"core.childGroupIndex >= gGroupCount","index >= min(count, gSdfValueCount)"});
    all(between(update,"const float boundaryDriftMm","if (core.state == N01_STATE_INVALID)"),{"boundaryDriftMm <= gStaticPositionThresholdMm","cache.valid = 0u","core.dirtyFlags |= N01_DIRTY_WATCHDOG"});
    has(section("N01ApplyTransitionsFinalFlagsCS","N01ScanLocalCS"),"if (N01FeatureEnabled(N01_FEATURE_OPTIONAL_PAYLOAD))");
    has(section("N01RepairCS","N01UpdateCacheCS"),"(core.localGroupIndex & 1u) != (gSolverPhase & 1u)");all(host,{"repairPhase < 2u","updateConstants(0u, 0u, repairPhase)"});
    auto guard=between(host,"        ExecuteNovelty01PostCompactionLifecycle();","const auto bindMode4");all(guard,{"Counter_Fallback","Counter_PayloadOverflow","Counter_DuplicatePayloadOwner","Counter_PayloadOwnerMismatch","Counter_PayloadVersionMismatch","Counter_InvalidPayloadIndex","Counter_DispatchMismatch","StepFullDynamic(dt)","return;","runtime.capacityGuardMs =","runtime.preSolveDynamicCount > runtime.payloadCapacity","Counter_Invalid","runtime.strictCapacityAdmission && runtime.faultKind == 0u"});
    require(count(host,"Map(runtime.capacityGuardStaging.Get()")==1,"capacity guard mapping");auto remap=section("N01RemapPayloadCS","N01ApplyStaticCS");has(remap,"min(dynamicCount, gGroupCount)");
    auto migration=between(shader,"void N01MigrateCoreBuffersCS(","#endif // mode 10");lacks(migration,"N01ArgumentCounters[");all(migration,{"N01ArgumentCountersOut[N01_COUNTER_DYNAMIC]","groupIndex < gGroupCount"});
    auto apply=section("N01ApplyStaticCS","N01RepairCS");lacks(apply,"extension.rootTransformVersion != gRootTransformVersion");has(apply,"core.dirtyFlags = 0u");
    lacks(classify,"N01CounterAdd(N01_COUNTER_CANDIDATE_");has(scan,"N01Counters[N01_COUNTER_CANDIDATE_DYNAMIC] = running.x");has(owner,"if (retainedOwner || oldSlot.state == 3u");
    auto retire=between(shader,"void N01RetirePayloadOwnersCS(","#endif // mode 7");has(retire,"extension.payloadGeneration == gPayloadGeneration");lacks(retire,"extension.payloadGeneration == owner.generation");
    all(host,{"return UsesDensePayloadStorage() ? generation : 0u;","runtime.UsesDensePayloadStorage() ? runtime.payloads[oldPayloadIndex].srv.Get() : nullptr","runtime.PayloadStorageIndex(newPayloadIndex)","runtime.PayloadStorageIndex(nextPayloadIndex)"});
    auto fixed=after(remap,"const uint targetPayloadIndex = groupIndex;");lacks(fixed,"N01OldPayloads[");all(fixed,{"if (!oldPayloadValid)","N01NewPayloads[targetPayloadIndex] = payload","extension.payloadGeneration = gPayloadGeneration"});
    all(before(remap,"const uint targetPayloadIndex = groupIndex;"),{"N01OldPayloads[extension.payloadIndex]","N01NewPayloads[compactedIndex]"});
    require(count(host,"runtime.zeroPayloadOwners.data(), 0u, 0u")>=2,"owner reset count");has(host,"constants.payloadGeneration = nextPayloadIndex");all(remap,{"extension.payloadIndex == targetPayloadIndex","sameActiveOwner;"});lacks(retire,"N01LifecycleExtensionsOut[owner.groupIndex] = extension");has(retire,"!N01FeatureEnabled(N01_FEATURE_OPTIONAL_PAYLOAD)");
    all(update,{"N01FeatureEnabled(N01_FEATURE_WATCHDOG)","N01CounterAdd(N01_COUNTER_WATCHDOG, gGroupCount)","lengthError > gLengthErrorThresholdRatio * 2.0f","extension.minimumResidenceEndFrame = gFrameIndex + gMinimumResidenceFrames"});lacks(host,"dispatch(runtime.watchdogCS.Get()");
    auto shared=between(shader,"void N01ResolveSharedPointsCS(","#endif // mode 6");all(shared,{"core.endPointIndex != endpoint","endpoint >= min(positionsCount, previousCount)","winner.targetPointIndex == core.endPointIndex"});
    all(host,{"if (!runtime.UsesOwnedEndpointResolve())","static_cast<uint64_t>(strand.pointOffset)","contiguousGuideGroups && faultKind == 0u"});
    auto follower=section("N01PropagateFollowerRenderRangesCS","N01FinalizeGuideDirtyRangeCountersCS");all(follower,{"followerRange.guardBand = 2u","candidate.dependencyVersion != gDependencyVersion","candidate.segmentBegin > candidate.segmentEnd"});all(between(follower,"if (!dependencyValid || allUpdateReference || rangeRequiresFallback)","else"),{"followerRange.segmentBegin = 0u","activeFlag.x = 1u"});
    auto compare=section("N01CompareGroundTruthCS","N01VerifyInvariantsCS");
    require(at(compare,"core.startPointIndex >= pointLimit")<at(compare,"N01ProposalPositions[core.startPointIndex]"),"point guard order");require(at(compare,"!N01Finite3(truthStart)")<at(compare,"const float positionErrorMm"),"finite check order");all(compare,{"metric.squaredPositionErrorMm2 = -1.0f","metric.followerPositionErrorMm = -1.0f"});
    all(between(host,"metric.squaredPositionErrorMm2 < 0.0f","++runtime.formalAggregate.sampleCount"),{"metric.maximumPositionErrorMm < 0.0f","metric.segmentLengthErrorRatio","metric.boundaryErrorMm","++runtime.groundTruthInvalidSamples","runtime.groundTruthInvalidFollowerSamples +=","continue;"});
    std::cout<<"novelty01_ss_correctness: PASS\n";
    auto cpp=read(src/L"GpuHairViewer.cpp"),runner=read(repo/L"tools/final_stage/Run_Thesis_B0_P_Formal.ps1");
    auto wrapper=between(cpp,"void GpuHairViewer::ExecuteNovelty01ExperimentTick(float dt)","#define ShutdownNovelty01Routed ShutdownNovelty01RoutedCore");
    all(cpp,{"HAIRGPU_N01_PERFORMANCE_QUERY_GATED_READBACK_V2","HAIRGPU_N01_PERFORMANCE_SERIALIZED_RING_V3","HairGpuN01PerformanceCounterReadbackSlot","HairGpuN01PerformanceCounterReadbackState","HairGpuN01PerformanceCounterReadbacks","HairGpuReleaseN01PerformanceCounterReadbacks","ComPtr<ID3D11Query> completionQuery;","D3D11_QUERY_EVENT","m_context->Flush();","runtime->latestCountersValid = true;","runtime->latestCounterSourceFrame = slot.sourceFrame;"});
    auto controller=between(cpp,"// HAIRGPU_N01_PERFORMANCE_QUERY_GATED_READBACK_V2","// HAIRGPU_FORMAL_DIAGNOSTIC_CHECKPOINT_V1");has(controller,"std::array<HairGpuN01PerformanceCounterReadbackSlot, 1u> slots");lacks(controller,"std::array<HairGpuN01PerformanceCounterReadbackSlot, 16u>");
    all(wrapper,{"if (runtime->formalGroundTruthEnabled)","1502u","runtime->featureMask &=\n            ~hairgpu::novelty01::Feature_GroundTruth;","runtime->formalGroundTruthValidThisFrame = false;"});
    for(auto t:{"for (auto& legacySlot : runtime->readbacks)","legacySlot.issued = true;","legacySlot.ageFrames = 0u;","legacySlot.formalMetricsIssued = false;"})require(count(wrapper,t)>=2,"legacy slot pinning");
    none(between(wrapper,"HairGpuN01PerformanceCounterReadbackState& state =","const uint32_t savedDesignScenarioIndex"),{"slot.dynamicList","slot.repairList","runtime->dynamicList.buffer.Get()","runtime->repairList.buffer.Get()"});
    auto feedback=wrapper.substr(at(wrapper,"const bool feedbackFrame"));has(feedback,"const bool feedbackFrame = ((m_globalFrameIndex + 1u) % 2u) == 0u;");
    auto copy=at(feedback,"m_context->CopyResource("),end=at(feedback,"m_context->End(slot.completionQuery.Get());"),flush=at(feedback,"m_context->Flush();",end),get=at(feedback,"m_context->GetData(",flush),map=at(feedback,"m_context->Map(",get),unmap=at(feedback,"m_context->Unmap(slot.counters.Get(), 0u);",map),resolved=at(feedback,"slot.issued = false;",unmap);
    require(copy<end&&end<flush&&flush<get&&get<map&&map<unmap&&unmap<resolved,"readback execution order");all(feedback,{"15000u","1513u"});
    all(wrapper,{"D3D11_MAP_READ,\n                0u,","N01EnvironmentEnabled(L\"HAIRGPU_N01_ASYNC_COUNTER_FEEDBACK\", false)","asyncCounterFeedback ? D3D11_MAP_FLAG_DO_NOT_WAIT : 0u","if (asyncCounterFeedback && mapResult == DXGI_ERROR_WAS_STILL_DRAWING &&","GetTickCount64() - slot.submittedTick < 15000u","slot.issuedSourceBuffer.Get() != runtime->counters.buffer.Get()","if (asyncCounterFeedback) return;","slot.issuedSourceBuffer = runtime->counters.buffer;","slot.submittedTick = GetTickCount64();","L\"p_performance_serial_readback_submitted\"","L\"p_performance_serial_readback_resolved\""});require(count(wrapper,"D3D11_MAP_FLAG_DO_NOT_WAIT")==1,"async map count");
    auto macro=between(cpp,"#define DrainGpuTimingAndCounterReadbacks()","#define Shutdown ShutdownNovelty01Routed");all(macro,{"QueueCounterReadback(m_globalFrameIndex);","const bool hairGpuFormalPPerformance","!hairGpuFormalPPerformance","ExperimentMethodId::P_IntegratedSegmentGroup","HairGpuWaitForGpuIdleAfterMeasurement","m_context->ClearState();","HairGpuReleaseN01PerformanceCounterReadbacks(this);"});
    none(wrapper,{"activeFollowers.assign","activeGuides.clear"});all(wrapper,{"runtime->latestCounters.values.data()","hairgpu::novelty01::kCounterCount","Counter_DirtyFollowers","runtime->counters.buffer.Get()"});
    all(cpp,{"HAIRGPU_FORMAL_METHOD_LABEL_V1","PRE-NOVELTY BASELINE [B0]","POST-NOVELTY [P / SG-APT]","HAIRGPU_N01_PERFORMANCE_POST_MEASUREMENT_DRAIN_V3","HairGpuDrainAndReleaseN01PerformanceCounterReadbacksAfterGpuIdle"});
    auto release=at(macro,"HairGpuDrainAndReleaseN01PerformanceCounterReadbacksAfterGpuIdle");require(release<at(macro,"DrainGpuTimingAndCounterReadbacks();",release),"terminal drain order");has(macro,"1510u");
    all(cpp,{"HAIRGPU_FORMAL_DIAGNOSTIC_CHECKPOINT_V1","HAIRGPU_FORMAL_DIAGNOSTIC_CHECKPOINT_FILE","L\"p_performance_before_tick\"","L\"p_performance_after_legacy_tick\"","L\"p_performance_serial_readback_submitted\"","L\"p_performance_serial_readback_resolved\"","L\"post_measurement_before_terminal_drain\"","L\"post_measurement_after_gpu_idle\"","L\"post_measurement_before_legacy_drain\"","L\"post_measurement_after_legacy_drain\"","HAIRGPU_FORMAL_SAMPLE_PREALLOC_V1"});
    all(before(wrapper,"ExecuteNovelty01ExperimentTickLegacy(dt);"),{"m_simulationTickIndex == 0u","m_performanceSamples.clear();","m_performanceSamples.reserve(","m_experimentCase.measurementFrames"});
    all(cpp,{"HAIRGPU_FORMAL_SOAK_SAMPLE_RETENTION_V1","HairGpuPerformanceSampleHistoryView","HairGpuFormalPerformanceSampleHistory","m_formalExperiment","std::min<size_t>(m_container.size(), 12000u)"});has(between(cpp,"#define m_performanceSamples","#undef m_performanceSamples"),"IsExperimentModeEnabled()");
    all(runner,{"Invoke-PreFormalQualificationSuite","Profile \"performance\"","Scenarios \"S01\"","Scenarios \"S01,S07,S13,S16,S17,S18\"","Profile \"determinism\"","Profile \"formal\"","Scenarios \"S13\"","PRE-FORMAL QUALIFICATION (NOT THESIS EVIDENCE)"});
    auto qual=at(runner,"Invoke-PreFormalQualificationSuite -Session $session");require(qual<at(runner,"Add-CompletedStage -Session $session -Name \"Asset\"",qual),"qualification ordering");
    all(runner,{"Assert-MatrixSummaryContract","Assert-FormalEvidenceReadyForReport","Pre-Report evidence gate: PASS (100 total / 50 B0 / 50 P)","Assert-FreeDiskSpace"});
    all(cpp,{"1502u","1504u","1505u","1506u","1507u","1508u","1509u","1510u","1511u","1512u","1513u"});
    // Formal execution must not edit host power or WER settings.
    none(runner,{"Enable-HairSystemCrashDumpCapture","Restore-HairSystemCrashDumpCapture","New-ItemProperty","Remove-ItemProperty","/S SCHEME_MIN"});
    all(runner,{"Assert-FormalHighPerformancePowerScheme","prepareBuildLogSha256","single-image-v1","-ExpectedSha256 $preparedNative.sha256"});
    auto project=read(repo/L"HairSystem.vcxproj");
    all(project,{"HAIRGPU_EMBEDDED_EXPERIMENT","HAIRGPU_FORMAL_SINGLE_IMAGE","HairSystemExperimentSources.props"});
    none(project,{"<ProjectReference Include=\"HairSystemExperiment.vcxproj\""});
    std::cout<<"novelty01_performance_readback_stability: PASS\n";
}
}
