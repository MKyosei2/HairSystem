#include "ExecutionAdmissionTests.h"
#include "ExecutionAdmission.h"
#define WIN32_LEAN_AND_MEAN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <iostream>
#include <stdexcept>
#include <system_error>

namespace experiment {
namespace {
struct TempDirectory {
    fs::path path;
    TempDirectory(){
        auto base=fs::temp_directory_path();
        for(unsigned i=0;i<100;++i){
            path=base/(L"HairAdmission_"+std::to_wstring(GetCurrentProcessId())+L"_"+std::to_wstring(GetTickCount64())+L"_"+std::to_wstring(i));
            if(fs::create_directory(path))return;
        }
        throw std::runtime_error("Cannot allocate admission fixture");
    }
    ~TempDirectory(){std::error_code ec;fs::remove_all(path,ec);}
};
void require(bool condition,const char* message){if(!condition)throw std::runtime_error(message);}
struct TestSuite {
    std::vector<Json> rows;
    unsigned passed=0,failed=0;
    template<class F>void run(const char* name,const char* mode,F action){
        std::string error;
        try{action();++passed;}catch(const std::exception& e){error=e.what();++failed;}
        catch(...){error="Unknown exception";++failed;}
        rows.push_back(Json::record({{"name",Json::string(name)},{"mode",Json::string(mode)},
            {"status",Json::string(error.empty()?"PASS":"FAIL")},{"detail",Json::string(error)}}));
    }
};
}
int executionAdmissionSelfTest(const fs::path& ownExe,const fs::path& report) {
    if(!report.empty()&&fs::exists(report))throw std::runtime_error("Admission report already exists");
    const auto executable=fs::canonical(ownExe);
    TempDirectory temp;
    TestSuite tests;
    auto unit=[&](const char* name,auto action){tests.run(name,"SIMULATED_UNIT",action);};
    auto real=[&](const char* name,auto action){tests.run(name,"LOCAL_INTEGRATION",action);};
    const std::string thumb(40,'a'),same(40,'A'),other(40,'b');
    ProcessResult good{},bad{},slow{};
    bool goodRun=false,badRun=false,slowRun=false;
    Json diagnostics=Json::record({{"status",Json::string("NOT_NEEDED")}});
    // Normal process fixture: no GPU, no external application, no elevation.
    real("01_current_process_no_elevation_request",[&]{
        require(fs::is_regular_file(executable),"Current executable is missing");
        require(GetCurrentProcessId()!=0,"Current process is not running");
    });
    real("02_normal_child_launch",[&]{
        try { good=runProcess({executable,temp.path,temp.path/L"ok",{L"--test-child-echo",L"admission"},10000});goodRun=true; }
        catch(const std::system_error& e){
            if(e.code().value()==4551||e.code().value()==1260){
                diagnostics=executionIntegrityEvents(executable);
                diagnostics.object["nativeErrorCode"]=Json::number(static_cast<unsigned>(e.code().value()));
            }
            throw;
        }
        require(goodRun,"Child failed to start");
    });
    real("03_zero_exit",[&]{require(goodRun&&good.exitCode==0&&!good.timedOut,"Normal child did not exit successfully");});
    real("04_stdout",[&]{auto j=parseJson(readFile(temp.path/L"ok"/L"stdout.log"));require(j.array.size()==1&&j.array[0].scalar=="admission","Wrong stdout");});
    real("05_stderr",[&]{auto s=readFile(temp.path/L"ok"/L"stderr.log");require(s=="child-stderr\n"||s=="child-stderr\r\n","Wrong stderr");});
    real("06_process_json",[&]{auto j=parseJson(readFile(temp.path/L"ok"/L"process.json"));require(j.object.at("status").scalar=="PASS"&&j.object.at("exitCode").scalar=="0","Invalid process result");});
    real("07_executable_identity",[&]{auto j=parseJson(readFile(temp.path/L"ok"/L"process.json"));require(fs::equivalent(fs::path(wide(j.object.at("executable").scalar)),executable),"Wrong executable");});
    // Simulated policy outcomes; NEVER modify policy or claim an actual denial.
    unit("08_policy_4551",[]{require(classifyAdmission(false,4551,false,0)==AdmissionFailure::PolicyBlocked,"4551 misclassified");});
    unit("09_policy_1260",[]{require(classifyAdmission(false,1260,false,0)==AdmissionFailure::PolicyBlocked,"1260 misclassified");});
    unit("10_policy_label",[]{require(std::string(admissionFailureName(AdmissionFailure::PolicyBlocked))=="EXECUTION_POLICY_BLOCKED","Incorrect policy label");});
    unit("11_event_3033",[]{require(relevantIntegrityEvent(3033,L"HairSystemExperiment.exe",L"HairSystemExperiment.exe"),"3033 missing");});
    unit("12_event_3077",[]{require(relevantIntegrityEvent(3077,L"HAIRSYSTEMEXPERIMENT.EXE",L"HairSystemExperiment.exe"),"3077 missing");});
    unit("13_event_3089",[]{require(relevantIntegrityEvent(3089,L"HairSystemExperiment.exe",L"HairSystemExperiment.exe"),"3089 missing");});
    unit("14_unavailable_event_log_does_not_change_failure",[]{auto failure=classifyAdmission(false,4551,false,0);auto unavailable=Json::record({{"status",Json::string("UNAVAILABLE_OR_EMPTY")}});require(unavailable.object.at("status").scalar=="UNAVAILABLE_OR_EMPTY"&&failure==AdmissionFailure::PolicyBlocked,"Original failure lost");});
    unit("15_unrelated_or_empty_events",[]{require(!relevantIntegrityEvent(3077,L"other.exe",L"HairSystemExperiment.exe")&&!relevantIntegrityEvent(1,L"HairSystemExperiment.exe",L"HairSystemExperiment.exe")&&!relevantIntegrityEvent(3077,L"",L"HairSystemExperiment.exe"),"Unrelated event matched");});
    unit("16_blocked_not_ready",[]{require(!admissionAccepted(true,true,true,AdmissionFailure::PolicyBlocked),"Blocked launch accepted");});
    unit("17_thumbprint_normalization",[&]{require(validSigningThumbprint(thumb)&&signingIdentityMatches(thumb,same),"Valid thumbprint not matched");});
    unit("18_malformed_thumbprint",[]{require(!validSigningThumbprint("123")&&!validSigningThumbprint(std::string(40,'g')),"Malformed thumbprint accepted");});
    unit("19_missing_certificate",[]{require(!certificateEligible(false,true,true,true),"Missing cert accepted");});
    unit("20_expired_certificate",[]{require(!certificateEligible(true,true,false,true),"Expired cert accepted");});
    unit("21_missing_private_key",[]{require(!certificateEligible(true,false,true,true),"Missing private key accepted");});
    unit("22_wrong_eku",[]{require(!certificateEligible(true,true,true,false)&&certificateEligible(true,true,true,true),"EKU rule failed");});
    unit("23_signer_mismatch",[&]{require(!signingIdentityMatches(thumb,other)&&!admissionAccepted(true,false,true,AdmissionFailure::None),"Wrong signer accepted");});
    unit("24_valid_signature_required",[]{require(!admissionAccepted(false,true,true,AdmissionFailure::None)&&admissionAccepted(true,true,true,AdmissionFailure::None),"Signature rule failed");});
    unit("25_signed_but_blocked",[]{require(!admissionAccepted(true,true,true,classifyAdmission(false,4551,false,0)),"Valid signature treated as launch permission");});
    real("26_missing_executable",[&]{bool rejected=false;try{(void)runProcess({temp.path/L"missing.exe",temp.path,temp.path/L"missing",{},1000});}catch(const std::exception&){rejected=true;}require(rejected&&!fs::exists(temp.path/L"missing"/L"process.json"),"Missing file accepted");});
    real("27_timeout",[&]{slow=runProcess({executable,temp.path,temp.path/L"slow",{L"--test-child-sleep"},200});slowRun=true;require(slowRun&&slow.timedOut&&slow.exitCode==124&&classifyAdmission(true,0,slow.timedOut,slow.exitCode)==AdmissionFailure::Timeout,"Timeout not preserved");});
    real("28_nonzero_exit",[&]{bad=runProcess({executable,temp.path,temp.path/L"bad",{L"--test-child-fail"},10000});badRun=true;require(badRun&&bad.exitCode==92&&classifyAdmission(true,0,bad.timedOut,bad.exitCode)==AdmissionFailure::NonzeroExit,"Nonzero exit not preserved");});
    real("29_hash_mismatch",[&]{auto path=temp.path/L"hash_fixture.txt";writeNewFile(path,"first");auto initial=sha256File(path);require(approvedHashMatches(initial,sha256File(path))&&!approvedHashMatches(initial,sha256Bytes("second"))&&!approvedHashMatches("invalid",initial)&&!admissionAccepted(true,true,false,AdmissionFailure::None),"Changed or malformed hash accepted");});
    real("30_failure_evidence_and_no_overwrite",[&]{
        auto path=temp.path/L"bad"/L"process.json";auto original=readFile(path);auto j=parseJson(original);
        require(j.object.at("exitCode").scalar=="92"&&j.object.at("status").scalar=="FAIL","Missing failure evidence");
        bool rejected=false;try{writeNewFile(path,"overwrite");}catch(const std::exception&){rejected=true;}
        require(rejected&&readFile(path)==original,"Failure evidence overwritten");
    });
    const bool pass=tests.failed==0&&tests.passed==30;
    auto result=Json::record({{"schema",Json::string("hairsystem-execution-admission-tests-v1")},
        {"status",Json::string(pass?"PASS":"FAIL")},{"formalEvidence",Json::boolean(false)},
        {"actualPolicyDenialSimulated",Json::boolean(true)},{"machinePolicyApprovalCertified",Json::boolean(false)},
        {"total",Json::number(tests.rows.size())},{"passed",Json::number(tests.passed)},{"failed",Json::number(tests.failed)},
        {"capturedAtUtc",Json::string(utcNow())},{"integrityDiagnostics",diagnostics},{"tests",Json::list(std::move(tests.rows))}});
    if(!report.empty())writeNewJson(report,result);
    std::cout<<dumpJson(result)<<"\n";
    return pass?0:1;
}
}
