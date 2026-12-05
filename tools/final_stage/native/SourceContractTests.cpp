#include "Foundation.h"
#include <algorithm>
#include <iostream>
#include <regex>
#include <set>
#include <sstream>
#include <stdexcept>
namespace experiment {
namespace {
void need(bool ok,const std::string& m){if(!ok)throw std::runtime_error("Source contract: "+m);}
void has(const std::string& s,const std::string& m){need(s.find(m)!=std::string::npos,"missing "+m);}
void lacks(const std::string& s,const std::string& m){need(s.find(m)==std::string::npos,"forbidden "+m);}
std::size_t pos(const std::string& s,const std::string& m,std::size_t from=0){auto p=s.find(m,from);need(p!=std::string::npos,"missing "+m);return p;}
std::size_t count(const std::string& s,const std::string& m){std::size_t n=0,p=0;while((p=s.find(m,p))!=std::string::npos){++n;p+=m.size();}return n;}
std::string block(const std::string& s,const std::string& a,const std::string& b){auto p=pos(s,a);return s.substr(p,pos(s,b,p)-p);}
std::string load(const fs::path& p){
    auto s=readFile(p);if(s.compare(0,3,"\xef\xbb\xbf")==0)s.erase(0,3);
    std::string result;result.reserve(s.size());for(std::size_t i=0;i<s.size();++i)if(s[i]!='\r'||i+1==s.size()||s[i+1]!='\n')result+=s[i];return result;
}
std::string collapse(const std::string& s){std::istringstream in(s);std::string word,result;while(in>>word){if(!result.empty())result+=' ';result+=word;}return result;}
void same(const Json& j,const char* key,const char* value){need(j.object.at(key).scalar==value,std::string("unexpected ")+key);}
void oneXml(const std::string& group,const std::string& tag,const std::string& value,bool tokens=false){
    auto prefix="<"+tag+">",end="</"+tag+">";need(count(group,prefix)==1&&count(group,end)==1,"duplicate/missing "+tag);
    auto p=pos(group,prefix)+prefix.size();auto actual=group.substr(p,pos(group,end,p)-p);
    need((tokens?collapse(actual):actual)==value,"unexpected "+tag);
}
void bindingCounts(const std::string& runtime,const std::string& hlsl){
    auto m1=block(runtime,"const auto bindMode1Scatter","const auto runScan");
    has(m1,"ID3D11ShaderResourceView* srvs[3]");has(m1,"CSSetShaderResources(0u, 3u, srvs);");lacks(m1,"CSSetShaderResources(0u, 4u, srvs);");has(m1,"HAIRGPU_N01_BINDING_COUNT_GUARD_V1");
    auto m3=block(runtime,"const auto bindMode3","ExecuteNovelty01DirtyRangePropagation();");
    has(m3,"ID3D11ShaderResourceView* srvs[4]");has(m3,"CSSetShaderResources(0u, 4u, srvs);");
    const std::regex registers(R"(register\(t(\d+)\))");
    for(auto mode:{1,3}){
        auto body=block(hlsl,"#if N01_BINDING_MODE == "+std::to_string(mode),"#endif // mode "+std::to_string(mode));
        std::set<std::string> actual;for(std::sregex_iterator i(body.begin(),body.end(),registers),end;i!=end;++i)actual.insert((*i)[1].str());
        need(actual==(mode==1?std::set<std::string>{"0","1","2"}:std::set<std::string>{"0","1","2","3"}),"HLSL register contract");
    }
    for(const auto& type:std::vector<std::pair<std::string,std::string>>{{"ID3D11ShaderResourceView","CSSetShaderResources"},{"ID3D11UnorderedAccessView","CSSetUnorderedAccessViews"}}){
        std::regex decl(type.first+R"(\*\s+(\w+)\[(\d+)\]\s*=[\s\S]*?;)");
        unsigned checked=0;
        for(std::sregex_iterator i(runtime.begin(),runtime.end(),decl),end;i!=end;++i){
            const auto& m=*i;auto tail=runtime.substr(static_cast<std::size_t>(m.position()+m.length()),2200);
            std::regex call(type.second+R"(\(\s*0u\s*,\s*(\d+)u\s*,\s*)"+m[1].str()+R"(\b)");
            std::smatch bound;if(std::regex_search(tail,bound,call)){need(std::stoul(bound[1].str())<=std::stoul(m[2].str()),"D3D11 array over-read");++checked;}
        }
        need(checked>0,"No "+type.second+" bindings tested");
    }
}
}
void sourceContractTests(const fs::path& repo){
    const auto src=repo/L"apps/dx11_viewer/src",parts=src/L"GpuHairViewer_parts";
    auto cpp=load(src/L"GpuHairViewer.cpp"),header=load(src/L"GpuHairViewer.h"),init=load(parts/L"02_resource_creation_and_shader_loading.inl"),capture=load(parts/L"06_render_mesh_and_visibility_recovery.inl");
    auto startup=load(parts/L"01_window_device_and_ui_setup.inl"),render=load(parts/L"05_active_set_scoring_and_runtime_update.inl"),runtime=load(parts/L"16_segment_group_adaptive_payload_complete.inl");
    // test_repository_dedup_contract.py
    for(auto p:{L"payload",L"Apply-ThesisPracticalEvaluation.ps1",L"scripts/apply_thesis_practical_evaluation.py",L"scripts/apply_novelty_61_37_final_fix.py",L"scripts/apply_novelty_61_39_final_fix.py",L"scripts/apply_novelty_metrics_fix.py"})need(!fs::exists(repo/p),"obsolete payload or patcher");
    auto practical=load(repo/L"tools/final_stage/native/LegacyMatrixOrchestrator.cpp");
    has(practical,"directory_iterator");lacks(practical,"\"T01\": {");lacks(practical,"\"T07\": {");
    std::cout<<"repository_dedup: PASS\n";
    // test_viewer_foundation_single_owner.py
    const auto recovery=parts/L"02a_required_runtime_foundation.inl";auto owner=load(recovery);
    need(count(cpp,"#include \"GpuHairViewer_parts/02a_required_runtime_foundation.inl\"")==1,"recovery include count");
    std::string other;for(const auto& e:fs::directory_iterator(parts))if(e.path()!=recovery&&e.path().extension()==L".inl")other+=load(e.path())+"\n";
    for(auto sig:{"GpuHairViewer::CreateUiControls()","GpuHairViewer::ApplyWorkspaceMode(WorkspaceMode workspace)","GpuHairViewer::ApplyGroomToolPreset(GroomTool tool)","GpuHairViewer::GetWorkspaceDisplayName() const","GpuHairViewer::GetRenderViewportRect() const","GpuHairViewer::CompileShaderFromFile(","GpuHairViewer::CreateStructuredBuffer("}){
        need(count(owner,sig)==1,"foundation owner count");lacks(other,sig);
    }
    std::cout<<"viewer_foundation_single_owner: PASS\n";
    // test_f5_local_capture_project_contract.py
    auto user=load(repo/L"HairSystem.vcxproj.user");
    has(user,"xmlns=\"http://schemas.microsoft.com/developer/msbuild/2003\"");
    for(std::string config:{"Debug","Release"}){
        auto cond="Condition=\"'$(Configuration)|$(Platform)'=='"+config+"|x64'\"";
        need(count(user,cond)==1,"debugger configuration count");
        auto p=pos(user,cond);auto group=user.substr(p,pos(user,"</PropertyGroup>",p)-p);
        oneXml(group,"LocalDebuggerCommand","$(TargetPath)");
        oneXml(group,"LocalDebuggerWorkingDirectory","$(OutDir)");
        oneXml(group,"DebuggerFlavor","WindowsLocalDebugger");
        oneXml(group,"LocalDebuggerCommandArguments","--local-capture --local-capture-warmup 10 --local-capture-frames 120 --local-capture-method DEV",true);
    }
    std::cout<<"f5_local_capture_project: PASS\n";
    // test_local_debug_capture_vector_contract.py
    for(auto m:{"uint32_t localDebugCapturedFrameCount = 0u;","m_performanceSamples.clear();","m_performanceSamples.reserve(\n                static_cast<size_t>(localDebugCaptureFrames));","localDebugCapturedFrameCount < localDebugCaptureFrames;","if (localDebugCaptureCurrentFrame)\n                {\n                    ++localDebugCapturedFrameCount;\n                }","localDebugCapturedFrameCount >= localDebugCaptureFrames","if (!localDebugCaptureEnabled &&\n                    m_performanceSamples.size() > 12000u)","constexpr size_t kInteractiveTrimBatch = 1024u;"})has(init,m);
    for(auto m:{"m_performanceSamples.size() < static_cast<size_t>(localDebugCaptureFrames)","m_performanceSamples.size() >= static_cast<size_t>(localDebugCaptureFrames)","!localDebugCaptureEnabled &&\n                    !IsExperimentModeEnabled()","m_performanceSamples.erase(m_performanceSamples.begin(), m_performanceSamples.begin() + static_cast<std::ptrdiff_t>(m_performanceSamples.size() - 12000));"})lacks(init,m);
    std::cout<<"local_debug_capture_vector: PASS\n";
    // test_v9_deployment_proof_contract.py
    auto app=load(src/L"AppMain.cpp"),shader=load(repo/L"apps/dx11_viewer/shaders/HairStrandInstanced.hlsl"),project=load(repo/L"HairSystem.vcxproj"),force=load(repo/L"tools/final_stage/FORCE_APPLY_V9_AND_LAUNCH.bat");
    has(app,"HAIRGPU_BUILD_V9_20260724_FORCE_APPLIED");has(capture,"[HAIRGPU V11 PRESENTATION-STABLE]");
    need(shader.find("// HAIRGPU_STRAND_RIBBON_VISIBILITY_V19_WEIGHTED_OIT_ROOT_COVERAGE")==shader.find_first_not_of(" \t\n\r"),"shader identity");
    has(startup,"sample_hybrid_cache_v6_layout_g");for(unsigned i=1;i<=5;++i)has(startup,"name.rfind(L\"sample_hybrid_cache_v"+std::to_string(i)+"\"");
    has(startup,"cachedTopologyReport.valid");has(init,"HAIRGPU_RUNTIME_IDENTITY_V9.txt");
    lacks(project,"--local-capture-autocommit");has(project,"<LocalDebuggerWorkingDirectory>$(OutDir)</LocalDebuggerWorkingDirectory>");
    for(auto m:{"/p:Configuration=Release","HAIRGPU_BUILD_V9_20260724_FORCE_APPLIED","HAIRGPU_RUNTIME_IDENTITY_V9.txt","bin\\Release\\HairSystem\\HairSystem.exe"})has(force,m);
    std::cout<<"v9_deployment_proof: PASS\n";
    // test_novelty01_d3d11_binding_counts.py
    bindingCounts(runtime,load(repo/L"apps/dx11_viewer/shaders/HairSegmentGroupAdaptivePayloadRuntime.hlsl"));
    std::cout<<"novelty01_d3d11_binding_counts: PASS\n";
    // test_visual_evidence_contract.py
    has(header,"bool CaptureBackBufferBmp");for(auto m:{"GpuHairViewer::CaptureBackBufferBmp","D3D11_USAGE_STAGING","D3D11_CPU_ACCESS_READ","ResolveSubresource"})has(capture,m);
    auto pending=pos(init,"m_visualCapturePending = true");need(pos(init,"HAIRGPU_VISUAL_CAPTURE_BMP")<pending&&pos(init,"Render();",pending)<pos(init,"DrainGpuTimingAndCounterReadbacks"),"post-measurement visual render order");
    has(init,"outside the measured frame set");need(pos(capture,"if (m_visualCapturePending)")<pos(capture,"m_swapChain->Present"),"capture/present order");has(capture,"flip-discard");
    for(auto m:{"capture_error.txt","runExitCode = 91","return runExitCode"})has(init,m);
    has(header,"Microsoft::WRL::ComPtr<ID3D11DepthStencilState> m_hairDepthState;");has(init,"CreateDepthStencilState(&hairDepthDesc, &m_hairDepthState)");has(render,"OMSetDepthStencilState(m_hairDepthState.Get(), 0)");
    lacks(header,"m_depthOnlyBlendState");lacks(init,"CreateBlendState(&depthOnlyBlend");lacks(render,"m_depthOnlyBlendState");has(render,"Do not render a hidden scalp depth pre-pass");
    std::cout<<"visual_evidence: PASS\n";
    // test_novelty01_package_completion_contract.py
    for(auto p:{L"files",L"overlay",L"replacement",L"tools/repair_novelty01_premerge.py",L"tools/verify_novelty01_sgapt.py",L"tools/apply_novelty01_69_3_complete.py",L"tools/apply_novelty01_69_4_complete.py",L"tools/apply_novelty01_complete.py",L"tools/apply_novelty01_sgapt.py",L"tools/final_stage/apply_formal_asset_binding_patch.py",L"patches/hairgpu_final_run_formal_asset_binding.patch"})need(!fs::exists(repo/p),"obsolete distribution");
    for(auto p:{L".github/workflows/novelty01-formal-gate.yml",L"docs/experiments/NOVELTY01_FORMAL_CONTRACT.json",L"docs/experiments/NOVELTY01_IMPLEMENTATION_TRACEABILITY.json",L"docs/experiments/NOVELTY01_RESOURCE_BINDING_CONTRACT.md",L"docs/sample_assets/novelty01_frozen_parameters.json",L"tools/final_stage/Run_Novelty01_Complete_Verification.bat",L"tools/final_stage/Run_Novelty01_Formal_Matrix_And_Gate.bat",L"tools/final_stage/native/LegacyMatrixOrchestrator.cpp",L"tools/final_stage/native/LegacyNoveltyReport.cpp",L"tools/final_stage/native/EngineeringAudits.cpp",L"設計書/01A_SGAPT_Implementation_Contract_and_Evidence.md"})need(fs::is_regular_file(repo/p),"required package member: "+utf8(p));
    for(unsigned i=1;i<=18;++i)need(fs::is_regular_file(repo/L"benchmarks/novelty01/sgapt_scenarios"/(std::wstring(L"S")+(i<10?L"0":L"")+std::to_wstring(i)+L".json")),"missing scenario");
    lacks(cpp,"#define private");has(header,"struct Novelty01RuntimeState;");has(runtime,"ExperimentMethodId::P_IntegratedSegmentGroup");has(runtime,"ExecuteExperimentSimulationTickLegacy(dt);");
    has(load(repo/L"tools/final_stage/hairgpu_novelty01_matrix.py"),"baseline_contract.get(\"method\", \"P\")");
    auto contract=parseJson(load(repo/L"docs/experiments/NOVELTY01_FORMAL_CONTRACT.json"));for(auto m:{"B1","B8"})same(contract.object.at("baselines").object.at(m),"method",m);
    has(load(repo/L"tools/final_stage/native/Readiness.cpp"),"integration/novelty01-safe-");
    auto freeze=load(repo/L"tools/final_stage/native/Preparation.cpp");has(freeze,"formalBranch=\"main\"");has(freeze,"Formal freeze requires main");
    auto manifest=parseJson(load(repo/L"docs/sample_assets/novelty01_100k_asset_manifest.json"));same(manifest,"manifestVersion","novelty01-100k-v1.6");same(manifest,"sourceBranch","main");same(manifest.object.at("generation"),"groupsPerBlock","32");
    std::cout<<"novelty01_package_completion: PASS\n";
    noveltySourceContracts(repo);
    localDebugSourceContracts(repo);
}
}
