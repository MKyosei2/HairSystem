#include "Foundation.h"
#include <algorithm>
#include <iostream>
#include <set>
#include <stdexcept>
#include <tuple>
#define WIN32_LEAN_AND_MEAN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
namespace experiment {
namespace {
const Json empty;
const Json& field(const Json& j,const std::string& k){auto i=j.object.find(k);return i==j.object.end()?empty:i->second;}
std::string str(const Json& j,const std::string& k){return field(j,k).scalar;}
bool yes(const Json& j,const std::string& k){auto& v=field(j,k);return v.kind==Json::Kind::Bool&&v.scalar=="true";}
bool eq(const Json& j,const std::string& k,const char* v){auto& x=field(j,k);return x.kind==Json::Kind::String&&x.scalar==v;}
bool number(const Json& j,const std::string& k,unsigned n){auto& x=field(j,k);return x.kind==Json::Kind::Number&&x.scalar==std::to_string(n);}
std::string lower(std::string s){for(auto& c:s)if(c>='A'&&c<='Z')c=static_cast<char>(c-'A'+'a');return s;}
bool hex(const std::string& s,unsigned n){return s.size()==n&&s.find_first_not_of("0123456789abcdefABCDEF")==std::string::npos;}
bool nonempty(const Json& j){return !j.array.empty()||!j.object.empty()||(!j.scalar.empty()&&j.scalar!="false"&&j.scalar!="0");}
Json read(const fs::path& p){auto j=parseJson(readFile(p));if(j.kind!=Json::Kind::Object)throw std::runtime_error("Expected evidence object");return j;}
Json path(const fs::path& p){return Json::string(utf8(p.wstring()));}
Json issue(const std::string& code){return Json::record({{"code",Json::string(code)}});}
std::vector<fs::path> files(const fs::path& root,const std::wstring& name){
    std::vector<fs::path> r;for(auto& e:fs::recursive_directory_iterator(root)){
        auto a=GetFileAttributesW(e.path().c_str());if(a==INVALID_FILE_ATTRIBUTES||(a&FILE_ATTRIBUTE_REPARSE_POINT))throw std::runtime_error("Reparse point in formal evidence");
        if(e.is_regular_file()&&e.path().filename()==name)r.push_back(e.path());
    }std::sort(r.begin(),r.end());return r;
}
}
Json formalGuardAudit(const fs::path& session,const std::string& revision){
    if(revision!="70.31"&&revision!="70.32")throw std::runtime_error("Invalid guard revision");
    bool v2=revision=="70.32";auto guard=v2?"fixed-client-window-guard-v2":"fixed-client-window-guard-v1";
    auto paths=files(session,v2?L"formal_window_guard_7032.json":L"formal_window_guard_7031.json");
    unsigned valid=0,passed=0,revisionCount=0;
    std::vector<Json> failures,violations,parseFailures;
    for(const auto& p:paths){
        try{
            auto j=read(p);++valid;
            bool pass=eq(j,"status","PASS"),matches=eq(j,"guardRevision",guard)&&(!v2||eq(j,"formalRevision","70.32"));
            if(pass)++passed;if(matches)++revisionCount;
            if(!pass)failures.push_back(Json::record({{"path",path(p)},{"status",field(j,"status")},{"failureReason",field(j,"failureReason")}}));
            const auto& v=field(j,"violations");
            if(v.kind!=Json::Kind::Array&&v.kind!=Json::Kind::Null)throw std::runtime_error("Invalid guard violations");
            for(auto x:v.array){if(x.kind!=Json::Kind::Object)throw std::runtime_error("Invalid violation row");x.object["path"]=path(p);violations.push_back(x);}
            // Old guard records may omit exit codes, but any recorded nonzero
            // exit must not be accepted, even if the status was edited to PASS.
            for(auto key:{"viewerExitCode","nativeExitCode","effectiveExitCode"})if(j.object.count(key)&&!number(j,key,0))failures.push_back(Json::record({{"path",path(p)},{"status",Json::string("FAIL")},{"failureReason",Json::string(std::string("Nonzero ")+key)}}));
        }catch(const std::exception& e){parseFailures.push_back(Json::record({{"path",path(p)},{"error",Json::string(e.what())}}));}
    }
    auto ok=valid==90&&passed==90&&revisionCount==90&&parseFailures.empty()&&violations.empty()&&failures.empty();
    auto result=Json::record({{"schema",Json::string(v2?"hairgpu-formal-window-guard-audit-v2-7032":"hairgpu-formal-window-guard-audit-v1-7031")},{"formalRevision",Json::string(revision)},{"guardRevision",Json::string(guard)},{"status",Json::string(ok?"PASS":"FAIL")},{"expectedRecordCount",Json::number(90)},{"recordCount",Json::number(valid)},{"passCount",Json::number(passed)},{"revisionMatchCount",Json::number(revisionCount)},{"violationCount",Json::number(violations.size())},{"parseFailureCount",Json::number(parseFailures.size())},{"viewerExit92RemainsFatal",Json::boolean(true)},{"failures",Json::list(failures)},{"violations",Json::list(violations)},{"parseFailures",Json::list(parseFailures)}});
    if(v2)result.object["normalShutdownWindowGraceSeconds"]=Json::number(2);return result;
}
int formalFinalGate(const fs::path& input,const std::string& revision){
    if(revision!="70.29"&&revision!="70.30"&&revision!="70.31"&&revision!="70.32")throw std::runtime_error("Unknown formal revision");
    auto session=fs::canonical(input),out=session/L"integrity/final_gate.json";if(fs::exists(out))throw std::runtime_error("Final gate output already exists");
    bool old=revision=="70.29",guarded=revision=="70.31"||revision=="70.32";unsigned total=old?100:90,each=total/2;
    auto sampling=old?"paired-thesis-100-v1":"paired-thesis-90-v1";
    auto schema=old?"hairgpu-thesis-final-gate-v4-reduced":revision=="70.30"?"hairgpu-thesis-final-gate-v5-7030-90run":revision=="70.31"?"hairgpu-thesis-final-gate-v6-7031-90run":"hairgpu-thesis-final-gate-v7-7032-90run";
    std::vector<Json> issues;auto add=[&](bool valid,const char* code){if(!valid)issues.push_back(issue(code));};
    auto result=Json::record({{"schema",Json::string(schema)},{"samplingPolicy",Json::string(sampling)},{"expectedTotalRunCount",Json::number(total)},{"expectedMethodRunCount",Json::number(each)}});
    if(!old){result.object["formalRevision"]=Json::string(revision);result.object["formalSmokeIncluded"]=Json::boolean(false);result.object["fatalIssuePolicy"]=Json::string("nan-inf-crash-input-mismatch-corruption-v1");}
    auto publish=[&](int fail){result.object["status"]=Json::string(issues.empty()?"PASS":"FAIL");result.object["issues"]=Json::list(issues);fs::create_directories(out.parent_path());writeNewJson(out,result);std::cout<<dumpJson(result)<<"\n";return issues.empty()?0:fail;};
    if(guarded){auto audit=formalGuardAudit(session,revision);result.object["formalWindowGuard"]=audit;add(eq(audit,"status","PASS"),"E_FORMAL_WINDOW_GUARD");if(!issues.empty())return publish(2);}
    try{
        auto m=read(session/L"formal_session.json");result.object["sessionId"]=field(m,"sessionId");result.object["formalCommit"]=field(m,"formalCommit");
        std::set<std::string> stages={"Prepare","Asset","Pilot","Quality","Performance","Determinism","Soak","Report","VerifyBranches"};if(old)stages.insert("Smoke");
        for(auto& s:field(m,"completedStages").array)stages.erase(s.scalar);
        add(stages.empty(),"E_STAGES_MISSING");add(hex(str(m,"formalCommit"),40),"E_COMMIT_INVALID");add(eq(m,"branch","main"),"E_BRANCH");if(!old)add(eq(m,"formalRevision",revision.c_str()),"E_REVISION");
        add(yes(m,"sameBinary")&&yes(m,"sameCommit"),"E_COMPARISON_IDENTITY");
        const bool singleImage=eq(m,"executableTopology","single-image-v1");
        if(revision=="70.32"||m.object.count("executableTopology")) {
            add(singleImage,"E_EXECUTABLE_TOPOLOGY");
            add(hex(str(m,"nativeFormalToolSha256"),64)&&lower(str(m,"nativeFormalToolSha256"))==lower(str(m,"viewerSha256")),"E_SINGLE_IMAGE_ROLE_HASH");
        }
        result.object["executableTopology"]=Json::string(singleImage?"single-image-v1":"historical-split-or-unrecorded");
        add(eq(m,"seedAlgorithm","sha256-scenario-physical-input-v2"),"E_SEED_ALGORITHM");add(dumpJson(field(m,"seeds"))=="[1]","E_REDUCED_DESIGN_SEEDS");add(number(m,"repetitions",1),"E_REDUCED_DESIGN_REPETITIONS");add(eq(m,"samplingPolicy",sampling),"E_REDUCED_DESIGN_POLICY");
        add(dumpJson(field(m,"comparisonLabels"))==R"({"B0":"PRE-NOVELTY BASELINE","P":"POST-NOVELTY SG-APT"})","E_METHOD_LABELS");
        auto viewer=fs::path(wide(str(m,"viewerPath")));add(!viewer.empty()&&fs::is_regular_file(viewer),"E_VIEWER_MISSING");
        if(!viewer.empty()&&fs::is_regular_file(viewer))add(sha256File(viewer)==lower(str(m,"viewerSha256")),"E_VIEWER_HASH");
        const bool localResearch=eq(m,"artifactMode","LocalResearch");
        result.object["artifactMode"]=Json::string(localResearch?"LocalResearch":(m.object.count("artifactMode")?str(m,"artifactMode"):"LocalBuild"));
        auto sign=session/L"integrity/formal_signing.json";add(fs::is_regular_file(sign),"E_SIGNING_EVIDENCE_MISSING");
        if(fs::is_regular_file(sign)){
            auto j=read(sign);add(eq(j,"status","PASS"),"E_SIGNING_EVIDENCE_FAILED");add(eq(j,"signatureStatus",localResearch?"NotSigned":"Valid"),"E_VIEWER_SIGNATURE_INVALID");
            add(eq(j,"nativeSelfTest","PASS"),"E_SIGNED_VIEWER_NATIVE_SELFTEST");add(eq(j,"shaderSelfTest","PASS"),"E_SIGNED_VIEWER_SHADER_SELFTEST");add(eq(j,"applicationControlExecutionProbe","PASS"),"E_APP_CONTROL_EXECUTION_PROBE");if(localResearch){
                add(eq(j,"artifactMode","LocalResearch")&&field(j,"hashRecordedAfterSigning").kind==Json::Kind::Bool&&!yes(j,"hashRecordedAfterSigning")&&yes(j,"hashRecordedAfterExecutionProbe"),"E_LOCAL_RESEARCH_EVIDENCE");
            }else add(yes(j,"hashRecordedAfterSigning"),"E_VIEWER_HASH_BEFORE_SIGNING");
            add(hex(str(j,"viewerSha256"),64)&&lower(str(j,"viewerSha256"))==lower(str(m,"viewerSha256")),"E_SIGNING_VIEWER_HASH");
            if(singleImage) add(eq(j,"executableTopology","single-image-v1")&&lower(str(j,"nativeFormalToolSha256"))==lower(str(m,"viewerSha256")),"E_SINGLE_IMAGE_SIGNING_HASH");
            if(localResearch)add(eq(j,"signerThumbprint","")&&eq(m,"viewerSignatureThumbprint",""),"E_LOCAL_RESEARCH_SIGNER");
            else add(hex(str(j,"signerThumbprint"),40)&&lower(str(j,"signerThumbprint"))==lower(str(m,"viewerSignatureThumbprint")),"E_SIGNING_THUMBPRINT");
            add(sha256File(sign)==lower(str(m,"signingEvidenceSha256")),"E_SIGNING_EVIDENCE_HASH");
        }
        if(localResearch)add(field(m,"viewerSigningRequired").kind==Json::Kind::Bool&&!yes(m,"viewerSigningRequired"),"E_LOCAL_RESEARCH_SIGNATURE_REQUIRED");
        else add(yes(m,"viewerSigningRequired"),"E_VIEWER_SIGNING_NOT_REQUIRED");
        add(eq(m,"viewerSignatureStatus",localResearch?"NotSigned":"Valid"),"E_SESSION_VIEWER_SIGNATURE");add(eq(m,"viewerExecutionPolicyProbe","PASS"),"E_SESSION_APP_CONTROL_PROBE");
        auto asset=session/L"asset/frozen_asset_manifest.json";add(fs::is_regular_file(asset),"E_ASSET_MANIFEST_MISSING");
        if(fs::is_regular_file(asset)){
            auto j=read(asset);add(eq(j,"freezeStatus","FROZEN"),"E_ASSET_NOT_FROZEN");
            for(auto kv:std::map<std::string,unsigned>{{"displayStrandCount",100000},{"primaryGuideStrandCount",4000},{"followersPerGuide",24},{"particlesPerGuide",128},{"solverIterations",6},{"groupsPerBlock",32}})add(number(field(j,"generation"),kv.first,kv.second),"E_ASSET_CONTRACT");
            add(sha256File(asset)==lower(str(m,"assetManifestSha256")),"E_ASSET_MANIFEST_HASH");
        }
        auto branches=session/L"integrity/branch_integrity_result.json";add(fs::is_regular_file(branches),"E_BRANCH_RESULT_MISSING");if(fs::is_regular_file(branches)){auto j=read(branches);add(eq(j,"status","PASS")&&yes(j,"branchesUnchanged"),"E_BRANCH_CHANGED");}
        auto hardware=session/L"environment/hardware_profile.json";add(fs::is_regular_file(hardware),"E_HARDWARE_PROFILE_MISSING");if(fs::is_regular_file(hardware)){add(eq(read(hardware),"status","READY"),"E_HARDWARE_PROFILE_NOT_READY");add(sha256File(hardware)==lower(str(m,"hardwareProfileSha256")),"E_HARDWARE_PROFILE_HASH");}
        std::map<std::string,unsigned> expected={{"pilot",10},{"formal",36},{"performance",36},{"determinism",4},{"soak",4}};if(old)expected["smoke"]=10;
        std::map<std::string,unsigned> summaryCounts,runCounts;unsigned b0=0,p=0;
        using Key=std::tuple<std::string,std::string,std::string,std::string>;
        std::map<Key,std::map<std::string,std::pair<std::string,std::string>>> pairs;
        for(auto& file:files(session,L"novelty01_matrix_summary.json")){
            auto s=read(file);auto profile=str(s,"profile");++summaryCounts[profile];add(yes(s,"passed"),"E_MATRIX_FAILED");
            for(auto k:{"scenarioInputParityIssues","seedVariationIssues","determinismIssues"})add(!nonempty(field(s,k)),"E_MATRIX_ISSUES");
            const auto& rows=field(s,"results");unsigned n=static_cast<unsigned>(rows.array.size());runCounts[profile]+=n;
            auto expectedCount=expected.find(profile);add(expectedCount!=expected.end(),"E_MATRIX_PROFILE_UNEXPECTED");
            unsigned cb=0,cp=0;
            for(auto& r:rows.array){
                add(r.kind==Json::Kind::Object&&yes(r,"ok"),"E_MATRIX_FAILED");if(!yes(r,"ok"))continue;
                if(eq(m,"measurementEngine","native-cpp")){
                    auto id=str(r,"caseId");auto name=fs::path(wide(id));add(!id.empty()&&name==name.filename(),"E_NATIVE_CASE_PATH");
                    if(!id.empty()&&name==name.filename())try{verifyNativeFormalCase(file.parent_path()/name,r,m);}catch(const std::exception& ex){auto failure=issue("E_NATIVE_CASE_INTEGRITY");failure.object["caseId"]=Json::string(id);failure.object["message"]=Json::string(ex.what());issues.push_back(failure);}
                }
                auto variant=str(r,"variant");if(variant=="B0"){++cb;++b0;add(yes(field(r,"independentBaselineEvidence"),"baselineContractComplete"),"E_B0_EVIDENCE");}else if(variant=="P"){++cp;++p;}else add(false,"E_MATRIX_METHOD_UNEXPECTED");
                auto h=str(r,"scenarioInputSha256"),ph=str(r,"physicalScenarioInputSha256");add(hex(h,64),"E_SCENARIO_INPUT_HASH_MISSING");add(hex(ph,64),"E_PHYSICAL_INPUT_HASH_MISSING");
                auto key=Key{profile,str(r,"scenario"),str(r,"seed"),str(r,"repetition")};
                add(pairs[key].emplace(variant,std::make_pair(h,ph)).second,"E_DUPLICATE_PAIR");
            }
            if(expectedCount!=expected.end()){auto c=expectedCount->second;add(n==c&&number(s,"runCount",c),"E_MATRIX_RUN_COUNT");add(cb==c/2&&cp==c/2,"E_MATRIX_METHOD_RUN_COUNT");}
        }
        for(auto& kv:expected){add(summaryCounts[kv.first]>0,"E_MATRIX_PROFILES_MISSING");add(summaryCounts[kv.first]==1,"E_MATRIX_PROFILE_SUMMARY_COUNT");}
        add(b0==each&&p==each,"E_METHOD_RUN_BALANCE");add(pairs.size()==each,"E_PAIRED_COUNT");
        for(auto& kv:pairs){auto& v=kv.second;add(v.size()==2&&v.count("B0")&&v.count("P")&&v.at("B0")==v.at("P"),"E_PAIRED_INPUT_MISMATCH");}
        auto counts=[](const std::map<std::string,unsigned>& a){std::map<std::string,Json> j;for(auto kv:a)j[kv.first]=Json::number(kv.second);return Json::record(j);};
        std::vector<Json> seen;for(auto kv:summaryCounts)if(kv.second)seen.push_back(Json::string(kv.first));
        result.object["b0RunCount"]=Json::number(b0);result.object["proposalRunCount"]=Json::number(p);result.object["profileRunCounts"]=counts(runCounts);result.object["profileSummaryCounts"]=counts(summaryCounts);result.object["profilesSeen"]=Json::list(seen);
        auto report=session/L"report/thesis_statistical_report.json";add(fs::is_regular_file(report),"E_REPORT_MISSING");
        if(fs::is_regular_file(report)){
            auto j=read(report);add(number(j,"caseCount",total)&&number(j,"pairedCaseCount",each),"E_NO_PAIRED_RESULTS");
            auto& rows=field(j,"pairedRows");add(rows.kind==Json::Kind::Array&&rows.array.size()==each,"E_PAIRED_COUNT");
            add(str(j,"formalCommit")==str(m,"formalCommit")&&str(j,"sessionId")==str(m,"sessionId"),"E_REPORT_IDENTITY");
            std::set<Key> seenPairs;
            for(auto& r:rows.array){auto key=Key{str(r,"profile"),str(r,"scenario"),str(r,"seed"),str(r,"repetition")};
                auto i=pairs.find(key);bool match=i!=pairs.end()&&i->second.count("B0")&&i->second.at("B0")==std::make_pair(str(r,"scenarioInputSha256"),str(r,"physicalScenarioInputSha256"));
                add(yes(r,"scenarioInputHashMatch")&&yes(r,"physicalScenarioInputHashMatch")&&match&&seenPairs.insert(key).second,"E_PAIRED_INPUT_MISMATCH");
            }
        }
    }catch(const std::exception& e){auto j=issue("E_EVIDENCE_PARSE_OR_IO");j.object["message"]=Json::string(e.what());issues.push_back(j);}
    return publish(1);
}
void formalEvidenceSelfTest(){
    auto root=fs::temp_directory_path()/(L"HairFormalGate_"+std::to_wstring(GetCurrentProcessId())+L"_"+std::to_wstring(GetTickCount64()));
    if(!fs::create_directory(root))throw std::runtime_error("Formal test directory");
    auto need=[](bool b){if(!b)throw std::runtime_error("Formal guard self-test");};
    try{
        auto j=parseJson(R"({"status":"PASS","formalRevision":"70.32","guardRevision":"fixed-client-window-guard-v2","nativeExitCode":0,"effectiveExitCode":0,"violations":[]})");
        for(unsigned i=0;i<90;++i){auto d=root/std::to_wstring(i);fs::create_directory(d);writeNewJson(d/L"formal_window_guard_7032.json",j);}
        need(eq(formalGuardAudit(root,"70.32"),"status","PASS"));auto p=root/L"0/formal_window_guard_7032.json";fs::remove(p);need(eq(formalGuardAudit(root,"70.32"),"status","FAIL"));
        j.object["viewerExitCode"]=Json::number(92);writeNewJson(p,j);need(eq(formalGuardAudit(root,"70.32"),"status","FAIL"));
        fs::remove(p);j.object["viewerExitCode"]=Json::number(0);j.object["violations"]=Json::list({parseJson(R"({"reason":"client-area-changed"})")});writeNewJson(p,j);need(eq(formalGuardAudit(root,"70.32"),"status","FAIL"));
        fs::remove(p);writeNewFile(p,"{");need(eq(formalGuardAudit(root,"70.32"),"status","FAIL"));
        // A self-contained synthetic fixture: exercises original report/gate layout
        // and pair counting. It is not measured evidence; it is removed below.
        auto session=root/L"fixture";fs::create_directories(session/L"integrity");fs::create_directories(session/L"asset");fs::create_directories(session/L"environment");
        auto viewer=session/L"fixture-viewer.bin";writeNewFile(viewer,"synthetic test, not an executable");
        auto viewerHash=sha256File(viewer),commit=std::string(40,'a'),thumb=std::string(40,'b');
        auto sign=parseJson(R"({"status":"PASS","signatureStatus":"Valid","nativeSelfTest":"PASS","shaderSelfTest":"PASS","applicationControlExecutionProbe":"PASS","hashRecordedAfterSigning":true})");
        sign.object["executableTopology"]=Json::string("single-image-v1");sign.object["nativeFormalToolSha256"]=Json::string(viewerHash);
        sign.object["viewerSha256"]=Json::string(viewerHash);sign.object["signerThumbprint"]=Json::string(thumb);
        writeNewJson(session/L"integrity/formal_signing.json",sign);
        writeNewJson(session/L"integrity/branch_integrity_result.json",parseJson(R"({"status":"PASS","branchesUnchanged":true})"));
        writeNewJson(session/L"environment/hardware_profile.json",parseJson(R"({"status":"READY"})"));
        writeNewJson(session/L"asset/frozen_asset_manifest.json",parseJson(R"({"freezeStatus":"FROZEN","generation":{"displayStrandCount":100000,"primaryGuideStrandCount":4000,"followersPerGuide":24,"particlesPerGuide":128,"solverIterations":6,"groupsPerBlock":32}})"));
        auto manifest=parseJson(R"({"sessionId":"SYNTHETIC_CI_ONLY","branch":"main","formalRevision":"70.32","sameBinary":true,"sameCommit":true,"seedAlgorithm":"sha256-scenario-physical-input-v2","seeds":[1],"repetitions":1,"samplingPolicy":"paired-thesis-90-v1","comparisonLabels":{"B0":"PRE-NOVELTY BASELINE","P":"POST-NOVELTY SG-APT"},"viewerSigningRequired":true,"viewerSignatureStatus":"Valid","viewerExecutionPolicyProbe":"PASS","completedStages":["Prepare","Asset","Pilot","Quality","Performance","Determinism","Soak","Report","VerifyBranches"]})");
        for(auto kv:std::map<std::string,std::string>{{"formalCommit",commit},{"viewerPath",utf8(viewer.wstring())},{"viewerSha256",viewerHash},{"viewerSignatureThumbprint",thumb},{"signingEvidenceSha256",sha256File(session/L"integrity/formal_signing.json")},{"assetManifestSha256",sha256File(session/L"asset/frozen_asset_manifest.json")},{"hardwareProfileSha256",sha256File(session/L"environment/hardware_profile.json")}})manifest.object[kv.first]=Json::string(kv.second);
        manifest.object["executableTopology"]=Json::string("single-image-v1");manifest.object["nativeFormalToolSha256"]=Json::string(viewerHash);
        writeNewJson(session/L"formal_session.json",manifest);
        auto goodGuard=parseJson(R"({"status":"PASS","formalRevision":"70.32","guardRevision":"fixed-client-window-guard-v2","viewerExitCode":0,"violations":[]})");
        unsigned run=0;
        for(auto kv:std::map<std::string,unsigned>{{"pilot",10},{"formal",36},{"performance",36},{"determinism",4},{"soak",4}}){
            auto dir=session/wide(kv.first);fs::create_directory(dir);std::vector<Json> rows;
            for(unsigned i=0;i<kv.second/2;++i)for(std::string variant:{"B0","P"}){
                auto id=kv.first+"_"+std::to_string(i)+"_"+variant;auto caseDir=dir/wide(id);fs::create_directory(caseDir);
                auto hash=sha256Bytes(kv.first+std::to_string(i));
                auto row=Json::record({{"caseId",Json::string(id)},{"variant",Json::string(variant)},{"scenario",Json::string("S"+std::to_string(i+1))},{"seed",Json::number(1)},{"repetition",Json::number(1)},{"runOrder",Json::number(++run)},{"ok",Json::boolean(true)},{"scenarioInputSha256",Json::string(hash)},{"physicalScenarioInputSha256",Json::string(hash)}});
                if(variant=="B0")row.object["independentBaselineEvidence"]=parseJson(R"({"baselineContractComplete":true})");
                else row.object["result"]=parseJson(R"({"issues":[{"severity":"quality","code":"E_SYNTHETIC_NONFATAL"}]})");
                rows.push_back(row);
                writeNewFile(caseDir/(wide(id)+L"_frames.csv"),variant=="B0"?"frameMilliseconds,gpuHairMilliseconds\n20,10\n22,12\n":"frameMilliseconds,gpuHairMilliseconds\n10,5\n12,7\n");
                writeNewJson(caseDir/L"formal_window_guard_7032.json",goodGuard);
            }
            writeNewJson(dir/L"novelty01_matrix_summary.json",Json::record({{"profile",Json::string(kv.first)},{"passed",Json::boolean(true)},{"runCount",Json::number(rows.size())},{"results",Json::list(rows)}}));
        }
        need(formalStatisticalReport(session,"70.32")==0);
        auto report=read(session/L"report/thesis_statistical_report.json");
        need(number(report,"caseCount",90)&&number(report,"pairedCaseCount",45)&&number(field(report,"outcomes"),"qualityOutcomeIssueCount",45));
        auto pair=field(report,"pairedRows").array.at(0);
        need(str(pair,"frameMillisecondsB0Median")=="21"&&str(pair,"frameMillisecondsPMedian")=="11");
        need(formalFinalGate(session,"70.32")==0);
        need(eq(read(session/L"integrity/final_gate.json"),"status","PASS"));
        fs::remove(session/L"integrity/final_gate.json");
        manifest.object.erase("executableTopology");fs::remove(session/L"formal_session.json");writeNewJson(session/L"formal_session.json",manifest);
        need(formalFinalGate(session,"70.32")!=0&&eq(read(session/L"integrity/final_gate.json"),"status","FAIL"));
        fs::remove(session/L"integrity/final_gate.json");manifest.object["executableTopology"]=Json::string("single-image-v1");fs::remove(session/L"formal_session.json");writeNewJson(session/L"formal_session.json",manifest);
        fs::remove(viewer);writeNewFile(viewer,"tampered");
        need(formalFinalGate(session,"70.32")!=0&&eq(read(session/L"integrity/final_gate.json"),"status","FAIL"));
    }catch(...){std::error_code ec;fs::remove_all(root,ec);throw;}fs::remove_all(root);
}
}
