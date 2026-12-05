#include "Foundation.h"
#include <iostream>
#include <algorithm>
#include <charconv>
#include <chrono>
#include <cmath>
#include <stdexcept>
#include <thread>
namespace experiment {
namespace {
void need(bool ok,const char* m){if(!ok)throw std::runtime_error(m);}
std::string str(const Json& j,const char* k){return j.object.at(k).scalar;}
std::string trim(std::string s){auto a=s.find_first_not_of(" \r\n\t");return a==std::string::npos?"":s.substr(a,s.find_last_not_of(" \r\n\t")-a+1);}
double numeric(std::string s){
    s=trim(s);double d=0;auto r=std::from_chars(s.data(),s.data()+s.size(),d,std::chars_format::general);
    need(r.ec==std::errc{}&&r.ptr==s.data()+s.size()&&std::isfinite(d),"Invalid NVIDIA metric");return d;
}
Json real(double d){char b[128];auto r=std::to_chars(b,b+sizeof(b),d,std::chars_format::general);need(r.ec==std::errc{},"Metric serialization");return parseJson(std::string_view(b,r.ptr-b));}
Json thermal(const fs::path& repo,const fs::path& nvidia,const fs::path& dir,unsigned cycle){
    // Endpoint data is diagnostic only; do not use it as loaded-run evidence.
    std::this_thread::sleep_for(std::chrono::milliseconds(250));
    auto r=runProcess({nvidia,repo,dir,{L"--query-gpu=name,temperature.gpu,clocks.current.graphics,utilization.gpu,pstate,power.draw,power.limit",L"--format=csv,noheader,nounits"},30000});
    need(!r.timedOut&&r.exitCode==0,"NVIDIA thermal probe failed");
    std::vector<std::string> chosen;
    for(auto row:parseCsv(readFile(dir/L"stdout.log")))if(!row.empty()&&(trim(row[0])=="NVIDIA GeForce RTX 4070 Ti SUPER"||trim(row[0])=="GeForce RTX 4070 Ti SUPER")){
        need(chosen.empty()&&row.size()==7,"Ambiguous target GPU");chosen=std::move(row);
    }
    need(chosen.size()==7,"Target GPU not found");
    auto t=numeric(chosen[1]),clock=numeric(chosen[2]),u=numeric(chosen[3]);
    auto state=trim(chosen[4]);need(t>=0&&t<=150&&clock>=0&&u>=0&&u<=100&&!state.empty(),"Invalid thermal sample");
    bool loaded=state!="P8"&&u>=20&&clock>=1000;
    return Json::record({{"cycle",Json::number(cycle)},{"capturedAtUtc",Json::string(utcNow())},{"temperatureC",real(t)},
        {"graphicsClockMHz",real(clock)},{"utilizationPercent",real(u)},{"pstate",Json::string(state)},{"powerDrawW",real(numeric(chosen[5]))},
        {"powerLimitW",real(numeric(chosen[6]))},{"loaded",Json::boolean(loaded)}});
}
}
void captureDevelopmentQualification(const fs::path& repoInput,const fs::path& sessionInput,const fs::path& git,const fs::path& nvidia){
    const auto repo=fs::canonical(repoInput),session=fs::canonical(sessionInput);
    need(git.is_absolute()&&fs::is_regular_file(git)&&nvidia.is_absolute()&&fs::is_regular_file(nvidia),"Explicit Git and NVIDIA executable required");
    const auto root=session/L"development_qualification_capture";
    need(fs::create_directory(root),"Qualification capture already exists");
    auto plan=experimentRunPlan(repo,true,3);
    writeNewJson(root/L"maximum_plan.json",plan);
    auto output=Json::record({{"schema",Json::string("hairsystem-cpp-development-qualification-capture-v1")},
        {"formalEvidence",Json::boolean(false)},{"status",Json::string("RUNNING")},{"startedAtUtc",Json::string(utcNow())}});
    writeNewJson(root/L"started.json",output);
    std::vector<Json> captures,states;std::vector<double> loadedTemps;Json pairLoaded;std::string pairRunKey;bool stable=false;unsigned cycles=0;
    try{
        for(const auto& run:plan.object.at("runs").array){
            const auto stage=str(run,"stage"),id=str(run,"caseId"),key=str(run,"runKey");
            bool isThermal=stage.rfind("thermal_cycle_",0)==0;
            if(isThermal&&stable)continue;
            std::cout<<"QUALIFICATION "<<captures.size()+1<<" / up to 36 : "<<key<<std::endl;
            runDevelopmentCase(repo,session,git,true,3,key);
            auto base=session/L"development_runs"/L"qualification"/wide(stage)/wide(id);
            auto result=parseJson(readFile(base/L"run_result.json"));
            need(str(result,"status")=="CAPTURED_PENDING_FULL_VALIDATION","Unexpected run status");
            auto health=str(result,"hardwareStatus");
            need(health=="OBSERVED_WITHIN_LIMITS"||health=="THERMAL_OR_CLOCK_OUTCOME_MISSED","Qualification resource evidence missing or memory limit exceeded");
            captures.push_back(Json::record({{"runKey",Json::string(key)},{"resultSha256",Json::string(sha256File(base/L"run_result.json"))},
                {"p95FrameMilliseconds",result.object.at("p95FrameMilliseconds")},{"p95ThresholdPassed",result.object.at("p95ThresholdPassed")}}));
            if(isThermal){
                if(str(run,"stageRunOrder")=="0"){pairLoaded=Json{};pairRunKey.clear();}
                for(const auto& r:parseJsonLines(readFile(base/L"process/development_process_samples.jsonl"))){
                    auto t=r.object.find("gpuTemperatureC"),cl=r.object.find("gpuGraphicsClockMHz"),u=r.object.find("gpuUtilizationPercent"),p=r.object.find("gpuPState");
                    if(t==r.object.end()||cl==r.object.end()||u==r.object.end()||p==r.object.end()||t->second.kind!=Json::Kind::Number||cl->second.kind!=Json::Kind::Number||u->second.kind!=Json::Kind::Number||p->second.kind!=Json::Kind::Number)continue;
                    if(numeric(cl->second.scalar)>=1000&&numeric(u->second.scalar)>=20&&numeric(p->second.scalar)!=8&&numeric(t->second.scalar)>=0&&numeric(t->second.scalar)<=150){pairLoaded=r;pairRunKey=key;}
                }
            }
            if(isThermal&&str(run,"stageRunOrder")=="1"){
                ++cycles;auto sample=thermal(repo,nvidia,root/(L"thermal_"+std::to_wstring(cycles)),cycles);
                sample.object["endpointLoaded"]=sample.object.at("loaded");
                sample.object["loaded"]=Json::boolean(pairLoaded.kind==Json::Kind::Object);
                if(pairLoaded.kind==Json::Kind::Object){
                    sample.object["temperatureC"]=pairLoaded.object.at("gpuTemperatureC");
                    sample.object["loadedSample"]=pairLoaded;sample.object["loadedRunKey"]=Json::string(pairRunKey);
                }
                if(str(sample,"loaded")=="true"){
                    loadedTemps.push_back(numeric(str(sample,"temperatureC")));
                    if(loadedTemps.size()>=2)stable=std::abs(loadedTemps.back()-loadedTemps[loadedTemps.size()-2])<=3.0;
                }
                states.push_back(sample);
            }
        }
        need(cycles>=1&&cycles<=3&&captures.size()==30+2*cycles,"Qualification capture count mismatch");
        output.object["status"]=Json::string("CAPTURED_PENDING_FULL_VALIDATION");
    }catch(...){
        output.object["status"]=Json::string("FAIL");output.object["capturedRuns"]=Json::list(captures);output.object["thermalSamples"]=Json::list(states);
        try{writeNewJson(root/L"result.json",output);}catch(...){}throw;
    }
    output.object["completedAtUtc"]=Json::string(utcNow());output.object["runCount"]=Json::number(captures.size());
    output.object["thermalCycles"]=Json::number(cycles);output.object["thermalPlateauObserved"]=Json::boolean(stable);
    output.object["thermalStatus"]=Json::string(stable?"PASS_LOADED_PLATEAU":loadedTemps.empty()?"DIAGNOSTIC_ONLY_NOT_LOADED":"DIAGNOSTIC_ONLY_UNSTABLE");
    output.object["capturedRuns"]=Json::list(std::move(captures));output.object["thermalSamples"]=Json::list(std::move(states));
    writeNewJson(root/L"result.json",output);
}
}
