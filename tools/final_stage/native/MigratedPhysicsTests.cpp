#include "Foundation.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <iostream>
#include <stdexcept>
#include <initializer_list>
namespace experiment {
namespace {
void need(bool b,const std::string& m){if(!b)throw std::runtime_error("Physics regression: "+m);}
void has(const std::string& s,const std::string& token){need(s.find(token)!=std::string::npos,"missing "+token);}
void lacks(const std::string& s,const std::string& token){need(s.find(token)==std::string::npos,"forbidden "+token);}
void all(const std::string& s,std::initializer_list<const char*> tokens){for(auto t:tokens)has(s,t);}
std::size_t pos(const std::string& s,const std::string& token,std::size_t from=0){auto p=s.find(token,from);need(p!=std::string::npos,"missing "+token);return p;}
std::string body(const std::string& s,const std::string& signature){auto p=pos(s,signature),brace=pos(s,"{",p);unsigned depth=0;for(auto i=brace;i<s.size();++i){if(s[i]=='{')++depth;else if(s[i]=='}'&&--depth==0)return s.substr(p,i+1-p);}throw std::runtime_error("Unbalanced function");}
struct V {double x=0,y=0;};
V operator+(V a,V b){return {a.x+b.x,a.y+b.y};}
V operator-(V a,V b){return {a.x-b.x,a.y-b.y};}
V operator*(V a,double s){return {a.x*s,a.y*s};}
double len(V a){return std::hypot(a.x,a.y);}
V normalized(V a,V fallback){double l=len(a);return l<=1e-12?fallback:a*(1/l);}
void cpuStability(){
    constexpr unsigned count=128;constexpr double segment=.44/(count-1),dt=1.0/60.0,damping=.065,gravity=9.81;
    std::array<V,count> rest,current,previous;for(unsigned i=0;i<count;++i)rest[i]={0,-segment*i};current=previous=rest;
    for(unsigned frame=0;frame<1200;++frame){
        std::array<V,count> out{},old{};out[0]=old[0]=rest[0];double lateral=.8*std::sin(frame*.011);
        for(unsigned i=1;i<count;++i){auto velocity=(current[i]-previous[i])*(1-damping);out[i]=current[i]+velocity+V{lateral*(double(i)/(count-1)),-gravity}*(dt*dt);old[i]=current[i];}
        std::array<double,count-1> distanceLambda{};std::array<double,count-2> bendLambda{};
        for(unsigned iter=0;iter<6;++iter){
            for(unsigned i=1;i<count;++i){
                auto delta=out[i]-out[i-1],dir=normalized(delta,{0,-1});double constraint=std::max(len(delta),1e-9)-segment,w=i==1?0:1,dl=-constraint/(w+1);
                distanceLambda[i-1]+=dl;if(w>0){auto correction=dir*(-w*dl);out[i-1]=out[i-1]+correction;old[i-1]=old[i-1]+correction;}
                auto correction=dir*dl;out[i]=out[i]+correction;old[i]=old[i]+correction;
            }
            for(unsigned i=1;i<count-1;++i){
                auto chord=out[i+1]-out[i-1],restChord=rest[i+1]-rest[i-1],dir=normalized(chord,normalized(restChord,{0,-1}));
                double constraint=len(chord)-len(restChord),w=i==1?0:1,dl=-constraint/(w+1),gain=.35*(1-.5*.08);
                bendLambda[i-1]+=dl;if(w>0){auto correction=dir*(-w*dl*gain);out[i-1]=out[i-1]+correction;old[i-1]=old[i-1]+correction;}
                auto correction=dir*(dl*gain);out[i+1]=out[i+1]+correction;old[i+1]=old[i+1]+correction;
            }
        }
        for(unsigned i=1;i<count;++i){auto delta=out[i]-out[i-1];if(len(delta)>segment*1.005){auto corrected=out[i-1]+normalized(delta,{0,-1})*segment,correction=corrected-out[i];out[i]=corrected;old[i]=old[i]+correction;}}
        previous=old;current=out;
    }
    double ratio=0;for(unsigned i=1;i<count;++i){need(std::isfinite(current[i].x)&&std::isfinite(current[i].y),"Nonfinite CPU analogue");ratio=std::max(ratio,len(current[i]-current[i-1])/segment);}
    need(ratio<=1.006&&len(current.back()-current.front())<.55,"CPU analogue became extensible");
}
}
void migratedPhysicsTests(const fs::path& repo){
    auto src=repo/L"apps/dx11_viewer/src",parts=src/L"GpuHairViewer_parts";
    auto sim=readFile(repo/L"apps/dx11_viewer/shaders/HairSim.hlsl"),p03=readFile(parts/L"03_simulation_reset_and_frame_step.inl"),header=readFile(src/L"GpuHairViewer.h");
    all(sim,{"void ClearConstraintLambdasCS","DistanceLambdas[constraintIndex] = 0.0f","BendLambdas[constraintIndex] = 0.0f"});
    need(pos(p03,"m_clearConstraintLambdasCS.Get()")<pos(p03,"for (uint32_t iteration = 0u;"),"XPBD lambda reset order");
    all(body(sim,"void RootBindCS("),{"float3 restRoot = RestPositions[rootIndex].xyz","float3 liftedScalpRoot","scalpRoot + scalpNormal * authoredLift","liftedScalpRoot,"});
    auto bend=body(sim,"void BendCS(");all(bend,{"targetChordLength","length(restC - restA)"});lacks(bend,"ComputeAngularTargetOffset");lacks(bend,"b - midpoint");
    lacks(sim,"void StretchGuardCS");has(sim,"void StabilityGuardCS");need(pos(p03,"m_stabilityGuardCS.Get()")<pos(p03,"m_followCS.Get()"),"Stability/follower order");
    has(header,"enableCatastrophicRecovery");has(p03,"IsExperimentModeEnabled() ? 0u : 1u");
    all(body(sim,"void FollowCS("),{"uint(follow.ParentGuide) >= GuideStrandCount","maximumFollowerRadius","target = translatedRest","!IsFinite3(parentPosition)","length(target - followerRoot) > maximumFollowerRadius"});
    cpuStability();std::cout<<"long_run_hair_stability: PASS\n";
    auto cpp=readFile(src/L"GpuHairViewer.cpp"),p02=readFile(parts/L"02_resource_creation_and_shader_loading.inl"),p06=readFile(parts/L"06_render_mesh_and_visibility_recovery.inl"),p10=readFile(parts/L"10_phase1_telemetry_csv_jsonl_summary.inl"),
        p12=readFile(parts/L"12_strand_pick_gizmo_and_brush_edit.inl"),p16=readFile(parts/L"16_segment_group_adaptive_payload_complete.inl"),p18=readFile(parts/L"18_novelty01_render_dirty_range_consumer.inl"),p19=readFile(parts/L"19_thesis_practical_edit_evaluation.inl");
    all(cpp,{"hairgpu/ThesisEditEvaluation.h","19_thesis_practical_edit_evaluation.inl"});all(header,{"PrepareThesisPracticalEditEvaluation","InjectThesisPracticalLocalEdit","MarkThesisPracticalFirstPresent","FlushThesisPracticalEditEpisodes","AppendThesisUpdateStateDebugLines"});
    all(p03,{"InjectThesisPracticalLocalEdit()","BeginGpuPassTiming(GpuPassId::FollowerReconstruction);","EndGpuPassTiming(GpuPassId::FollowerReconstruction);"});has(p10,"InjectThesisPracticalLocalEdit()");has(p12,"RecordThesisPracticalEditEpisode(sorted);");
    all(p16,{"PrepareThesisPracticalEditEvaluation();","ApplyThesisPracticalPendingEditInvalidation();","BeginGpuPassTiming(GpuPassId::FollowerReconstruction);","latestThesisUpdateCategories"});
    all(p06,{"MarkThesisPracticalFirstPresent(m_lastPresentResult);","FlushThesisPracticalEditEpisodes();"});has(p18,"BeginGpuPassTiming(GpuPassId::RenderPreparation);");all(p02,{"sample.followerReconstructionGpuMilliseconds =","sample.renderPreparationGpuMilliseconds ="});
    all(readFile(repo/L"include/hairgpu/ThesisEditEvaluation.h"),{"hairgpu-thesis-edit-eval-v3","editCommitQpc","firstPresentQpc","firstPresentedFrameIndex","firstPresentObserved","editToFirstPresentMilliseconds"});
    all(p19,{"edit_commit_qpc","first_present_qpc","first_present_frame","first_present_observed","edit_to_first_present_ms","Priority: Fallback > Edited > Updated > Reused","IsExperimentModeEnabled()"});
    has(header,"ThesisUpdateState = 4");has(readFile(parts/L"14_scalp_overlay_and_window_messages.inl"),"AppendThesisUpdateStateDebugLines();");has(readFile(parts/L"08_ui_state_sync_and_controls.inl"),"Edited=Magenta, Updated=Yellow, Reused=Cyan, Fallback=Red");
    auto p01=readFile(parts/L"01_window_device_and_ui_setup.inl");has(p01.substr(pos(p01,"if (m_experimentCase.enabled)")),"m_debugColorMode = DebugColorMode::Natural;");
    all(readFile(repo/L"tools/final_stage/hairgpu_thesis_practical_report.py"),{"hairgpu-thesis-practical-report-v3","edit_to_first_present_ms","post_edit_follower_gpu_median_ms","post_edit_follower_gpu_p95_ms","post_edit_render_prep_gpu_median_ms","post_edit_render_prep_gpu_p95_ms"});
    auto a=pos(p19,"void GpuHairViewer::RecordThesisPracticalEditEpisode"),b=pos(p19,"bool GpuHairViewer::InjectThesisPracticalLocalEdit");need(a<b,"Edit routing order");auto hot=p19.substr(a,b-a);lacks(hot,"std::ofstream");has(hot,"bufferedEpisodes.push_back");
    std::cout<<"thesis_edit_evaluation_contract: PASS\n";
}
}
