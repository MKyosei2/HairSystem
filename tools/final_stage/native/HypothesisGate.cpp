#include "Foundation.h"
#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <optional>
#include <random>
#include <set>
#include <stdexcept>
#include <tuple>
namespace experiment {
namespace {
const Json null;
const Json& get(const Json& j,const std::string& k){auto i=j.object.find(k);return i==j.object.end()?null:i->second;}
std::string str(const Json& j,const std::string& k){return get(j,k).scalar;}
std::optional<double> num(const Json& j){if(j.kind!=Json::Kind::Number)return {};double v=0;auto r=std::from_chars(j.scalar.data(),j.scalar.data()+j.scalar.size(),v);if(r.ec!=std::errc{}||r.ptr!=j.scalar.data()+j.scalar.size()||!std::isfinite(v))return {};return v;}
bool truth(const Json& j){if(j.kind==Json::Kind::Number)return num(j).value_or(0)!=0;if(j.kind==Json::Kind::Bool)return j.scalar=="true";return !j.array.empty()||!j.object.empty()||(j.kind==Json::Kind::String&&!j.scalar.empty());}
bool eq(const Json& a,const Json& b){auto x=num(a),y=num(b);return x&&y?*x==*y:dumpJson(a)==dumpJson(b);}
bool zero(const Json& j){return num(j).has_value()&&*num(j)==0;}
bool less(const Json& a,const Json& b){auto x=num(a),y=num(b);return x&&y&&*x<*y;}
Json real(double d){if(!std::isfinite(d))throw std::runtime_error("Nonfinite hypothesis statistic");char b[96];auto r=std::to_chars(b,b+sizeof(b),d);if(r.ec!=std::errc{})throw std::runtime_error("Numeric format");return parseJson(std::string_view(b,r.ptr-b));}
const Json& nov(const Json& r){return get(r,"novelty");}
const Json& controls(const Json& r){return get(nov(r),"actual_controls");}
const Json& counter(const Json& r,const std::string& name){return get(get(nov(r),"counter_sum"),name);}
bool local(const Json& r){auto& n=nov(r);return num(get(n,"route_rows")).has_value()&&eq(get(n,"route_rows"),get(n,"expected_route_rows"))&&num(get(n,"distinct_partial_counter_frames")).value_or(0)>=5&&num(get(n,"counter_coverage_of_partial")).value_or(0)>=.25;}
bool covered(const Json& n){auto i=num(get(n,"reference_issued_frames")),r=num(get(n,"reference_resolved_frames"));return i&&r&&*i>0&&*r / *i>=.9&&*r / *i<=1;}
std::optional<bool> quality(const Json& row){
    auto& n=nov(row);auto& q=get(n,"quality_cumulative");auto m=num(get(q,"max_mm")),f=num(get(q,"false_static")),i=num(get(q,"invalid_samples"));
    if(truth(get(controls(row),"same_follower_reference"))||!truth(get(q,"samples"))||!truth(get(q,"static_samples"))||!m||!f||!i||!covered(n))return {};
    return *i==0&&*f==0&&*m<=.5;
}
Json runtime(const Json& r){auto c=get(r,"runtime_controls");if(c.kind!=Json::Kind::Object)return {};for(auto k:{"HAIRGPU_N01_GROUND_TRUTH","HAIRGPU_N01_GROUND_TRUTH_INTERVAL","HAIRGPU_N01_APPLIED_INPUT_AUDIT"})c.object.erase(k);return c;}
using Key=std::array<std::string,6>;
Key key(const Json& r,std::string variant){return {str(r,"arm"),str(r,"profile"),str(r,"scenario"),str(r,"seed"),str(r,"repetition"),std::move(variant)};}
using QKey=std::array<std::string,4>;
QKey qkey(const Json& r){return {str(r,"scenario"),str(r,"control"),str(r,"seed"),str(r,"repetition")};}
// Match CPython integer-seeded MT19937 random() and choices() index calculation.
// init_by_array for the single 32-bit seed, then standard MT twist.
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
Json ci(const std::vector<std::pair<std::string,double>>& values){
    // Seeds are numeric in the experiment schema, ordered numerically.
    std::map<double,std::vector<double>> clusters;
    for(auto& p:values){auto n=num(parseJson(p.first));if(n)clusters[*n].push_back(p.second);}
    if(clusters.size()<3)return {};
    std::vector<double> means;for(auto& kv:clusters){long double sum=0;for(auto v:kv.second)sum+=v;means.push_back(double(sum/kv.second.size()));}
    PyRandom rng(20261205);std::vector<double> draws;draws.reserve(4000);
    for(unsigned i=0;i<4000;++i){long double sum=0;for(unsigned j=0;j<means.size();++j)sum+=means[static_cast<std::size_t>(rng.random()*means.size())];draws.push_back(double(sum/means.size()));}
    std::sort(draws.begin(),draws.end());return Json::list({real(draws[99]),real(draws[3899])});
}
Json result(std::string status,std::string detail){return Json::record({{"status",Json::string(status)},{"detail",Json::string(detail)}});}
Json aggregate(std::vector<Json> findings,std::vector<Json> missing){
    if(findings.empty()&&missing.empty())missing.push_back(Json::string("No eligible measurement pairs or reference runs"));
    std::set<std::string> statuses;for(auto& v:findings)statuses.insert(str(v,"status"));
    return Json::record({{"status",Json::string(statuses==std::set<std::string>{"SUPPORTED"}&&missing.empty()?"SUPPORTED":statuses==std::set<std::string>{"NOT_SUPPORTED"}?"NOT_SUPPORTED":"INCONCLUSIVE")},{"scope",Json::string("evaluated conditions only; not universal or an award claim")},{"conditions",Json::list(findings)},{"unresolved",Json::list(missing)}});
}
}
Json hypothesisGate(const Json& in){
    const auto& rows=get(in,"rows");const auto& pairs=get(in,"pairs");if(rows.kind!=Json::Kind::Array||pairs.kind!=Json::Kind::Array)throw std::runtime_error("Expected hypothesis rows and pairs");
    std::map<Key,const Json*> index;std::vector<const Json*> valid;
    for(auto& r:rows.array)if(str(r,"status")=="OBSERVED"){if(!index.emplace(key(r,str(r,"variant")),&r).second)throw std::runtime_error("Duplicate observed identity");valid.push_back(&r);}
    std::map<std::array<std::string,3>,std::vector<const Json*>> groups;
    std::map<QKey,std::vector<const Json*>> qualityPairs;
    for(auto& p:pairs.array){auto profile=str(p,"profile");if(profile=="formal"||profile=="smoke"||profile=="pilot")qualityPairs[qkey(p)].push_back(&p);if(profile=="performance")groups[{str(p,"arm"),str(p,"scenario"),str(p,"control")}].push_back(&p);}
    std::map<std::string,std::vector<Json>> out,missing;
    const std::map<std::string,std::string> hypotheses={{"B0","H1"},{"A1","H2"},{"A8","H4"},{"A12","H5"}};
    auto lookup=[&](const Json& p,const std::string& variant){auto i=index.find(key(p,variant));return i==index.end()?static_cast<const Json*>(nullptr):i->second;};
    for(auto& kv:groups){
        auto [arm,scenario,control]=kv.first;auto h=hypotheses.find(control);if(h==hypotheses.end())continue;auto hypothesis=h->second,detail=arm+"/"+scenario+"/"+control;
        auto& comparisons=kv.second;std::set<std::string> seeds,eligible;
        for(auto p:comparisons)seeds.insert(str(*p,"seed"));
        if(seeds.size()<3){missing[hypothesis].push_back(Json::string(detail+": too few independent paired runs"));continue;}
        std::vector<bool> conditions;std::vector<std::pair<std::string,double>> timing;
        for(auto p:comparisons){
            auto pr=lookup(*p,"P"),ba=lookup(*p,control);if(!pr||!ba)continue;
            auto rp=runtime(*pr),rb=runtime(*ba);std::vector<const Json*> qmatches;
            for(auto q:qualityPairs[qkey(*p)]){
                auto qp=lookup(*q,"P"),qb=lookup(*q,control);
                if(!qp||!qb||!zero(get(*q,"actual_input_mismatch_frames"))||!truth(get(*p,"source_identity"))||!eq(get(*p,"source_identity"),get(*q,"source_identity"))||!truth(rp)||!truth(rb)||!eq(runtime(*qp),rp)||!eq(runtime(*qb),rb))continue;
                bool same=true;for(auto k:{"group_count","groups_per_block","payload_capacity","compact_follower_points","dynamic_ratio_threshold","gpu_only_timing"})same=same&&eq(get(controls(*qp),k),get(controls(*pr),k));
                if(same)qmatches.push_back(qp);
            }
            if(qmatches.empty())continue;
            bool anyQuality=false,allQuality=true;
            for(auto q:qmatches){auto x=quality(*q);if(x){anyQuality=true;allQuality=allQuality&&*x;}}
            std::optional<double> delta;std::optional<bool> pass;
            if(hypothesis=="H1"){
                if(!local(*pr)||!truth(counter(*pr,"static_reuse"))||!anyQuality)continue;
                delta=num(get(*p,"delta_p95_ms_P_minus_control"));if(delta)pass=allQuality&&*delta<0;
            }else if(hypothesis=="H2"){
                auto& pa=get(*pr,"allocation_inventory");auto& ab=get(*ba,"allocation_inventory");auto& pm=get(*pr,"memory");auto& bm=get(*ba,"memory");
                if(!truth(pa)||!truth(ab)||!truth(pm)||!truth(bm)||!local(*pr))continue;
                bool ok=true;for(auto k:{"peakProcessPrivateMiB","peakDxgiLocalUsageMiB"})ok=ok&&num(get(pm,k)).has_value()&&num(get(bm,k)).has_value();
                for(auto k:{"payload_bytes","requested_bytes"})ok=ok&&num(get(pa,k)).has_value()&&num(get(ab,k)).has_value();if(!ok)continue;
                pass=less(get(pa,"payload_bytes"),get(ab,"payload_bytes"))&&less(get(pa,"requested_bytes"),get(ab,"requested_bytes"))&&less(get(pm,"peakProcessPrivateMiB"),get(bm,"peakProcessPrivateMiB"))&&less(get(pm,"peakDxgiLocalUsageMiB"),get(bm,"peakDxgiLocalUsageMiB"));
            }else if(hypothesis=="H4"){
                if(!local(*pr)||!local(*ba)||!truth(counter(*pr,"block_skipped"))||!anyQuality)continue;
                delta=num(get(get(*p,"gpu_pass_p95_delta_ms"),"blockClassificationGpuMilliseconds"));if(!delta)continue;
                auto coverage=[](const Json& r){return num(get(get(get(get(r,"performance"),"gpu_passes"),"blockClassificationGpuMilliseconds"),"coverage")).value_or(0);};
                if(coverage(*pr)<.25||coverage(*ba)<.25)continue;pass=*delta<0&&allQuality;
            }else{
                auto& n=nov(*pr);if(!truth(get(n,"full_dynamic_frames"))||!local(*ba)||!num(get(n,"route_rows"))||!eq(get(n,"route_rows"),get(n,"expected_route_rows")))continue;
                delta=num(get(*p,"delta_p95_ms_P_minus_control"));if(delta)pass=*delta<0;
            }
            if(pass){conditions.push_back(*pass);eligible.insert(str(*p,"seed"));if(delta)timing.emplace_back(str(*p,"seed"),*delta);}
        }
        if(eligible.size()<3||conditions.size()!=comparisons.size())missing[hypothesis].push_back(Json::string(detail+": incomplete path, quality, input or metric coverage"));
        else{
            auto bounds=ci(timing);bool all=std::all_of(conditions.begin(),conditions.end(),[](bool b){return b;});
            auto r=result(!all?"NOT_SUPPORTED":hypothesis=="H2"||(bounds.array.size()==2&&num(bounds.array[1]).value_or(0)<0)?"SUPPORTED":"INCONCLUSIVE",detail);
            r.object["paired_runs"]=Json::number(conditions.size());r.object["independent_seeds"]=Json::number(eligible.size());r.object["passed_pairs"]=Json::number(std::count(conditions.begin(),conditions.end(),true));r.object["timing_delta_ci95"]=bounds;r.object["rule"]=Json::string("complete matched seed pairs, quality gates and negative timing CI for timing hypotheses");out[hypothesis].push_back(r);
        }
    }
    for(auto row:valid){
        auto& n=nov(*row);if(!truth(get(controls(*row),"same_follower_reference")))continue;
        auto detail=str(*row,"arm")+"/"+str(*row,"case");auto& render=get(*row,"render_cache");
        auto count=num(get(n,"follower_reference_samples_cumulative")),invalid=num(get(n,"invalid_follower_reference_samples_cumulative")),error=num(get(n,"follower_max_error_mm_cumulative")),writes=num(counter(*row,"follower_written")),source=num(get(n,"distinct_partial_counter_frames"));
        if(!local(*row)||!truth(get(controls(*row),"compact_follower_points"))||!covered(n)||!count||*count<=0||!invalid||!error||!writes||!source||get(render,"validation_available").kind!=Json::Kind::Bool||!truth(get(render,"validation_available"))||num(get(render,"checked_points")).value_or(0)<=0||num(get(render,"partial_frames")).value_or(0)<=0){
            missing["H3"].push_back(Json::string(detail+": compact path/reference/cache validation not fully observed"));continue;}
        bool pass=*invalid==0&&*error<=.5&&zero(get(render,"mismatched_points"))&&zero(get(render,"nonfinite_points"))&&*writes<*source*96000*127;
        auto r=result(pass?"SUPPORTED":"NOT_SUPPORTED",detail);
        r.object["follower_samples"]=real(*count);r.object["max_error_mm"]=real(*error);r.object["checked_cache_points"]=get(render,"checked_points");r.object["actual_nonroot_writes"]=real(*writes);r.object["observed_source_frames"]=real(*source);r.object["scope"]=Json::string("one-step same-equation Follower and render cache, not independent Guide trajectory");out["H3"].push_back(r);
    }
    std::map<std::string,Json> resultMap;
    for(auto h:{"H1","H2","H3","H4","H5"})resultMap[h]=aggregate(out[h],missing[h]);
    resultMap["criteria"]=parseJson(R"({"minimum_paired_runs":3,"minimum_distinct_partial_samples":5,"minimum_partial_counter_coverage":0.25,"reference_max_mm":0.5,"minimum_reference_frame_coverage":0.90,"frozen_follower_nonroot_points":12192000})");
    return Json::record(resultMap);
}
void hypothesisSelfTest(){
    auto r=hypothesisGate(parseJson(R"({"rows":[],"pairs":[]})"));
    for(auto h:{"H1","H2","H3","H4","H5"})if(str(get(r,h),"status")!="INCONCLUSIVE")throw std::runtime_error("Unobserved hypothesis accepted");
    if(ci({{"1",-2},{"1",-2},{"1",-2}}).kind!=Json::Kind::Null||dumpJson(ci({{"1",-2},{"2",-2},{"3",-2}}))!="[-2,-2]")throw std::runtime_error("Seed cluster CI");
    auto in=parseJson(R"({"pairs":[],"rows":[{"status":"OBSERVED","arm":"test","case":"one","profile":"formal","scenario":"S01","seed":1,"repetition":1,"variant":"P","novelty":{"actual_controls":{"same_follower_reference":true,"compact_follower_points":true},"route_rows":10,"expected_route_rows":10,"distinct_partial_counter_frames":5,"counter_coverage_of_partial":1,"reference_issued_frames":10,"reference_resolved_frames":10,"follower_reference_samples_cumulative":100,"invalid_follower_reference_samples_cumulative":0,"follower_max_error_mm_cumulative":0.1,"counter_sum":{"follower_written":10}},"render_cache":{"validation_available":true,"checked_points":100,"partial_frames":5,"mismatched_points":0,"nonfinite_points":0}}]})");
    if(str(get(hypothesisGate(in),"H3"),"status")!="SUPPORTED")throw std::runtime_error("H3 fixture");
    in.object["rows"].array[0].object["render_cache"].object["mismatched_points"]=Json::number(1);
    if(str(get(hypothesisGate(in),"H3"),"status")!="NOT_SUPPORTED")throw std::runtime_error("H3 mismatch");
}
}
