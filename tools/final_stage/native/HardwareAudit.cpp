#include "Foundation.h"
#include <algorithm>
#include <charconv>
#include <cmath>
#include <optional>
#include <stdexcept>
namespace experiment {
namespace {
using Opt=std::optional<double>;
Opt num(const Json& j,const char* key){
    auto i=j.object.find(key);if(i==j.object.end()||i->second.kind!=Json::Kind::Number)return {};
    const auto& s=i->second.scalar;double d=0;auto r=std::from_chars(s.data(),s.data()+s.size(),d,std::chars_format::general);
    if(r.ec!=std::errc{}||r.ptr!=s.data()+s.size()||!std::isfinite(d)||d<0)return {};return d;
}
double setting(const Json& j,const char* k,double d){return num(j,k).value_or(d);}
Json real(Opt v){
    if(!v)return {};char b[96];auto r=std::to_chars(b,b+sizeof(b),*v,std::chars_format::general);
    if(r.ec!=std::errc{})throw std::runtime_error("Hardware metric serialization");return parseJson(std::string_view(b,r.ptr-b));
}
std::vector<double> values(const std::vector<Json>& rows,const char* key,double scale=1){
    std::vector<double> v;for(const auto& r:rows)if(auto x=num(r,key))v.push_back(*x/scale);return v;
}
Opt maximum(const std::vector<double>& a){return a.empty()?Opt{}:Opt{*std::max_element(a.begin(),a.end())};}
Opt spread(const std::vector<double>& a){return a.empty()?Opt{}:Opt{*std::max_element(a.begin(),a.end())-*std::min_element(a.begin(),a.end())};}
Opt drawdown(const std::vector<double>& a){
    if(a.empty())return {};double peak=a.front(),drop=0;
    for(double v:a){peak=std::max(peak,v);if(peak>0)drop=std::max(drop,(peak-v)/peak);}return drop;
}
std::vector<Json> measurement(const std::vector<Json>& rows,double warm,double total){
    auto n=total>0?static_cast<std::size_t>(std::ceil(rows.size()*warm/total)):0;
    n=std::min(n,rows.size());return {rows.begin()+static_cast<std::ptrdiff_t>(n),rows.end()};
}
Opt slope(const std::vector<Json>& rows,const char* key,double scale){
    std::vector<std::pair<double,double>> p;for(const auto& r:rows){auto t=num(r,"elapsedMs"),v=num(r,key);if(t&&v)p.emplace_back(*t/60000,*v/scale);}
    if(p.size()<2)return {};double a=0,b=0;for(auto x:p){a+=x.first;b+=x.second;}a/=p.size();b/=p.size();
    double xx=0,xy=0;for(auto x:p){xx+=(x.first-a)*(x.first-a);xy+=(x.first-a)*(x.second-b);}return xx>0?Opt{xy/xx}:Opt{};
}
Json audit(const std::vector<Json>& rows,const Json& cfg,const Json& process=Json{}){
    auto warm=setting(cfg,"warmup_frames",600),measure=setting(cfg,"measurement_frames",6000);
    if(measure<=0||warm<0)throw std::runtime_error("Invalid hardware measurement frame range");
    auto measured=measurement(rows,warm,warm+measure);
    bool samplingSequence=true;std::optional<double> previous;std::optional<double> pid;
    for(const auto& row:rows){
        auto elapsed=num(row,"elapsedMs"),currentPid=num(row,"pid");
        if(!elapsed||(previous&&*elapsed<=*previous)||(currentPid&&pid&&*currentPid!=*pid))samplingSequence=false;
        if(elapsed)previous=elapsed;if(currentPid)pid=currentPid;
    }
    std::vector<Json> health;
    for(const auto& r:rows)if(num(r,"gpuTemperatureC")&&num(r,"gpuGraphicsClockMHz"))health.push_back(r);
    auto measuredHealth=measurement(health,warm,warm+measure);
    bool activity=false;for(const auto& r:measuredHealth){auto limit=num(r,"gpuPowerLimitMilliwatts");activity=activity||bool(num(r,"gpuUtilizationPercent"))||(num(r,"gpuPowerMilliwatts")&&limit&&*limit>0);}
    std::vector<Json> loaded;
    for(const auto& r:measuredHealth){
        auto u=num(r,"gpuUtilizationPercent"),p=num(r,"gpuPowerMilliwatts"),l=num(r,"gpuPowerLimitMilliwatts");
        if(!activity||(u&&*u>=1)||(p&&l&&*l>0&&*p/ *l>=0.1))loaded.push_back(r);
    }
    constexpr double mib=1048576;
    auto priv=values(rows,"privateBytes",mib),local=values(rows,"dedicatedGpuBytes",mib);
    auto temp=maximum(values(health,"gpuTemperatureC")),range=spread(values(loaded,"gpuTemperatureC")),drop=drawdown(values(loaded,"gpuGraphicsClockMHz"));
    double denominator=static_cast<double>(std::max<std::size_t>(1,rows.size()));double maximumGap=0;
    auto expectedInterval=num(cfg,"process_sample_interval_ms");
    auto duration=num(process,"samplingDurationMs"),interval=num(process,"samplingIntervalMs"),recordedCount=num(process,"samplingCount"),recordedPid=num(process,"pid");
    if(expectedInterval){
        auto status=process.object.find("status");
        if(!duration||!interval||!recordedCount||!recordedPid||!pid||*pid!=*recordedPid||*recordedCount!=rows.size()||*interval!=*expectedInterval||*interval<=0||*duration<=0||status==process.object.end()||status->second.scalar!="PASS"||rows.empty())samplingSequence=false;
        else{
            // One terminal partial sampling slot may end before the probe is retained.
            double expected=std::max(1.0,std::ceil(*duration/ *interval)-1);
            denominator=std::max(denominator,expected);
            double last=0;
            for(const auto& row:rows){
                auto elapsed=num(row,"elapsedMs"),samplePid=num(row,"pid");
                if(!elapsed||!samplePid||*samplePid!=*recordedPid||*elapsed>*duration){samplingSequence=false;continue;}
                maximumGap=std::max(maximumGap,*elapsed-last);last=*elapsed;
            }
            maximumGap=std::max(maximumGap,*duration-last);
            if(maximumGap>2.5* *interval)samplingSequence=false;
        }
    }
    auto coverage=priv.size()/denominator,gpuCoverage=local.size()/denominator;
    auto peakPrivate=maximum(priv),peakLocal=maximum(local);
    bool sufficient=samplingSequence&&!rows.empty()&&coverage>=setting(cfg,"minimum_process_memory_sample_coverage",0.95)&&gpuCoverage>=setting(cfg,"minimum_process_memory_sample_coverage",0.95)&&health.size()/denominator>=setting(cfg,"minimum_process_memory_sample_coverage",0.95)&&peakPrivate&&peakLocal&&temp&&range&&drop&&loaded.size()>=3;
    bool memoryWithin=sufficient&&*peakPrivate<=setting(cfg,"maximum_process_private_memory_mib",32768)&&*peakLocal<=setting(cfg,"maximum_dxgi_local_usage_mib",16384);
    bool stable=sufficient&&*temp<=setting(cfg,"maximum_gpu_temperature_c",88)&&*range<=setting(cfg,"maximum_gpu_temperature_spread_c",12)&&*drop<=setting(cfg,"maximum_gpu_clock_drop_ratio",0.15);
    return Json::record({{"schema",Json::string("hairsystem-cpp-development-hardware-audit-v1")},{"formalEvidence",Json::boolean(false)},
        {"status",Json::string(!sufficient?"INSUFFICIENT_EVIDENCE":!memoryWithin?"MEMORY_LIMIT_EXCEEDED":stable?"OBSERVED_WITHIN_LIMITS":"THERMAL_OR_CLOCK_OUTCOME_MISSED")},
        {"sampleCount",Json::number(rows.size())},{"sampleSequenceValid",Json::boolean(samplingSequence)},{"expectedSampleDenominator",real(denominator)},{"maximumSamplingGapMs",real(maximumGap)},{"samplingDurationMs",real(duration)},{"sampleCoverage",real(coverage)},{"gpuSampleCoverage",real(gpuCoverage)},
        {"peakProcessPrivateMiB",real(peakPrivate)},{"peakDxgiLocalUsageMiB",real(peakLocal)},{"peakDxgiNonLocalUsageMiB",real(maximum(values(rows,"sharedGpuBytes",mib)))},
        {"gpuTemperatureMaxC",real(temp)},{"gpuTemperatureSpreadC",real(range)},{"gpuClockDropRatio",real(drop)},
        {"gpuHealthSampleCoverage",real(health.size()/denominator)},{"gpuHealthSampleCount",Json::number(loaded.size())},{"gpuHealthMeasurementSampleCount",Json::number(measuredHealth.size())},{"gpuHealthActivityFilterApplied",Json::boolean(activity)},
        {"gpuHealthWindowPolicy",Json::string("actual-probe-sequence-warmup-fraction-loaded-v2")},{"gpuClockMetric",Json::string("max-directional-drawdown-loaded-measurement-window-v2")},
        {"processPrivateSlopeMiBPerMin",real(slope(measured,"privateBytes",mib))},{"dxgiLocalUsageSlopeMiBPerMin",real(slope(measured,"dedicatedGpuBytes",mib))},
        {"peakHandleCount",real(maximum(values(rows,"handleCount")))},{"handleCountSlopePerMin",real(slope(measured,"handleCount",1))},
        {"gdiObjectCountSlopePerMin",real(slope(measured,"gdiObjectCount",1))},{"userObjectCountSlopePerMin",real(slope(measured,"userObjectCount",1))}});
}
}
Json auditProcessSamples(const fs::path& path,const Json& config){
    Json process;if(config.object.count("process_sample_interval_ms"))process=parseJson(readFile(path.parent_path()/L"process.json"));
    return audit(parseJsonLines(readFile(path)),config,process);
}
void hardwareSelfTest(){
    std::vector<Json> a;
    for(unsigned i=0;i<6;++i)a.push_back(Json::record({{"elapsedMs",Json::number(i*3000)},{"privateBytes",Json::number(1024ull*1048576)},{"dedicatedGpuBytes",Json::number(2048ull*1048576)},
        {"gpuTemperatureC",Json::number(60+i)},{"gpuGraphicsClockMHz",Json::number(i<2?1000:2000)},{"gpuUtilizationPercent",Json::number(70)}}));
    auto r=audit(a,parseJson(R"({"warmup_frames":600,"measurement_frames":6000})"));
    if(r.object.at("status").scalar!="OBSERVED_WITHIN_LIMITS"||r.object.at("gpuClockDropRatio").scalar!="0")throw std::runtime_error("Hardware audit self-test");
    if(audit({},Json::record({})).object.at("status").scalar!="INSUFFICIENT_EVIDENCE")throw std::runtime_error("Empty GPU evidence accepted");
    auto strict=parseJson(R"({"warmup_frames":600,"measurement_frames":6000,"process_sample_interval_ms":3000})");
    for(auto& row:a)row.object["pid"]=Json::number(123);
    auto proc=parseJson(R"({"status":"PASS","pid":123,"samplingDurationMs":18000,"samplingIntervalMs":3000,"samplingCount":6})");
    if(audit(a,strict,proc).object.at("status").scalar!="OBSERVED_WITHIN_LIMITS")throw std::runtime_error("Timed sample fixture rejected");
    proc.object["samplingDurationMs"]=Json::number(60000);
    if(audit(a,strict,proc).object.at("status").scalar!="INSUFFICIENT_EVIDENCE")throw std::runtime_error("Lost sampling time accepted");
    a[2].object["elapsedMs"]=a[1].object.at("elapsedMs");
    if(audit(a,Json::record({})).object.at("status").scalar!="INSUFFICIENT_EVIDENCE")throw std::runtime_error("Duplicate sample timestamp accepted");
}
}
