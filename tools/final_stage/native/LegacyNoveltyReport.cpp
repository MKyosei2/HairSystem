#include "Foundation.h"
#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <iostream>
#include <optional>
#include <regex>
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
const Json null;
const Json& get(const Json& j,const std::string& k){auto i=j.object.find(k);return i==j.object.end()?null:i->second;}
std::string str(const Json& j,const std::string& k){return get(j,k).scalar;}
bool yes(const Json& j,const std::string& k){auto& v=get(j,k);return v.kind==Json::Kind::Bool&&v.scalar=="true";}
void need(bool b,const char* m){if(!b)throw std::runtime_error(m);}
std::string lower(std::string s){for(auto& c:s)if(c>='A'&&c<='Z')c=static_cast<char>(c-'A'+'a');return s;}
Json path(const fs::path& p){return Json::string(utf8(p.wstring()));}
Json read(const fs::path& p){auto j=parseJson(readFile(p));need(j.kind==Json::Kind::Object,"Expected evidence object");return j;}
std::optional<double> num(const Json& j,bool b=false){if(b&&j.kind==Json::Kind::Bool)return j.scalar=="true"?1.:0.;if(j.kind!=Json::Kind::Number)return {};double v=0;auto r=std::from_chars(j.scalar.data(),j.scalar.data()+j.scalar.size(),v);if(r.ec!=std::errc{}||r.ptr!=j.scalar.data()+j.scalar.size()||!std::isfinite(v))return {};return v;}
Json real(double v){need(std::isfinite(v),"Nonfinite report value");char b[96];auto r=std::to_chars(b,b+sizeof(b),v);need(r.ec==std::errc{},"Numeric format");return parseJson(std::string_view(b,r.ptr-b));}
using Rows=std::vector<Json>;using V=std::vector<double>;
const std::vector<std::pair<std::string,std::vector<std::string>>> aliases={{"averageFrameMilliseconds",{"averageFrameMilliseconds","average_frame_milliseconds","averageFrameMs","frameTimeAverageMs"}},{"p95FrameMilliseconds",{"p95FrameMilliseconds","p95_frame_milliseconds","p95FrameMs","frameTimeP95Ms"}},{"p99FrameMilliseconds",{"p99FrameMilliseconds","p99_frame_milliseconds","p99FrameMs","frameTimeP99Ms"}},{"maximumFrameMilliseconds",{"maximumFrameMilliseconds","maximum_frame_milliseconds","maxFrameMs","frameTimeMaximumMs"}},{"positionRmseMm",{"positionRmseMm","position_rmse_mm","n01PositionRmseMm"}},{"falseStaticRate",{"falseStaticRate","false_static_rate","n01FalseStaticRate"}},{"payloadActiveCount",{"n01PayloadActiveCount","payloadActiveCount","payload_active_count"}},{"groupReadBytes",{"n01GroupReadBytes","groupReadBytes","group_read_bytes"}},{"groupWriteBytes",{"n01GroupWriteBytes","groupWriteBytes","group_write_bytes"}},{"usesSgaptRepresentation",{"n01UsesSgaptRepresentation","usesSgaptRepresentation"}},{"independentBaselineFrameCount",{"n01IndependentBaselineFrameCount","independentBaselineFrameCount"}},{"payloadAllocatedCount",{"n01PayloadAllocatedCount","payloadAllocatedCount"}},{"payloadRetiredCount",{"n01PayloadRetiredCount","payloadRetiredCount"}},{"payloadReusedCount",{"n01PayloadReusedCount","payloadReusedCount"}}};
void walk(const Json& j,const std::set<std::string>& a,V& out,bool b){for(auto& kv:j.object){if(a.count(lower(kv.first))){auto n=num(kv.second,b);if(n)out.push_back(*n);}walk(kv.second,a,out,b);}for(auto& v:j.array)walk(v,a,out,b);}
V find(const Json& j,const std::vector<std::string>& a,bool b=true){std::set<std::string> keys;for(auto& k:a)keys.insert(lower(k));V v;walk(j,keys,v,b);return v;}
Json first(const Json& j,const std::vector<std::string>& a){auto v=find(j,a,false);return v.empty()?Json{}:real(v.front());}
Json maximum(const V& v){return v.empty()?Json{}:real(*std::max_element(v.begin(),v.end()));}
Json mean(const V& v){return v.empty()?Json{}:real(summarize(v,16.6667).mean);}
Json median(const V& v){return v.empty()?Json{}:real(summarize(v,16.6667).median);}
Json percentile(V v,double q){if(v.empty())return {};std::sort(v.begin(),v.end());auto p=(v.size()-1)*q;auto l=static_cast<std::size_t>(std::floor(p)),h=static_cast<std::size_t>(std::ceil(p));return real(v[l]*(1-(p-l))+v[h]*(p-l));}
struct PyRandom{
    std::array<std::uint32_t,624> mt{};unsigned index=624;
    explicit PyRandom(std::uint32_t seed){
        mt[0]=19650218u;for(unsigned i=1;i<624;++i)mt[i]=1812433253u*(mt[i-1]^(mt[i-1]>>30))+i;
        unsigned i=1;for(unsigned k=0;k<624;++k){mt[i]=(mt[i]^((mt[i-1]^(mt[i-1]>>30))*1664525u))+seed;if(++i>=624){mt[0]=mt[623];i=1;}}
        for(unsigned k=0;k<623;++k){mt[i]=(mt[i]^((mt[i-1]^(mt[i-1]>>30))*1566083941u))-i;if(++i>=624){mt[0]=mt[623];i=1;}}mt[0]=0x80000000u;
    }
    std::uint32_t next(){
        if(index==624){for(unsigned i=0;i<624;++i){auto y=(mt[i]&0x80000000u)|(mt[(i+1)%624]&0x7fffffffu);mt[i]=mt[(i+397)%624]^(y>>1)^((y&1)?0x9908b0dfu:0);}index=0;}
        auto y=mt[index++];y^=y>>11;y^=(y<<7)&0x9d2c5680u;y^=(y<<15)&0xefc60000u;y^=y>>18;return y;
    }
    double random(){auto a=next()>>5,b=next()>>6;return (double(a)*67108864.0+b)/9007199254740992.0;}
};
std::size_t randomIndex(PyRandom& r,std::size_t n){unsigned bits=0;for(auto x=n;x;x>>=1)++bits;need(bits>0&&bits<=32,"Bootstrap size limit");for(;;){auto v=r.next()>>(32-bits);if(v<n)return v;}}
Json bootstrap(const V& v,unsigned samples,double confidence,unsigned seed){
    if(v.empty())return Json::record({{"n",Json::number(0)},{"mean",Json{}},{"lower",Json{}},{"upper",Json{}}});
    PyRandom r(seed);V draws;draws.reserve(samples);for(unsigned i=0;i<samples;++i){long double sum=0;for(std::size_t j=0;j<v.size();++j)sum+=v[randomIndex(r,v.size())];draws.push_back(double(sum/v.size()));}
    auto alpha=(1-confidence)*.5;return Json::record({{"n",Json::number(v.size())},{"mean",mean(v)},{"lower",percentile(draws,alpha)},{"upper",percentile(draws,1-alpha)}});
}
Rows extract(const Json& j){
    auto& a=get(j,"results");need(a.kind==Json::Kind::Array,"Matrix results missing");Rows r;
    for(auto& v:a.array){if(v.kind!=Json::Kind::Object)continue;auto row=Json::record({{"profile",get(j,"profile")},{"caseId",get(v,"caseId")},{"variant",get(v,"variant")},{"scenario",get(v,"scenario")},{"seed",get(v,"seed")},{"repetition",v.object.count("repetition")?get(v,"repetition"):Json::number(0)},{"ok",Json::boolean(yes(v,"ok"))},{"error",get(v,"error")}});for(auto& kv:aliases)row.object[kv.first]=first(v,kv.second);r.push_back(row);}return r;
}
Rows select(const Rows& a,const std::string& v,bool passed=false){Rows r;for(auto& x:a)if(str(x,"variant")==v&&(!passed||yes(x,"ok")))r.push_back(x);return r;}
V numbers(const Rows& a,const std::string& k){V v;for(auto& x:a){auto n=num(get(x,k));if(n)v.push_back(*n);}return v;}
Json variant(const Rows& a,const std::string& v){
    auto all=select(a,v),passed=select(a,v,true);std::map<std::string,Json> m;
    for(auto& kv:aliases){auto n=numbers(passed,kv.first);m[kv.first]=Json::record({{"n",Json::number(n.size())},{"mean",mean(n)},{"median",median(n)},{"p95",percentile(n,.95)},{"maximum",maximum(n)}});}
    return Json::record({{"runCount",Json::number(all.size())},{"passedRunCount",Json::number(passed.size())},{"failedRunCount",Json::number(all.size()-passed.size())},{"failureRate",all.empty()?Json{}:real(double(all.size()-passed.size())/all.size())},{"metrics",Json::record(m)}});
}
V paired(const Rows& a,const std::string& metric){
    using Key=std::tuple<std::string,std::string,std::string>;std::map<Key,std::map<std::string,double>> idx;
    for(auto& v:a){auto n=num(get(v,metric));auto method=str(v,"variant");if(yes(v,"ok")&&n&&(method=="P"||method=="B8"))need(idx[{str(v,"scenario"),str(v,"seed"),str(v,"repetition")}].emplace(method,*n).second,"Duplicate paired metric identity");}
    V r;for(auto& kv:idx)if(kv.second.size()==2)r.push_back(kv.second.at("P")-kv.second.at("B8"));return r;
}
Json gates(const Rows& q,const Rows& p){
    auto qa=select(q,"P"),pa=select(p,"P"),qp=select(q,"P",true),pp=select(p,"P",true);auto fsr=numbers(qp,"falseStaticRate"),delta=paired(p,"p95FrameMilliseconds");auto b1=select(p,"B1",true),b8=select(p,"B8",true);b1.insert(b1.end(),b8.begin(),b8.end());
    bool clean=!b1.empty();for(auto& r:b1){clean=clean&&num(get(r,"usesSgaptRepresentation")).value_or(-1)==0&&num(get(r,"independentBaselineFrameCount")).value_or(0)>0;for(auto k:{"payloadActiveCount","payloadAllocatedCount","payloadRetiredCount","payloadReusedCount"})clean=clean&&num(get(r,k)).value_or(-1)==0;}
    return Json::record({{"allProposalRunsPassed",Json::boolean(!qa.empty()&&!pa.empty()&&qa.size()==qp.size()&&pa.size()==pp.size())},{"falseStaticRateAtMostPointOnePercent",Json::boolean(!fsr.empty()&&*std::max_element(fsr.begin(),fsr.end())<=.001)},{"pairedP95ImprovesB8",Json::boolean(!delta.empty()&&num(mean(delta)).value_or(0)<0)},{"independentBaselinesUncontaminated",Json::boolean(clean)},{"evidenceAvailable",Json::record({{"qualityProposalRuns",Json::number(qa.size())},{"performanceProposalRuns",Json::number(pa.size())},{"falseStaticSamples",Json::number(fsr.size())},{"pairedP95Samples",Json::number(delta.size())},{"independentBaselineRuns",Json::number(b1.size())}})}});
}
const std::vector<std::string> gateKeys={"allProposalRunsPassed","falseStaticRateAtMostPointOnePercent","pairedP95ImprovesB8","independentBaselinesUncontaminated"};
bool gatePassed(const Json& g){for(auto& k:gateKeys)if(!yes(g,k))return false;return true;}
struct Audit{
    Rows issues;
    void add(const std::string& code,const std::string& msg,const fs::path& p){issues.push_back(Json::record({{"severity",Json::string("error")},{"code",Json::string(code)},{"message",Json::string(msg)},{"path",path(p)}}));}
    void check(bool ok,const std::string& code,const std::string& msg,const fs::path& p){if(!ok)add(code,msg,p);}
    Json load(const fs::path& p,const char* code){try{return read(p);}catch(const std::exception& e){add(code,e.what(),p);return {};}}
    void truth(const Json& j,const std::string& k,const std::string& code,const fs::path& p){if(j.kind!=Json::Kind::Null)check(yes(j,k),code,k+" is not true",p);}
    void text(const fs::path& p,const char* code){try{auto s=lower(readFile(p));check(s.find_first_not_of(" \r\n\t")!=std::string::npos,code,"Empty text artifact",p);for(auto re:{R"(\bbuild\s+failed\b)",R"(\bfatal\s+error\b)",R"(:\s*error\b)",R"(\b[1-9][0-9]*\s+error(?:s|\(s\))?\b)",R"(\btest(?:s)?\s+failed\b)"})check(!std::regex_search(s,std::regex(re)),code,"Artifact contains failure marker",p);}catch(const std::exception& e){add(code,e.what(),p);}}
};
void matrix(const Json& j,Audit& a,const fs::path& p,const std::set<std::string>& variants,const std::set<std::string>& scenarios,bool main,bool det){
    if(j.kind==Json::Kind::Null)return;a.truth(j,"passed",main?"E_MATRIX_FAILED":"E_AUX_MATRIX_FAILED",p);
    const auto& rows=get(j,"results");if(rows.kind!=Json::Kind::Array||rows.array.empty()){a.add(main?"E_MATRIX_EMPTY":"E_AUX_MATRIX_EMPTY","No run results",p);return;}
    std::set<std::string> v,s;Rows independent;
    for(auto& r:rows.array){if(!yes(r,"ok")){a.add("E_FAILED_RUNS","Failed run "+str(r,"caseId"),p);continue;}v.insert(str(r,"variant"));s.insert(str(r,"scenario"));if(str(r,"variant")=="B1"||str(r,"variant")=="B8")independent.push_back(r);}
    for(auto& k:variants)a.check(v.count(k)!=0,main?"E_REQUIRED_VARIANTS":"E_AUX_VARIANTS","Missing successful variant "+k,p);
    for(auto& k:scenarios)a.check(s.count(k)!=0,"E_AUX_SCENARIOS","Missing successful scenario "+k,p);
    if(det){auto& d=get(j,"determinismIssues");a.check(d.kind==Json::Kind::Null||(d.kind==Json::Kind::Array&&d.array.empty()),"E_DETERMINISM_ISSUES","Determinism mismatch",p);}
    if(!main)return;
    for(auto& kv:std::map<std::string,std::vector<std::string>>{{"invalidPayloadIndex",{"n01InvalidPayloadIndexCount","invalidPayloadIndexCount"}},{"duplicatePayloadOwner",{"n01DuplicatePayloadOwnerCount","duplicatePayloadOwnerCount"}},{"nan",{"nanStateCount","n01NaNCount","nanCount"}},{"inf",{"infiniteStateCount","n01InfCount","infCount"}},{"fatal",{"fatalFailure","fatalRuntimeFailureCount"}},{"determinismMismatch",{"determinismMismatchCount"}}}){
        auto n=find(j,kv.second);a.check(!n.empty(),"E_METRIC_UNAVAILABLE",kv.first,p);a.check(std::all_of(n.begin(),n.end(),[](double v){return v==0;}),"E_HARD_ZERO_VIOLATION",kv.first,p);
    }
    a.check(!independent.empty(),"E_INDEPENDENT_BASELINE_MISSING","No independent baseline rows",p);
    for(auto& r:independent){auto uses=find(r,{"n01UsesSgaptRepresentation"}),frames=find(r,{"n01IndependentBaselineFrameCount"}),payload=find(r,{"n01PayloadActiveCount","n01PayloadAllocatedCount","n01PayloadRetiredCount","n01PayloadReusedCount"});
        a.check(!uses.empty()&&!frames.empty()&&*std::max_element(frames.begin(),frames.end())>0,"E_BASELINE_ROUTE_UNPROVEN",str(r,"caseId"),p);
        a.check(std::all_of(uses.begin(),uses.end(),[](double x){return x==0;}),"E_BASELINE_SGAPT_CONTAMINATION",str(r,"caseId"),p);
        a.check(!payload.empty()&&std::all_of(payload.begin(),payload.end(),[](double x){return x==0;}),"E_BASELINE_PAYLOAD_CONTAMINATION",str(r,"caseId"),p);
    }
}
}
int legacyNoveltyReport(const Json& cfg){
    auto qualityPath=fs::canonical(fs::path(wide(str(cfg,"matrix_summary"))));auto perfPath=str(cfg,"performance_matrix_summary").empty()?qualityPath:fs::canonical(fs::path(wide(str(cfg,"performance_matrix_summary"))));
    auto out=fs::absolute(fs::path(wide(str(cfg,"output"))));auto q=read(qualityPath),p=read(perfPath);auto qr=extract(q),pr=extract(p),rows=qr;if(qualityPath!=perfPath)rows.insert(rows.end(),pr.begin(),pr.end());
    double samples=num(get(cfg,"bootstrap_samples")).value_or(10000),confidence=num(get(cfg,"confidence")).value_or(.95),seed=num(get(cfg,"seed")).value_or(20260728);
    need(samples>=1&&samples<=1000000&&std::floor(samples)==samples&&confidence>0&&confidence<1&&seed>=0&&seed<=4294900000.0&&std::floor(seed)==seed,"Invalid bootstrap settings");
    std::set<std::string> variants;for(auto& r:rows)if(!str(r,"variant").empty())variants.insert(str(r,"variant"));std::map<std::string,Json> summaries,pairs;
    for(auto& v:variants)summaries[v]=Json::record({{"quality",variant(qr,v)},{"performance",variant(pr,v)}});
    for(auto& kv:aliases){unsigned metricSeed=static_cast<unsigned>(seed);for(unsigned char c:kv.first)metricSeed+=c;auto& a=kv.first.find("FrameMilliseconds")!=std::string::npos?pr:qr;auto diff=paired(a,kv.first);pairs[kv.first]=Json::record({{"definition",Json::string("P minus B8; negative favors P")},{"bootstrapMeanDifference",bootstrap(diff,static_cast<unsigned>(samples),confidence,metricSeed)}});}
    auto g=gates(qr,pr);bool passed=gatePassed(g);
    auto report=Json::record({{"schema",Json::string("hairgpu-novelty01-formal-report-v1")},{"source",Json::record({{"quality",path(qualityPath)},{"performance",path(perfPath)}})},{"profile",Json::record({{"quality",get(q,"profile")},{"performance",get(p,"profile")}})},{"failedRunsRetained",Json::boolean(true)},{"warmupExcludedByRunner",Json::boolean(true)},{"bootstrapSamples",Json::number(static_cast<unsigned>(samples))},{"confidence",real(confidence)},{"variants",Json::record(summaries)},{"pairedPMinusB8",Json::record(pairs)},{"gates",g}});
    fs::create_directories(out);need(!fs::exists(out/L"novelty01_formal_report.json")&&!fs::exists(out/L"novelty01_formal_rows.csv"),"Legacy report already exists");
    std::vector<std::string> columns={"profile","caseId","variant","scenario","seed","repetition","ok","error"};for(auto& kv:aliases)columns.push_back(kv.first);
    std::vector<std::vector<std::string>> table{columns};for(auto& r:rows){std::vector<std::string> row;for(auto& c:columns)row.push_back(get(r,c).scalar);table.push_back(row);}writeNewFile(out/L"novelty01_formal_rows.csv",dumpCsv(table));writeNewJson(out/L"novelty01_formal_report.json",report);
    std::cout<<dumpJson(Json::record({{"passed",Json::boolean(passed)},{"gates",g}}))<<"\n";return passed||!yes(cfg,"strict_gates")?0:2;
}
int legacyNoveltyGate(const fs::path& evidence,const fs::path& output,bool allowMissingGtx){
    auto root=fs::canonical(evidence);Audit a;auto p=root/L"novelty01_preflight.json",r=root/L"novelty01_resource_audit.json",m=root/L"novelty01_matrix_summary.json",perf=root/L"novelty01_performance_matrix_summary.json",det=root/L"novelty01_determinism_summary.json",soak=root/L"novelty01_soak_summary.json",report=root/L"novelty01_formal_report.json",gtx=root/L"novelty01_gtx1660_summary.json";
    auto pre=a.load(p,"E_PREFLIGHT_MISSING"),resource=a.load(r,"E_RESOURCE_MISSING"),main=a.load(m,"E_MATRIX_MISSING"),performance=a.load(perf,"E_PERFORMANCE_MATRIX_MISSING"),d=a.load(det,"E_DETERMINISM_MATRIX_MISSING"),s=a.load(soak,"E_SOAK_MATRIX_MISSING"),rep=a.load(report,"E_REPORT_MISSING");
    a.truth(pre,"passed","E_PREFLIGHT_FAILED",p);a.truth(resource,"gtx1660SixGiBBudgetPassed","E_RESOURCE_BUDGET",r);
    matrix(main,a,m,{"B0","B1","B8","P"},{},true,false);matrix(performance,a,perf,{"B0","B1","B8","P"},{},false,false);matrix(d,a,det,{"P"},{},false,true);matrix(s,a,soak,{"P"},{"S15"},false,false);
    if(s.kind!=Json::Kind::Null){auto leaks=find(s,{"n01MemoryLeakSuspectCount","memoryLeakSuspectCount","payloadLeakCount","memoryLeakCount"}),growth=find(s,{"memoryGrowthMiB","privateBytesGrowthMiB","processPrivateBytesGrowthMiB","workingSetGrowthMiB","dxgiLocalUsageGrowthMiB","vramGrowthMiB"});a.check(!leaks.empty()||!growth.empty(),"E_SOAK_MEMORY_UNAVAILABLE","No soak memory evidence",soak);a.check(leaks.empty()||*std::max_element(leaks.begin(),leaks.end())<=0,"E_SOAK_MEMORY_LEAK","Memory leak",soak);a.check(growth.empty()||*std::max_element(growth.begin(),growth.end())<=32,"E_SOAK_MEMORY_GROWTH","Growth exceeds 32 MiB",soak);}
    if(rep.kind!=Json::Kind::Null){auto& g=get(rep,"gates");if(g.kind!=Json::Kind::Object)a.add("E_REPORT_GATES","Missing report gates",report);else for(auto& k:gateKeys)a.truth(g,k,"E_REPORT_GATE",report);}
    if(!allowMissingGtx)a.truth(a.load(gtx,"E_GTX1660_MISSING"),"passed","E_GTX1660_FAILED",gtx);
    a.text(root/L"release_x64_build.log","E_BUILD_LOG");a.text(root/L"native_self_test.log","E_NATIVE_LOG");
    auto fxc=root/L"fxc_entrypoints.json";
    if(fs::is_regular_file(fxc)){auto f=a.load(fxc,"E_FXC_LOG");if(f.kind!=Json::Kind::Null)a.check(yes(f,"passed")&&num(get(f,"failureCount")).value_or(1)==0,"E_FXC_FAILED","FXC failures",fxc);}
    else a.check(yes(pre,"passed")&&num(get(pre,"compiledShaderCount")).value_or(0)==55&&get(pre,"shaderCompilation").array.size()==55&&std::all_of(get(pre,"shaderCompilation").array.begin(),get(pre,"shaderCompilation").array.end(),[](const Json& x){return yes(x,"passed");}),"E_FXC_FAILED","Native preflight does not prove all 55 shaders",p);
    auto j=Json::record({{"schema",Json::string("hairgpu-novelty01-merge-gate-v1")},{"evidenceRoot",path(root)},{"passed",Json::boolean(a.issues.empty())},{"findingCount",Json::number(a.issues.size())},{"findings",Json::list(a.issues)}});
    auto out=fs::absolute(output);fs::create_directories(out.parent_path());writeNewJson(out,j);std::cout<<dumpJson(j)<<"\n";return a.issues.empty()?0:2;
}
void legacyNoveltySelfTest(){
    need(bootstrap({-2,-2,-2},100,.95,123).object.at("upper").scalar=="-2","Legacy bootstrap");
    need(!gatePassed(gates({},{})),"Empty gate accepted");
    auto root=fs::temp_directory_path()/(L"HairLegacyNovelty_"+std::to_wstring(GetCurrentProcessId())+L"_"+std::to_wstring(GetTickCount64()));need(fs::create_directory(root),"Legacy test directory");
    try{need(legacyNoveltyGate(root,root/L"gate.json",false)==2&&!yes(read(root/L"gate.json"),"passed"),"Missing evidence accepted");}catch(...){std::error_code ec;fs::remove_all(root,ec);throw;}fs::remove_all(root);
}
}
