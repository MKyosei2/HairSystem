#include "Foundation.h"
#include "ExperimentEntry.h"
#include "FinalDatabase.h"
#include "ExecutionAdmission.h"
#include "ExecutionAdmissionTests.h"
#define WIN32_LEAN_AND_MEAN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <algorithm>
#include <cmath>
#include <iostream>
#include <limits>
#include <stdexcept>

namespace experiment {
namespace {
void check(bool b,const char* message){if(!b)throw std::runtime_error(message);}
template<class F>void rejects(F f,const char* message){bool rejected=false;try{f();}catch(const std::exception&){rejected=true;}check(rejected,message);}
struct TempDir {
    fs::path p;
    TempDir(){
        auto base=fs::temp_directory_path();
        for(unsigned i=0;i<100;++i){
            p=base/(L"HairSystemExperiment_"+std::to_wstring(GetCurrentProcessId())+L"_"+std::to_wstring(GetTickCount64())+L"_"+std::to_wstring(i));
            if(fs::create_directory(p))return;
        }throw std::runtime_error("Could not create self-test temporary directory");
    }
    ~TempDir(){std::error_code ec;fs::remove_all(p,ec);}
};
}
void selfTest(const fs::path& ownExe) {
    check(sha256Bytes("")=="e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855","SHA256 empty");
    check(sha256Bytes("abc")=="ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad","SHA256 abc");
    auto j=parseJson("{\"z\":1.25e-3,\"a\":[true,null,\"\\uD83D\\uDE00\",\"\\n\"]}");
    check(dumpJson(parseJson(dumpJson(j)))==dumpJson(j),"JSON round trip");
    check(j.object.at("a").array.at(2).scalar=="\xf0\x9f\x98\x80","Unicode surrogate");
    rejects([]{parseJson("{\"x\":1,\"x\":2}");},"Duplicate JSON keys");
    rejects([]{parseJson("[01]");},"Leading zero");
    rejects([]{parseJson("\"\\uD800\"");},"Unpaired surrogate");
    rejects([]{parseJson("\"\\x\"");},"Invalid escape");
    rejects([]{parseJson("\""+std::string("\xff")+"\"");},"Invalid UTF8");
    check(parseJsonLines("\xef\xbb\xbf{}\r\n\n[]\n").size()==2,"JSONL BOM and blank lines");
    std::vector<std::vector<std::string>> csv={{"a","b"},{"quoted, field","a\"b"},{"line\r\nnext",""},{""}};
    check(parseCsv(dumpCsv(csv))==csv,"CSV round trip");
    check(parseCsv("a,b,\n").at(0).size()==3,"CSV trailing empty field");
    rejects([]{parseCsv("\"a\"x");},"Invalid CSV quote");
    auto stats=summarize({8,9,10,11,12,13,14,15,17,20,std::numeric_limits<double>::quiet_NaN()},16.6667);
    check(stats.count==10&&std::abs(stats.p95-18.65)<1e-10&&std::abs(stats.overBudgetRate-0.2)<1e-10,"Statistics contract");
    check(summarize({},16.6667).count==0,"Empty statistics");
    TempDir tmp;
    writeNewFile(tmp.p/L"hash.txt","abc");check(sha256File(tmp.p/L"hash.txt")==sha256Bytes("abc"),"File hash");
    rejects([&]{writeNewFile(tmp.p/L"hash.txt","changed");},"Evidence overwrite prevention");
    check(readFile(tmp.p/L"hash.txt")=="abc","Original evidence retained");
    const std::vector<std::wstring> argv={L"",L"a b",L"a\"b",L"C:\\path with spaces\\",L"\u65e5\u672c\u8a9e"};
    std::vector<std::wstring> args={L"--test-child-echo"};args.insert(args.end(),argv.begin(),argv.end());
    auto good=runProcess({ownExe,tmp.p,tmp.p/L"echo",args,10000});
    check(good.exitCode==0&&!good.timedOut,"Child echo exit");
    auto echoed=parseJson(readFile(tmp.p/L"echo"/L"stdout.log"));
    check(echoed.kind==Json::Kind::Array&&echoed.array.size()==argv.size(),"Argument count");
    for(std::size_t i=0;i<argv.size();++i)check(echoed.array[i].scalar==utf8(argv[i]),"Argument round trip");
    check(readFile(tmp.p/L"echo"/L"stderr.log")=="child-stderr\n"||readFile(tmp.p/L"echo"/L"stderr.log")=="child-stderr\r\n","Separate stderr");
    auto bad=runProcess({ownExe,tmp.p,tmp.p/L"failure",{L"--test-child-fail"},10000});
    check(bad.exitCode==92&&!bad.timedOut,"Native exit 92 preserved");
    auto slow=runProcess({ownExe,tmp.p,tmp.p/L"timeout",{L"--test-child-sleep"},200});
    check(slow.timedOut&&slow.exitCode==124,"Timeout termination");
    check(parseJson(readFile(tmp.p/L"timeout"/L"process.json")).object.at("status").scalar=="TIMEOUT","Timeout evidence");
    // Isolate only the child environment; a stale mixed-case HAIRGPU variable
    // from the parent must never leak into a case.
    check(SetEnvironmentVariableW(L"hairgpu_test_stale",L"parent")!=FALSE,"Set parent test env");
    ProcessSpec envSpec{ownExe,tmp.p,tmp.p/L"env",{L"--test-child-environment"},10000};
    envSpec.isolateHairGpuEnvironment=true;
    envSpec.environment.emplace(L"HAIRGPU_TEST_VALUE",L"\u65e5\u672c");
    auto envRun=runProcess(envSpec);
    check(envRun.exitCode==0,"Isolated child env");
    auto env=parseJson(readFile(tmp.p/L"env"/L"stdout.log"));
    check(env.object.at("stale").kind==Json::Kind::Null&&env.object.at("value").scalar=="\xe6\x97\xa5\xe6\x9c\xac","Child environment isolation");
    wchar_t parentValue[32]{};
    check(GetEnvironmentVariableW(L"HAIRGPU_TEST_STALE",parentValue,32)==6&&std::wstring(parentValue)==L"parent","Parent environment unchanged");
    SetEnvironmentVariableW(L"hairgpu_test_stale",nullptr);
    ProcessSpec guarded{ownExe,tmp.p,tmp.p/L"guard_no_window",{L"--test-child-echo"},10000};
    guarded.guardWindow=true;
    auto noWindow=runProcess(guarded);
    check(noWindow.nativeExitCode==0&&noWindow.exitCode==96&&!noWindow.guardPassed,"Missing window must fail closed");
    guarded.evidenceDirectory=tmp.p/L"guard_exit92";guarded.arguments={L"--test-child-fail"};
    auto native92=runProcess(guarded);
    check(native92.nativeExitCode==92&&native92.exitCode==92,"Guard must preserve native failure");
    matrixSelfTest();
    legacySuitePlanSelfTest();
    seededInputSelfTest();
    runtimeSelfTest();
    visualSelfTest();
    reportingSelfTest();
    formalEvidenceSelfTest();
    trajectorySelfTest();
    extendedAnalysisSelfTest();
    legacyUtilitiesSelfTest();
    exploratorySelfTest();
    bundleLockSelfTest();
    preparationSelfTest();
    formalAssetSelfTest();
    preflightSelfTest();
    hypothesisSelfTest();
    practicalReportSelfTest();
    legacyNoveltySelfTest();
    legacyOrchestratorSelfTest();
    readinessSelfTest();
    step0SelfTest();
    diagnosticSelfTest();
    assetBindingSelfTest();
    localDebugSelfTest(ownExe);
    proxyResearchSelfTest();
    formalOutcomeSelfTest();
    formalWindowGuardSelfTest();
    completionGateSelfTest();
    legacyGateSelfTest();
    preNoveltySelfTest();
    finalEvidenceSelfTest();
    std::cout<<"FOUNDATION_SELF_TEST: PASS\n";
}
}
bool experiment::isExperimentCommand(std::wstring_view command) noexcept {
    // Exact command names only; Viewer options are not consumed by the tool.
    static constexpr std::wstring_view commands[] = {
        L"--archive-development",
        L"--audit-static-classification",
        L"--audit-telemetry",
        L"--branch-context",
        L"--branch-context-self-test",
        L"--bundle-lock",
        L"--capture-development-matrix",
        L"--capture-development-qualification",
        L"--check-development-ready",
        L"--compare-trajectory",
        L"--completion-gate",
        L"--core-eval",
        L"--core-eval-config",
        L"--decision-audit",
        L"--diagnostic-plan",
        L"--diagnostic-run",
        L"--execution-admission-check-signature",
        L"--execution-admission-self-test",
        L"--exploratory-asset",
        L"--exploratory-plan",
        L"--exploratory-run",
        L"--export-native-formal-database",
        L"--extended-analysis",
        L"--final-database-scale-self-test",
        L"--final-database-self-test",
        L"--final-evidence",
        L"--final-workbook",
        L"--formal-final-gate",
        L"--formal-outcome-policy",
        L"--formal-report",
        L"--freeze-formal-asset",
        L"--generate-650",
        L"--generate-650-config",
        L"--generate-final5",
        L"--hypothesis-gate",
        L"--legacy-gate-aliases",
        L"--legacy-gate-replay",
        L"--legacy-matrix-order",
        L"--legacy-novelty-suite",
        L"--legacy-practical-matrix",
        L"--legacy-suite-case-plan",
        L"--local-debug-report",
        L"--materialize-inputs",
        L"--matrix-plan",
        L"--method-settings",
        L"--monitor-formal-window",
        L"--naming-audit",
        L"--native-formal-matrix",
        L"--native-practical-matrix",
        L"--native-formal-plan",
        L"--native-formal-plan-self-test",
        L"--new-development-session",
        L"--novelty-gate",
        L"--novelty-report",
        L"--owner-source-archive",
        L"--phase-export",
        L"--phase1-run",
        L"--practical-report",
        L"--preflight",
        L"--prenovelty-aggregate",
        L"--prepare-development",
        L"--proxy-database-self-test",
        L"--qualification-plan",
        L"--readiness",
        L"--report-development-matrix",
        L"--research-proxy-run",
        L"--resource-audit",
        L"--run-development-case",
        L"--seeded-events",
        L"--seeded-timeline",
        L"--self-test",
        L"--sha256",
        L"--shader-tree-sha256",
        L"--source-contract-tests",
        L"--startup-test",
        L"--step0-aggregate",
        L"--step0-validate",
        L"--test-child-echo",
        L"--test-child-environment",
        L"--test-child-fail",
        L"--test-child-process",
        L"--test-child-sleep",
        L"--test-session-duplicate",
        L"--validate-json",
        L"--verify-completed-native-stage",
        L"--verify-development-host",
        L"--verify-formal-asset",
        L"--verify-native-qualification",
        L"--visual-metrics",
        L"--workbook-scale-self-test",
        L"--experiment-image-info",
    };
    for (auto candidate : commands) if (candidate == command) return true;
    return false;
}
int experiment::runCommandLine(int argc,wchar_t** argv) {
    using namespace experiment;
    try {
        const auto command=argc>1?std::wstring_view(argv[1]):std::wstring_view{};
        if(command==L"--experiment-image-info"){
            if(argc!=2)throw std::runtime_error("experiment-image-info takes no arguments");
#ifdef HAIRGPU_FORMAL_SINGLE_IMAGE
            constexpr bool formalBuild=true;
#else
            constexpr bool formalBuild=false;
#endif
            std::cout<<dumpJson(Json::record({{"schema",Json::string("hairsystem-single-image-v1")},{"executableTopology",Json::string("single-image-v1")},{"formalBuild",Json::boolean(formalBuild)}}))<<"\n";return 0;
        }
#ifndef HAIRGPU_FORMAL_SINGLE_IMAGE
        if(command==L"--native-formal-matrix"||command==L"--native-practical-matrix"||command==L"--freeze-formal-asset")
            throw std::runtime_error("FORMAL_SINGLE_IMAGE_BUILD_REQUIRED");
#endif
        if((argc==2||argc==3)&&std::wstring_view(argv[1])==L"--execution-admission-self-test"){
            std::wstring exe(32768,L'\0');DWORD n=GetModuleFileNameW(nullptr,exe.data(),static_cast<DWORD>(exe.size()));
            if(!n||n>=exe.size())throw std::runtime_error("Cannot locate current executable");exe.resize(n);
            return executionAdmissionSelfTest(exe,argc==3?fs::path(argv[2]):fs::path{});
        }
        if((argc==4||argc==5)&&std::wstring_view(argv[1])==L"--execution-admission-check-signature"){
            std::cout<<dumpJson(verifyExecutionAdmissionSignature(argv[2],utf8(argv[3]),argc==5?utf8(argv[4]):std::string{}))<<"\n";return 0;
        }
        if(argc==2&&std::wstring_view(argv[1])==L"--self-test"){
            std::wstring exe(32768,L'\0');DWORD n=GetModuleFileNameW(nullptr,exe.data(),static_cast<DWORD>(exe.size()));
            if(!n||n>=exe.size())throw std::runtime_error("Cannot locate current executable");exe.resize(n);selfTest(exe);return 0;
        }
        if(argc>=3&&std::wstring_view(argv[1])==L"--test-child-process"){
            auto mode=std::wstring_view(argv[2]);if(mode!=L"ok"&&mode!=L"fail"&&mode!=L"timeout")throw std::runtime_error("Unknown child fixture mode");
            std::vector<Json> args;for(int i=3;i<argc;++i)args.push_back(Json::string(utf8(argv[i])));
            std::cout<<dumpJson(Json::list(std::move(args)))<<std::flush;std::cerr<<"warning on stderr"<<std::flush;
            if(mode==L"timeout")Sleep(30000);return mode==L"fail"?9:0;
        }
        if(argc>=2&&std::wstring_view(argv[1])==L"--test-child-echo"){
            std::vector<Json> args;for(int i=2;i<argc;++i)args.push_back(Json::string(utf8(argv[i])));
            std::cout<<dumpJson(Json::list(std::move(args)))<<"\n";std::cerr<<"child-stderr\n";return 0;
        }
        if(argc==2&&std::wstring_view(argv[1])==L"--test-child-environment"){
            auto get=[](const wchar_t* key){
                wchar_t buf[256]{};DWORD n=GetEnvironmentVariableW(key,buf,256);
                if(!n)return Json{};
                if(n>=256)throw std::runtime_error("Test environment overflow");
                return Json::string(utf8(std::wstring_view(buf,n)));
            };
            std::cout<<dumpJson(Json::record({{"stale",get(L"HAIRGPU_TEST_STALE")},{"value",get(L"HAIRGPU_TEST_VALUE")}}))<<"\n";return 0;
        }
        if(argc==2&&std::wstring_view(argv[1])==L"--test-child-fail")return 92;
        if(argc==2&&std::wstring_view(argv[1])==L"--test-child-sleep"){Sleep(10000);return 0;}
        if(argc==6&&std::wstring_view(argv[1])==L"--monitor-formal-window"){
            std::wstring s=argv[2];if(s.empty()||s.size()>10||s.find_first_not_of(L"0123456789")!=std::wstring::npos)throw std::runtime_error("Invalid Viewer PID");
            auto pid=std::stoull(s);if(!pid||pid>0xffffffffull)throw std::runtime_error("Invalid Viewer PID");
            return monitorFormalWindow(static_cast<std::uint32_t>(pid),argv[3],argv[4],utf8(argv[5]));
        }
        if(argc==3&&std::wstring_view(argv[1])==L"--sha256"){std::cout<<sha256File(argv[2])<<"\n";return 0;}
        if(argc==3&&std::wstring_view(argv[1])==L"--validate-json"){(void)parseJson(readFile(argv[2]));std::cout<<"JSON_VALID\n";return 0;}
        if(argc>=2&&std::wstring_view(argv[1])==L"--prepare-development"){
            if(argc!=11)throw std::runtime_error("prepare-development expects 9 arguments; received "+std::to_string(argc-2));
            PrepareSpec spec;
            spec.outputRoot=argv[2];spec.id=argv[3];spec.repo=argv[4];spec.git=argv[5];
            spec.msbuild=argv[6];spec.nvidia=argv[7];spec.powershell=argv[8];spec.signingThumbprint=argv[9];
            spec.expectedCommit=utf8(argv[10]);
            prepareDevelopment(spec);
            std::cout<<"DEVELOPMENT_ASSET_READY (Qualification NOT RUN, formalEvidence=false)\n";return 0;
        }
        if(argc>=2&&std::wstring_view(argv[1])==L"--test-session-duplicate"){
            if(argc!=7)throw std::runtime_error("test-session-duplicate expects OUTPUT ID REPO GIT_EXE EXPECTED_COMMIT");
            const fs::path manifest=fs::path(argv[2])/argv[3]/L"session.json";
            const auto original=sha256File(manifest);
            bool rejected=false;
            try{createDevelopmentSession(argv[2],argv[3],argv[4],argv[5],utf8(argv[6]));}
            catch(const std::exception& e){
                if(std::string(e.what())!="Session already exists")throw;
                rejected=true;
            }
            if(!rejected||sha256File(manifest)!=original)throw std::runtime_error("Duplicate session test failed");
            std::cout<<"DUPLICATE_SESSION_REJECTION: PASS\n";return 0;
        }
        if(argc>=2&&std::wstring_view(argv[1])==L"--seeded-events"){
            if(argc!=7)throw std::runtime_error("seeded-events expects SCENARIO SEED WARMUP MEASUREMENT DURATION");
            auto n=[](const wchar_t* p){std::wstring s(p);if(s.empty()||s.size()>7||s.find_first_not_of(L"0123456789")!=std::wstring::npos)throw std::runtime_error("Invalid seed/frame argument");return static_cast<unsigned>(std::stoul(s));};
            std::cout<<dumpJson(seededEvents(utf8(argv[2]),n(argv[3]),n(argv[4]),n(argv[5]),n(argv[6])))<<"\n";return 0;
        }
        if(argc>=2&&std::wstring_view(argv[1])==L"--seeded-timeline"){
            if(argc!=8)throw std::runtime_error("seeded-timeline expects REPO SCENARIO SEED WARMUP MEASUREMENT OUTPUT");
            auto uintArg=[](const wchar_t* p){
                std::wstring s(p);if(s.empty()||s.size()>7||s.find_first_not_of(L"0123456789")!=std::wstring::npos)throw std::runtime_error("Invalid unsigned integer argument");
                return static_cast<unsigned>(std::stoul(s));
            };
            auto timeline=seededTimeline(argv[2],utf8(argv[3]),uintArg(argv[4]),uintArg(argv[5]),uintArg(argv[6]));
            writeNewFile(argv[7],dumpJson(timeline)+"\n");return 0;
        }
        if(argc>=2&&std::wstring_view(argv[1])==L"--materialize-inputs"){
            if(argc!=5&&argc!=6)throw std::runtime_error("materialize-inputs expects REPO OUTPUT formal|qualification [thermalCycles]");
            const std::wstring_view mode=argv[4];
            if(mode!=L"formal"&&mode!=L"qualification")throw std::runtime_error("Invalid input plan mode");
            unsigned cycles=3;
            if(argc==6){
                if(mode!=L"qualification"||std::wstring_view(argv[5]).size()!=1||argv[5][0]<L'1'||argv[5][0]>L'3')throw std::runtime_error("thermalCycles must be 1..3 for qualification");
                cycles=static_cast<unsigned>(argv[5][0]-L'0');
            }
            materializeDevelopmentInputs(argv[2],argv[3],mode==L"qualification",cycles);
            std::cout<<"DEVELOPMENT_INPUTS_MATERIALIZED (execution disabled)\n";return 0;
        }
        if(argc==3&&(std::wstring_view(argv[1])==L"--generate-650-config"||std::wstring_view(argv[1])==L"--generate-final5"||std::wstring_view(argv[1])==L"--core-eval-config")){
            auto input=parseJson(readFile(argv[2]));auto op=std::wstring_view(argv[1]);
            if(op==L"--core-eval-config")coreEvaluation(input);else writeLegacyMatrix(op==L"--generate-final5",input);
            return 0;
        }
        if(argc==5&&std::wstring_view(argv[1])==L"--generate-650"){
            writeLegacyMatrix(false,Json::record({{"out_jsonl",Json::string(utf8(argv[2]))},{"out_suite",Json::string(utf8(argv[3]))},{"viewer_exe",Json::string(utf8(argv[4]))}}));return 0;
        }
        if(argc==7&&std::wstring_view(argv[1])==L"--core-eval"){
            coreEvaluation(Json::record({{"cli",Json::string(utf8(argv[2]))},{"input",Json::string(utf8(argv[3]))},{"teacher_dir",Json::string(utf8(argv[4]))},{"bundle_dir",Json::string(utf8(argv[5]))},{"output_dir",Json::string(utf8(argv[6]))}}));return 0;
        }
        if(argc==4&&(std::wstring_view(argv[1])==L"--extended-analysis"||std::wstring_view(argv[1])==L"--exploratory-asset")){
            auto input=parseJson(readFile(argv[3]));auto operation=utf8(argv[2]);
            auto result=std::wstring_view(argv[1])==L"--extended-analysis"?extendedAnalysis(operation,input):exploratoryOperation(operation,input);
            std::cout<<dumpJson(result)<<"\n";return 0;
        }
        if(argc>=2&&(std::wstring_view(argv[1])==L"--compare-trajectory"||std::wstring_view(argv[1])==L"--audit-static-classification")){
            const bool cert=std::wstring_view(argv[1])==L"--audit-static-classification";
            if(argc!=(cert?8:7))throw std::runtime_error("Invalid trajectory argument count");
            auto uintArg=[](const wchar_t* p){std::wstring s(p);if(s.empty()||s.find_first_not_of(L"0123456789")!=std::wstring::npos)throw std::runtime_error("Invalid frame");return std::stoull(s);};
            auto decimal=[](const wchar_t* p){std::wstring s(p);std::size_t n=0;double d=std::stod(s,&n);if(n!=s.size())throw std::runtime_error("Invalid decimal");return d;};
            auto r=cert?auditStaticClassification(argv[2],argv[3],argv[4],uintArg(argv[5]),uintArg(argv[6]),decimal(argv[7])):
                compareTrajectories(argv[2],argv[3],uintArg(argv[4]),uintArg(argv[5]),decimal(argv[6]));
            std::cout<<dumpJson(r)<<"\n";return 0;
        }
        if(argc>=2&&std::wstring_view(argv[1])==L"--bundle-lock"){
            if(argc!=7)throw std::runtime_error("bundle-lock expects BUNDLE CONFIG REPO GIT_EXE ensure|refreeze");
            std::wstring_view mode=argv[6];if(mode!=L"ensure"&&mode!=L"refreeze")throw std::runtime_error("Invalid lock mode");
            bundleLock(argv[2],argv[3],argv[4],argv[5],mode==L"refreeze");return 0;
        }
        if(argc>=2&&std::wstring_view(argv[1])==L"--startup-test"){
            if(argc!=8)throw std::runtime_error("startup-test expects VIEWER REPORT REPETITIONS STARTUP_MS RUN_MS SHUTDOWN_MS");
            auto n=[](const wchar_t* p){std::wstring s(p);if(s.empty()||s.find_first_not_of(L"0123456789")!=std::wstring::npos)throw std::runtime_error("Invalid startup test number");auto v=std::stoull(s);if(v==0||v>3600000)throw std::runtime_error("Startup test number out of range");return static_cast<unsigned>(v);};
            return startupTest(argv[2],argv[3],n(argv[4]),n(argv[5]),n(argv[6]),n(argv[7]));
        }
        if(argc==3&&(std::wstring_view(argv[1])==L"--phase1-run"||std::wstring_view(argv[1])==L"--research-proxy-run"))
            return proxyPipeline(parseJson(readFile(argv[2])),std::wstring_view(argv[1])==L"--research-proxy-run");
        if(argc==4&&std::wstring_view(argv[1])==L"--final-evidence")return finalEvidenceReport(argv[2],argv[3]);
        if(argc==9&&std::wstring_view(argv[1])==L"--prenovelty-aggregate"){
            auto mode=utf8(argv[8]);if(mode!="v1"&&mode!="v2")throw std::runtime_error("Invalid PreNovelty archive version");
            return preNoveltyAggregate(argv[2],argv[3],argv[4],argv[5],argv[6],static_cast<unsigned>(std::stoul(argv[7])),mode=="v2");
        }
        if(argc==3&&std::wstring_view(argv[1])==L"--legacy-gate-aliases"){std::cout<<dumpJson(legacyGateAliases(parseJson(readFile(argv[2]))))<<"\n";return 0;}
        if(argc==4&&std::wstring_view(argv[1])==L"--legacy-gate-replay"){std::cout<<dumpJson(legacyGateReplay(parseJson(readFile(argv[2])),argv[3]))<<"\n";return 0;}
        if(argc==5&&std::wstring_view(argv[1])==L"--completion-gate")return completionGate(argv[2],argv[3],utf8(argv[4]));
        if(argc==5&&std::wstring_view(argv[1])==L"--export-native-formal-database"){exportNativeFormalDatabase(argv[2],argv[3],argv[4]);return 0;}
        if(argc==3&&std::wstring_view(argv[1])==L"--workbook-scale-self-test"){workbookScaleSelfTest(argv[2]);return 0;}
        if(argc==4&&std::wstring_view(argv[1])==L"--final-database-scale-self-test"){finalDatabaseScaleSelfTest(argv[2],argv[3]);return 0;}
        if(argc==4&&std::wstring_view(argv[1])==L"--final-database-self-test"){finalDatabaseSelfTest(argv[2],argv[3]);return 0;}
        if(argc==4&&std::wstring_view(argv[1])==L"--final-workbook"){finalWorkbookExport(argv[2],argv[3]);return 0;}
        if(argc==4&&std::wstring_view(argv[1])==L"--formal-outcome-policy"){std::cout<<dumpJson(formalOutcomePolicy(parseJson(readFile(argv[2])),utf8(argv[3])))<<"\n";return 0;}
        if(argc==4&&std::wstring_view(argv[1])==L"--phase-export"){phaseWorkbookExport(argv[2],argv[3]);return 0;}
        if(argc==4&&std::wstring_view(argv[1])==L"--proxy-database-self-test"){proxyDatabaseSelfTest(argv[2],argv[3]);return 0;}
        if(argc>=2&&std::wstring_view(argv[1])==L"--local-debug-report"){
            std::map<std::wstring,std::wstring> opts;std::vector<std::wstring> flags;
            for(int i=2;i<argc;++i){std::wstring k=argv[i];if(k==L"--recover-partial"||k==L"--auto-commit"||k==L"--push"){if(std::find(flags.begin(),flags.end(),k)!=flags.end())throw std::runtime_error("Duplicate flag");flags.push_back(k);}
                else if(k==L"--repo-root"||k==L"--run-dir"||k==L"--run-name"||k==L"--viewer-exit-code"||k==L"--watch-pid"||k==L"--watch-timeout-seconds"){if(i+1>=argc||!opts.emplace(k,argv[++i]).second)throw std::runtime_error("Missing or duplicate option");}else throw std::runtime_error("Unknown local-debug option");}
            auto has=[&](const wchar_t* k){return std::find(flags.begin(),flags.end(),k)!=flags.end();};
            auto n=[&](const wchar_t* k){auto it=opts.find(k);if(it==opts.end())return 0u;auto& v=it->second;if(v.empty()||v.find_first_not_of(L"0123456789")!=std::wstring::npos)throw std::runtime_error("Invalid numeric local-debug option");auto x=std::stoull(v);if(x>0xffffffffull)throw std::runtime_error("Local-debug integer overflow");return static_cast<unsigned>(x);};
            return localDebugReport(opts.at(L"--repo-root"),opts.at(L"--run-dir"),utf8(opts.at(L"--run-name")),static_cast<int>(n(L"--viewer-exit-code")),has(L"--recover-partial"),has(L"--auto-commit"),has(L"--push"),n(L"--watch-pid"),n(L"--watch-timeout-seconds"));
        }
        if(argc==5&&std::wstring_view(argv[1])==L"--owner-source-archive"){ownerSourceArchive(argv[2],argv[3],argv[4]);return 0;}
        if(argc==4&&std::wstring_view(argv[1])==L"--diagnostic-plan"){std::cout<<dumpJson(diagnosticPlan(utf8(argv[2]),utf8(argv[3])))<<"\n";return 0;}
        if(argc==3&&std::wstring_view(argv[1])==L"--exploratory-plan"){std::cout<<dumpJson(exploratoryPlan(utf8(argv[2])))<<"\n";return 0;}
        if(argc==3&&(std::wstring_view(argv[1])==L"--diagnostic-run"||std::wstring_view(argv[1])==L"--exploratory-run"))return diagnosticRun(parseJson(readFile(argv[2])),std::wstring_view(argv[1])==L"--exploratory-run");
        if(argc==5&&std::wstring_view(argv[1])==L"--step0-validate"){
            std::wstring n=argv[3];if(n.empty()||n.find_first_not_of(L"0123456789")!=std::wstring::npos)throw std::runtime_error("Invalid minimum frames");auto v=std::stoull(n);if(!v||v>10000000)throw std::runtime_error("Invalid minimum frames");
            return step0Validate(argv[2],static_cast<unsigned>(v),utf8(argv[4]));
        }
        if(argc==4&&std::wstring_view(argv[1])==L"--step0-aggregate")return step0Aggregate(argv[2],argv[3]);
        if(argc==9&&std::wstring_view(argv[1])==L"--readiness"){
            auto parse=[](const wchar_t* p){std::wstring s=p;if(s.empty()||s.find_first_not_of(L"0123456789")!=std::wstring::npos)throw std::runtime_error("Invalid readiness integer");auto n=std::stoull(s);if(n>3600)throw std::runtime_error("Readiness limit exceeded");return static_cast<unsigned>(n);};
            return nativeReadiness(argv[2],argv[3],argv[4],argv[5],utf8(argv[6]),parse(argv[7]),parse(argv[8]));
        }
        if(argc==3&&(std::wstring_view(argv[1])==L"--legacy-novelty-suite"||std::wstring_view(argv[1])==L"--legacy-practical-matrix")){
            return legacyMatrixOrchestrator(parseJson(readFile(argv[2])),std::wstring_view(argv[1])==L"--legacy-practical-matrix");
        }
        if(argc==3&&std::wstring_view(argv[1])==L"--novelty-report"){return legacyNoveltyReport(parseJson(readFile(argv[2])));}
        if(argc==5&&std::wstring_view(argv[1])==L"--novelty-gate"){
            std::wstring_view m=argv[4];if(m!=L"strict"&&m!=L"diagnostic")throw std::runtime_error("Invalid novelty gate mode");
            return legacyNoveltyGate(argv[2],argv[3],m==L"diagnostic");
        }
        if(argc==5&&std::wstring_view(argv[1])==L"--practical-report"){
            std::wstring s=argv[4];if(s.empty()||s.find_first_not_of(L"0123456789")!=std::wstring::npos)throw std::runtime_error("Invalid edit window");
            auto n=std::stoull(s);if(n>1000000)throw std::runtime_error("Edit window too large");
            return practicalReport(argv[2],argv[3],static_cast<unsigned>(n));
        }
        if(argc==3&&std::wstring_view(argv[1])==L"--hypothesis-gate"){std::cout<<dumpJson(hypothesisGate(parseJson(readFile(argv[2]))))<<"\n";return 0;}
        if(argc==3&&std::wstring_view(argv[1])==L"--branch-context-self-test"){branchContextSelfTest(argv[2]);std::cout<<"BRANCH_CONTEXT_PASS\n";return 0;}
        if(argc>=2&&std::wstring_view(argv[1])==L"--branch-context"){
            if(argc!=8)throw std::runtime_error("branch-context expects REPO GIT CONFIG OUTPUT|- ENV_FILE named|diagnostic");
            std::wstring_view mode=argv[7];if(mode!=L"named"&&mode!=L"diagnostic")throw std::runtime_error("Invalid branch mode");
            auto r=materializeBranchContext(argv[2],argv[3],argv[4],std::wstring_view(argv[5])==L"-"?fs::path{}:fs::path(argv[5]),argv[6],mode==L"diagnostic");
            std::cout<<dumpJson(r)<<"\n";return 0;
        }
        if(argc>=2&&std::wstring_view(argv[1])==L"--preflight"){
            if(argc!=6&&argc!=7)throw std::runtime_error("preflight expects REPO OUTPUT required|optional clean|allow [TELEMETRY]");
            std::wstring_view fx=argv[4],cl=argv[5];if((fx!=L"required"&&fx!=L"optional")||(cl!=L"clean"&&cl!=L"allow"))throw std::runtime_error("Invalid preflight options");
            auto j=nativePreflight(argv[2],fx==L"required",cl==L"clean",argc==7?fs::path(argv[6]):fs::path{});
            if(std::wstring_view(argv[3])!=L"-"){auto p=fs::absolute(argv[3]);fs::create_directories(p.parent_path());writeNewJson(p,j);}
            std::cout<<dumpJson(j)<<"\n";return j.object.at("passed").scalar=="true"?0:1;
        }
        if(argc>=2&&std::wstring_view(argv[1])==L"--verify-formal-asset"){
            if(argc!=3&&argc!=4)throw std::runtime_error("verify-formal-asset expects BUNDLE [VIEWER]");
            verifyFormalAsset(argv[2],argc==4?fs::path(argv[3]):fs::path{});std::cout<<"FROZEN_BUNDLE_VERIFIED\n";return 0;
        }
        if(argc>=2&&std::wstring_view(argv[1])==L"--freeze-formal-asset"){
            if(argc!=9&&argc!=12)throw std::runtime_error("freeze-formal-asset expects TEMPLATE BUNDLE VIEWER REPO GIT OPERATOR create|refreeze [ASSET TOPOLOGY SETTINGS]");
            std::wstring_view mode=argv[8];if(mode!=L"create"&&mode!=L"refreeze")throw std::runtime_error("Invalid freeze mode");
            std::vector<fs::path> manual;if(argc==12)for(int i=9;i<12;++i)manual.emplace_back(argv[i]);
            freezeFormalAsset(argv[2],argv[3],argv[4],argv[5],argv[6],utf8(argv[7]),mode==L"refreeze",manual);std::cout<<"FROZEN_BUNDLE_VERIFIED\n";return 0;
        }
        if(argc==4&&(std::wstring_view(argv[1])==L"--formal-report"||std::wstring_view(argv[1])==L"--formal-final-gate")){
            auto revision=utf8(argv[3]);
            return std::wstring_view(argv[1])==L"--formal-report"?formalStatisticalReport(argv[2],revision):formalFinalGate(argv[2],revision);
        }
        if(argc==3&&std::wstring_view(argv[1])==L"--source-contract-tests"){
            sourceContractTests(argv[2]);preNoveltySourceContracts(argv[2]);extendedSourceContracts(argv[2]);migratedPhysicsTests(argv[2]);shaderSafetyContracts(argv[2]);std::cout<<"SOURCE_CONTRACT_TESTS: PASS\n";return 0;
        }
        if(argc==3&&std::wstring_view(argv[1])==L"--naming-audit"){
            auto report=namingAudit(argv[2]);std::cout<<dumpJson(report)<<"\n";
            return report.object.at("passed").scalar=="true"?0:1;
        }
        if(argc>=2&&std::wstring_view(argv[1])==L"--resource-audit"){
            if(argc!=4&&argc!=5)throw std::runtime_error("resource-audit expects REPO OUTPUT [--strict]");
            if(argc==5&&std::wstring_view(argv[4])!=L"--strict")throw std::runtime_error("Invalid resource option");
            auto report=resourceEstimate(argv[2]);writeNewJson(argv[3],report);
            std::cout<<dumpJson(report.object.at("totals"))<<"\n";
            return argc==5&&report.object.at("gtx1660SixGiBBudgetPassed").scalar!="true"?2:0;
        }
        if(argc>=2&&std::wstring_view(argv[1])==L"--decision-audit"){
            if(argc!=4&&argc!=6)throw std::runtime_error("decision-audit expects JSONL OUTPUT [START STOP]");
            auto parse=[](const wchar_t* raw){std::wstring s(raw);if(s.empty()||s.find_first_not_of(L"0123456789")!=std::wstring::npos)throw std::runtime_error("Invalid frame range");return std::stoull(s);};
            auto start=argc==6?parse(argv[4]):0ull,stop=argc==6?parse(argv[5]):0ull;
            auto r=auditDecisionLog(argv[2],start,stop,argc==6);
            writeNewJson(argv[3],r);return r.object.at("status").scalar=="OBSERVED"?0:2;
        }
        if(argc==6&&std::wstring_view(argv[1])==L"--verify-development-host"){
            verifyDevelopmentHost(argv[2],argv[3],argv[4],utf8(argv[5]));return 0;
        }
        if(argc==4&&std::wstring_view(argv[1])==L"--check-development-ready"){
            std::cout<<dumpJson(checkDevelopmentReady(argv[2],argv[3]))<<"\n";return 0;
        }
        if(argc>=2&&std::wstring_view(argv[1])==L"--capture-development-matrix"){
            if(argc!=5)throw std::runtime_error("capture-development-matrix expects REPO SESSION GIT_EXE");
            captureDevelopmentMatrix(argv[2],argv[3],argv[4]);return 0;
        }
        if(argc>=2&&std::wstring_view(argv[1])==L"--report-development-matrix"){
            if(argc!=5)throw std::runtime_error("report-development-matrix expects REPO SESSION OUTPUT");
            reportDevelopmentMatrix(argv[2],argv[3],argv[4]);return 0;
        }
        if(argc>=2&&std::wstring_view(argv[1])==L"--archive-development"){
            if(argc!=5)throw std::runtime_error("archive-development expects SESSION OUTPUT_DIR TAR_EXE");
            archiveDevelopmentSession(argv[2],argv[3],argv[4]);return 0;
        }
        if(argc>=2&&std::wstring_view(argv[1])==L"--visual-metrics"){
            if(argc!=3&&argc!=4)throw std::runtime_error("visual-metrics expects BMP [MAX_AXIS_SAMPLES]");
            unsigned axis=256;
            if(argc==4){std::wstring s=argv[3];if(s.empty()||s.size()>5||s.find_first_not_of(L"0123456789")!=std::wstring::npos)throw std::runtime_error("Invalid sample limit");axis=static_cast<unsigned>(std::stoul(s));}
            std::cout<<dumpJson(analyzeVisualBmp(argv[2],axis))<<"\n";return 0;
        }
        if(argc>=2&&std::wstring_view(argv[1])==L"--capture-development-qualification"){
            if(argc!=6)throw std::runtime_error("capture-development-qualification expects REPO SESSION GIT_EXE NVIDIA_SMI_EXE");
            captureDevelopmentQualification(argv[2],argv[3],argv[4],argv[5]);
            std::cout<<"DEVELOPMENT_QUALIFICATION_CAPTURED (full validation pending)\n";return 0;
        }
        if(argc>=2&&std::wstring_view(argv[1])==L"--audit-telemetry"){
            if(argc!=5)throw std::runtime_error("audit-telemetry expects CSV JSONL CASE_JSON");
            auto result=auditDevelopmentTelemetry(argv[2],argv[3],parseJson(readFile(argv[4])));
            std::cout<<dumpJson(result)<<"\n";
            return result.object.at("integrityPassed").scalar=="true"?0:1;
        }
        if(argc==3&&std::wstring_view(argv[1])==L"--method-settings"){
            std::cout<<dumpJson(methodSettings(utf8(argv[2])))<<"\n";return 0;
        }
        if(argc==3&&std::wstring_view(argv[1])==L"--shader-tree-sha256"){
            std::cout<<shaderTreeSha256(argv[2])<<"\n";return 0;
        }
        if(argc>=2&&std::wstring_view(argv[1])==L"--run-development-case"){
            if(argc!=8)throw std::runtime_error("run-development-case expects REPO SESSION GIT_EXE formal|qualification CYCLES RUN_KEY");
            std::wstring_view mode=argv[5],cycle=argv[6];
            if((mode!=L"formal"&&mode!=L"qualification")||cycle.size()!=1||cycle[0]<L'1'||cycle[0]>L'3')throw std::runtime_error("Invalid case mode/cycles");
            runDevelopmentCase(argv[2],argv[3],argv[4],mode==L"qualification",static_cast<unsigned>(cycle[0]-L'0'),utf8(argv[7]));
            std::cout<<"DEVELOPMENT_CASE_CAPTURED (not formal evidence)\n";return 0;
        }
        if(argc==5&&std::wstring_view(argv[1])==L"--verify-completed-native-stage"){
            std::cout<<dumpJson(verifyCompletedNativeStage(argv[2],argv[3],utf8(argv[4])))<<"\n";return 0;
        }
        if(argc==5&&std::wstring_view(argv[1])==L"--verify-native-qualification"){
            std::cout<<dumpJson(verifyNativeQualification(argv[2],argv[3],argv[4]))<<"\n";return 0;
        }
        if(argc==11&&std::wstring_view(argv[1])==L"--native-practical-matrix"){
            return runNativePracticalMatrix(argv[2],argv[3],argv[4],argv[5],argv[6],utf8(argv[7]),utf8(argv[8]),utf8(argv[9]),static_cast<unsigned>(std::stoul(argv[10])));
        }
        if(argc==12&&std::wstring_view(argv[1])==L"--native-formal-matrix"){
            return runNativeFormalMatrix(argv[2],argv[3],argv[4],argv[5],argv[6],utf8(argv[7]),utf8(argv[8]),utf8(argv[9]),static_cast<unsigned>(std::stoul(argv[10])),utf8(argv[11]));
        }
        if(argc==3&&std::wstring_view(argv[1])==L"--native-formal-plan-self-test"){nativeFormalMatrixSelfTest(argv[2]);std::cout<<"NATIVE_FORMAL_PLAN_PASS\n";return 0;}
        if(argc==8&&std::wstring_view(argv[1])==L"--native-formal-plan"){
            std::cout<<dumpJson(nativeFormalMatrixPlan(argv[2],utf8(argv[3]),utf8(argv[4]),utf8(argv[5]),static_cast<unsigned>(std::stoul(argv[6])),utf8(argv[7])))<<"\n";return 0;
        }
        if(argc==3&&(std::wstring_view(argv[1])==L"--legacy-matrix-order"||std::wstring_view(argv[1])==L"--legacy-suite-case-plan")){
            auto request=parseJson(readFile(argv[2]));auto result=std::wstring_view(argv[1])==L"--legacy-matrix-order"?legacyMatrixOrder(request):legacySuiteCasePlan(request);
            std::cout<<dumpJson(result)<<"\n";return 0;
        }
        if(argc>=2&&std::wstring_view(argv[1])==L"--matrix-plan"){
            if(argc!=4&&argc!=5)throw std::runtime_error("matrix-plan expects REPO formal|qualification [thermalCycles]");
            const std::wstring_view mode=argv[3];
            if(mode!=L"formal"&&mode!=L"qualification")throw std::runtime_error("Invalid matrix mode");
            unsigned cycles=3;
            if(argc==5){
                if(mode!=L"qualification"||std::wstring_view(argv[4]).size()!=1||argv[4][0]<L'1'||argv[4][0]>L'3')throw std::runtime_error("thermalCycles must be 1, 2 or 3 for qualification");
                cycles=static_cast<unsigned>(argv[4][0]-L'0');
            }
            std::cout<<dumpJson(experimentRunPlan(argv[2],mode==L"qualification",cycles))<<"\n";return 0;
        }
        if(argc==2&&std::wstring_view(argv[1])==L"--qualification-plan"){
            std::cout<<dumpJson(qualificationPlan())<<"\n";return 0;
        }
        if(argc>=2&&std::wstring_view(argv[1])==L"--new-development-session"){
            if(argc!=7)throw std::runtime_error("new-development-session expects 5 arguments; received "+std::to_string(argc-2));
            createDevelopmentSession(argv[2],argv[3],argv[4],argv[5],utf8(argv[6]));
            std::cout<<"DEVELOPMENT_SESSION_CREATED (formalEvidence=false)\n";return 0;
        }
        std::cerr<<"HairSystem C++ experiment commands\n"
                 <<"  --self-test\n  --execution-admission-self-test [REPORT_JSON]\n  --execution-admission-check-signature EXE THUMBPRINT [EXPECTED_SHA256]\n  --sha256 FILE\n  --validate-json FILE\n"
                 <<"  --new-development-session OUTPUT ID REPO GIT_EXE EXPECTED_COMMIT\n"
                 <<"  --prepare-development OUTPUT ID REPO GIT_EXE MSBUILD_EXE NVIDIA_SMI_EXE POWERSHELL_EXE CERT_THUMBPRINT EXPECTED_COMMIT\n"
                 <<"  --qualification-plan\n  --matrix-plan REPO formal|qualification [thermalCycles]\n"
                 <<"  --seeded-timeline REPO SCENARIO SEED WARMUP MEASUREMENT OUTPUT\n"
                 <<"  --materialize-inputs REPO OUTPUT formal|qualification [thermalCycles]\n"
                 <<"  --run-development-case REPO SESSION GIT_EXE formal|qualification CYCLES RUN_KEY\n"
                 <<"  --capture-development-qualification REPO SESSION GIT_EXE NVIDIA_SMI_EXE\n  --visual-metrics BMP\n"
                 <<"  --audit-telemetry CSV JSONL CASE_JSON\n"
                 <<"  --method-settings B0|P\n  --shader-tree-sha256 REPO\n"
                 <<"  --source-contract-tests REPO\n  --naming-audit REPO\n  --resource-audit REPO OUTPUT [--strict]\n"
                 <<"  --decision-audit JSONL OUTPUT [START STOP]\n"
                 <<"  --capture-development-matrix REPO SESSION GIT_EXE\n"
                 <<"  --report-development-matrix REPO SESSION OUTPUT\n"
                 <<"  --archive-development SESSION OUTPUT_DIR TAR_EXE\n"
                 <<"Formal evidence requires the pinned formal session and qualification; development commands remain nonformal.\n";
        return argc==1?0:64;
    }catch(const std::exception& e){std::cerr<<"FOUNDATION_ERROR: "<<e.what()<<"\n";return 1;}
}

