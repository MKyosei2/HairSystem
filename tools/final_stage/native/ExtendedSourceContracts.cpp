#include "Foundation.h"
#include <algorithm>
#include <iostream>
#include <stdexcept>
#include <initializer_list>
namespace experiment {
namespace {
void need(bool b,const std::string& m){if(!b)throw std::runtime_error("Extended source contract: "+m);}
void has(const std::string& s,const std::string& t){need(s.find(t)!=std::string::npos,"missing "+t);}
void lacks(const std::string& s,const std::string& t){need(s.find(t)==std::string::npos,"forbidden "+t);}
void all(const std::string& s,std::initializer_list<const char*> list){for(auto t:list)has(s,t);}
void none(const std::string& s,std::initializer_list<const char*> list){for(auto t:list)lacks(s,t);}
std::size_t pos(const std::string& s,const std::string& t,std::size_t from=0){auto n=s.find(t,from);need(n!=std::string::npos,"missing "+t);return n;}
std::string slice(const std::string& s,const std::string& t,std::size_t n){return s.substr(pos(s,t),n);}
std::string read(const fs::path& p){
    auto s=readFile(p);if(s.compare(0,3,"\xef\xbb\xbf")==0)s.erase(0,3);
    std::string out;out.reserve(s.size());for(std::size_t i=0;i<s.size();++i)if(s[i]!='\r'||i+1==s.size()||s[i+1]!='\n')out+=s[i];return out;
}
}
void extendedSourceContracts(const fs::path& repo){
    const auto src=repo/L"apps/dx11_viewer/src",parts=src/L"GpuHairViewer_parts",shaders=repo/L"apps/dx11_viewer/shaders";
    const auto header=read(src/L"GpuHairViewer.h"),startup=read(parts/L"01_window_device_and_ui_setup.inl"),run=read(parts/L"02_resource_creation_and_shader_loading.inl"),
        reset=read(parts/L"03_simulation_reset_and_frame_step.inl"),sync=read(parts/L"04_constant_buffers_and_active_set_sync.inl"),
        draw=read(parts/L"05_active_set_scoring_and_runtime_update.inl"),title=read(parts/L"06_render_mesh_and_visibility_recovery.inl"),
        controls=read(parts/L"07_draw_path_and_gpu_timing.inl"),settings=read(parts/L"08_ui_state_sync_and_controls.inl"),edit=read(parts/L"09_settings_load_save_and_export.inl"),
        brush=read(parts/L"12_strand_pick_gizmo_and_brush_edit.inl"),window=read(parts/L"14_scalp_overlay_and_window_messages.inl"),
        strand=read(shaders/L"HairStrandInstanced.hlsl"),sim=read(shaders/L"HairSim.hlsl"),sample=read(repo/L"src/hairgpu_core/SampleAsset.cpp"),
        validation=read(repo/L"src/hairgpu_core/Validation.cpp"),validationHeader=read(repo/L"include/hairgpu/Validation.h");
    // Interactive view truth: all eight existing tests, including the bounded source slices.
    all(header,{"m_sessionEffectiveFps","m_sessionWallSeconds","m_sessionCompletedFrameCount","kRealtimeFrameHistoryCapacity = 600u"});
    all(run,{"m_sessionWallSeconds += static_cast<double>(wallFrameSeconds);","++m_sessionCompletedFrameCount;"});
    all(title,{"sessionFPS=","rollingFPS=","onePctLow=","instantFPS="});
    all(settings,{"Session FPS (all completed frames)","Rolling FPS (last 600 frames)"});lacks(run,"dt > 1.0f");
    all(slice(startup,"Stable startup is a reviewable simulation view",1000),{"m_workspaceMode = WorkspaceMode::Sim;","m_interactionMode = InteractionMode::View;","m_debugColorMode = DebugColorMode::GuideFollower;","m_selectedStrandIndex = -1;","m_cpuReadbackMode = CpuReadbackMode::Off;","m_showScalpMesh = true;"});
    all(run,{"Loading the inline form may contain a saved strandSelection","m_selectedStrandIndex = -1;"});
    all(slice(edit,"if (!layer.strandSelection.empty()",420),{"m_workspaceMode == WorkspaceMode::Groom","m_interactionMode == InteractionMode::Edit"});
    for(auto n:{"BeginViewportBrushStroke","BeginStrandGizmoDrag"})all(slice(brush,n,600),{"m_workspaceMode != WorkspaceMode::Groom","m_interactionMode != InteractionMode::Edit","return false;"});
    all(window,{"const bool editInteraction","Sim/View always orbits","It never starts a strand edit","m_workspaceMode == WorkspaceMode::Groom","m_interactionMode == InteractionMode::Edit"});
    auto overlay=pos(window,"m_selectedStrandIndex >= 0"),begin=overlay>220?overlay-220:0;
    all(window.substr(begin,overlay+300-begin),{"m_workspaceMode == WorkspaceMode::Groom","m_interactionMode == InteractionMode::Edit"});
    all(slice(settings,"if (presetIndex == 0)",1300),{"m_selectedStrandIndex = -1;","m_gizmoDragging = false;","m_brushStrokeActive = false;","m_cpuReadbackMode = CpuReadbackMode::Off;","m_showScalpMesh = true;"});
    all(draw,{"const bool canonicalBenchmarkWig","Clamp(m_assetBoundsCenter.y + 0.015f, 1.42f, 1.54f)","kTargetViewportOccupancy = 0.66f","Clamp(projectedFitDistance, 0.56f, 0.74f)"});
    has(read(parts/L"10_phase1_telemetry_csv_jsonl_summary.inl"),"mannequinFace");has(read(shaders/L"ScalpMesh.hlsl"),"baseColor * (0.52f + 0.44f * diffuse)");
    std::cout<<"interactive_view_truth: PASS\n";
    // Ribbon renderer contract.
    auto marker=pos(startup,"Stable preview must start in the production ribbon path"),assign=pos(startup,"m_renderMode = RenderMode::StrandRibbon;",marker);
    need(marker<assign,"ribbon startup assignment order");lacks(startup.substr(marker,assign+80-marker),"m_renderMode = RenderMode::ParticleBillboard;");has(reset,"m_renderMode = RenderMode::StrandRibbon;");
    all(controls,{"CB_GETCURSEL returns CB_ERR (-1)","else if (renderSel == 0)","else if (renderSel == 2)","CB_ERR/unknown selection preserves the current mode"});lacks(controls,"m_renderMode = (renderSel <= 0)");
    all(settings,{"HAIRGPU_ALLOW_PARTICLE_DEBUG_RENDERING","!allowPersistedParticleDebug","m_renderMode = RenderMode::StrandRibbon;"});
    has(run,"HAIRGPU_LOCAL_DEBUG_CAPTURE");all(slice(run,"Formal and local-debug captures must exercise the production ribbon renderer",500),{"IsExperimentModeEnabled()","m_renderMode = RenderMode::StrandRibbon;"});
    has(strand,"HAIRGPU_STRAND_RIBBON_SHADER_ABI_1");
    need(pos(strand,"// HAIRGPU_STRAND_RIBBON_VISIBILITY_")==strand.find_first_not_of(" \t\r\n"),"ribbon shader revision");
    all(strand,{"float3 ribbonSide = cross(viewDirection, tangent);","center + ribbonSide * (halfWidth * sideSign)","cross(tangent, ribbonSide)","StructuredBuffer<uint> RenderTiers : register(t2);","StructuredBuffer<uint> EditCategories : register(t3);","distanceScaledHalfWidth","Width is a material property, never a validity signal","output.alpha"});
    none(strand,{"const float angle","const float3 radialDir","float3 binormal","discard;","strandTier < RenderGuideOnlyAboveTier"});
    has(header,"m_editVisualizationCategoryBuffer");all(sync,{"BuildEditVisualizationCategories(editCategories)","constants.debugColorMode = static_cast<uint32_t>(m_debugColorMode);","(fastEditPreview && heavyInteraction) ? 2u : 1u","constants.renderGuideOnlyAboveTier = 0xFFFFFFFFu;"});none(sync,{"BuildEditVisualizationCategories(renderTiers)","effectiveDebugColorMode"});
    all(draw,{"m_editVisualizationCategoryBuffer.srv.Get()","VSSetShaderResources(0, 4, hairSrvs)","Camera framing is a presentation concern","samples.size() / 1000u","m_cameraDistance = Clamp(desiredDistance, 0.80f, 12.0f);","Do not render a hidden scalp depth pre-pass","m_showScalpMesh","const bool ribbonRequested","const bool ribbonReady","if (ribbonRequested && ribbonReady)","else if (!ribbonRequested"});
    lacks(draw,"m_depthOnlyBlendState");lacks(header,"m_depthOnlyBlendState");lacks(run,"CreateBlendState(&depthOnlyBlend");
    std::cout<<"ribbon_render: PASS\n";
    // Asset structure and runtime truth.
    auto g=pos(sample,"Runtime and HLSL contracts require a contiguous guide prefix"),f=pos(sample,"Append followers only after every guide has been emitted");
    need(g<f,"guide/follower emission order");all(sample.substr(g,f-g),{"guideBindings.push_back(binding);","StrandFlags::Guide"});all(sample.substr(f,9000),{"guideBindings[guideIndex]","followerFollow.parentGuide = static_cast<int32_t>(guideIndex);"});
    none(sample,{"crownGuideQuota","transitionGuideQuota","frontHairlineGuideQuota"});
    all(sample,{"const RootBinding binding = SampleAreaDistributedRootBinding(","Lerp(0.0020f, 0.0065f, ring01)","Lerp(0.08f, 0.22f, ring01)","kVisualRootLiftMeters = 0.0045f","const float rootInfluence = (1.0f - t) * (1.0f - t);"});
    all(sim,{"uint strandIndex = GuideStrandCount + followerIndex;","uint parentStart = parentGuide * ParticlesPerStrand;"});
    all(validationHeader,{"invalidGuidePrefixCount","invalidFollowerSuffixCount"});all(validation,{"strandIndex < asset.guideStrandCount","invalidGuidePrefixCount","invalidFollowerSuffixCount"});
    all(startup,{"sample_hybrid_cache_v6_layout_g","cachedTopologyReport","formalTopologyReport","generatedTopologyReport","invalidGuidePrefixCount == 0u","invalidFollowerSuffixCount == 0u"});
    for(unsigned i=1;i<=5;++i)has(startup,"name.rfind(L\"sample_hybrid_cache_v"+std::to_string(i)+"\"");
    all(run,{"const double rawFrameSeconds","const float wallFrameSeconds","std::clamp(wallFrameSeconds, 0.0f, 0.10f)","m_lastFrameIntervalMilliseconds >= 100.0f","IDXGIDevice1","SetMaximumFrameLatency(1u)"});
    none(run,{"dt > 1.0f","cadenceWindowSeconds +="});has(header,"#include <dxgi1_2.h>");
    all(settings,{"Session FPS (all completed frames)","Rolling FPS (last 600 frames)","Instant FPS (0.5 s window)","Frame ms recent avg/p95/worst","Stalls >=100 ms recent/total","settingsFormatVersion=2","settingsFormatVersion < 2u"});
    has(reset,"m_recentFrameIntervalsMilliseconds.fill(0.0f)");has(controls,"debugColorSelection >= 0");lacks(controls,"m_debugColorMode = DebugColorMode::Editability;");
    std::cout<<"runtime_truth_and_asset_layout: PASS\n";
    // Post-sign readiness and security policy.
    auto signing=read(repo/L"tools/signing/Sign-HairSystemBuild.ps1"),runner=read(repo/L"tools/final_stage/Run_Thesis_B0_P_Formal.ps1");
    all(signing,{"Invoke-HairSystemNativeProcess -FilePath $signtool","-TimeoutSeconds 300","SIGN_EXECUTION_COMPLETE","SIGNATURE_VALIDATED","signing_failure_","throw $failure","function Wait-HairSystemPostSignExecutionReadiness","[int]$RetryWindowSeconds = 90","[int]$RetryDelaySeconds = 5","[int]$AttemptTimeoutSeconds = 30","$nativeCode -eq 5","$nativeCode -eq 4551","$nativeCode -eq 1260","$message -match '(?i)access.*denied'","Start-Sleep -Seconds $RetryDelaySeconds","remained Access Denied for the full $RetryWindowSeconds-second readiness window","Get-FileHash -LiteralPath $Executable -Algorithm SHA256","Assert-SignatureValid","HairSystem.exe changed during post-sign execution readiness","-ExpectedThumbprint $ExpectedThumbprint","-ArgumentList @('--native-self-test')","Post-sign native self-test failed. ExitCode=$($process.ExitCode)","Post-sign native self-test timed out after $AttemptTimeoutSeconds seconds","Post-sign execution readiness PASS on attempt $attempt","if (-not $WhatIf)","$files | Where-Object { $_.Name -ieq 'HairSystem.exe' }","-RetryWindowSeconds 90","-RetryDelaySeconds 5","-AttemptTimeoutSeconds 30"});
    all(runner,{"build_checkpoint.json","build_signing_failure.json","signing_processes","observedSignatureStatus"});
    none(signing,{"Set-MpPreference","Set-ProcessMitigation","Disable-WindowsOptionalFeature","VerifiedAndReputablePolicyState","CiTool.exe -r","AppLockerPolicy"});
    std::cout<<"post_sign_execution_readiness: PASS\n";
    // Runtime visual stability, including all previously checked markers.
    all(startup,{"m_activePresetName = L\"Stable Benchmark Wig\"","m_renderMode = RenderMode::StrandRibbon","m_workspaceMode = WorkspaceMode::Sim","m_interactionMode = InteractionMode::View","m_selectedStrandIndex = -1","m_debugColorMode = DebugColorMode::GuideFollower","m_cpuReadbackMode = CpuReadbackMode::Off","m_enableSelfCollision = false","m_enableGridSelfCollision = false","m_showScalpMesh = true","ValidateHairAsset(cachedAsset)","cachedTopologyReport.valid","std::filesystem::remove(entry.path()"});
    lacks(startup,"m_renderMode = RenderMode::ParticleBillboard;");
    for(unsigned i=1;i<=5;++i)has(startup,"sample_hybrid_cache_v"+std::to_string(i));
    all(run,{"interactiveCadenceWarmupFrames","m_lastTick = cadenceWindowStart"});
    auto follow=sim.substr(pos(sim,"void FollowCS"));
    lacks(follow,"RotateVectorFromTo");all(follow,{"guideCurrentLocal - guideRestLocal","previousFollowerRoot","maximumFollowerRadius","secondaryVelocity","maximumSecondaryLag","targetResponse","ResolveFollowerExternalCollisions","authoredRadial","OutputPreviousPositions[strandPointIndex] = float4(currentPosition","length(target - followerRoot) > maximumFollowerRadius","target = translatedRest"});
    need(pos(strand,"// HAIRGPU_STRAND_RIBBON_VISIBILITY_V19_WEIGHTED_OIT_ROOT_COVERAGE")==strand.find_first_not_of(" \t\r\n"),"weighted OIT shader version");
    all(strand,{"StructuredBuffer<uint> RenderTiers","StructuredBuffer<uint> EditCategories","ribbonSide","rootMask","rootAlphaBoost","float3(1.00f, 0.48f, 0.10f)","float3(0.10f, 0.82f, 0.88f)"});lacks(strand,"clip(");
    has(startup.substr(pos(startup,"if (m_experimentCase.enabled)")),"m_debugColorMode = DebugColorMode::Natural;");
    all(sync,{"constants.renderFollowerStride = (fastEditPreview && heavyInteraction) ? 2u : 1u;","constants.renderStrandAlpha = 1.0f;","std::vector<uint32_t> renderTiers","std::vector<uint32_t> editCategories"});
    all(sync.substr(pos(sync,"if (IsExperimentModeEnabled())")),{"constants.renderFollowerStride = 1u;","constants.renderStrandAlpha = 1.0f;"});
    for(auto t:{"m_hairOitAccumTexture","m_hairOitAccumRtv","m_hairOitAccumSrv","m_hairOitRevealTexture","m_hairOitRevealRtv","m_hairOitRevealSrv"}){has(header,t);has(title,t);}
    all(title,{"CreateHairOitResources(m_width, m_height)","DXGI_FORMAT_R16G16B16A16_FLOAT","DXGI_FORMAT_R16_FLOAT","[HAIRGPU V11 PRESENTATION-STABLE]","gpuFrameMs=","presentSync=","evidence="});
    all(sample,{"EvaluateAllowedRootMinV","return 0.0f;","SampleAreaDistributedRootBinding","for (uint32_t attempt = 0; attempt < 16u; ++attempt)","EvaluateRootCoverageWeight","const float topFlowMask","Vec3 crownFlow","const float supportMix = 0.0f"});
    all(slice(edit,"if (!layer.strandSelection.empty()",500),{"m_workspaceMode == WorkspaceMode::Groom","m_interactionMode == InteractionMode::Edit"});
    std::cout<<"runtime_visual_stability: PASS\n";
}
}
