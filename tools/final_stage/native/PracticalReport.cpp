#include "Foundation.h"
#include <algorithm>
#include <charconv>
#include <cmath>
#include <iostream>
#include <optional>
#include <set>
#include <stdexcept>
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
Json path(const fs::path& p){return Json::string(utf8(p.wstring()));}
void need(bool b,const char* m){if(!b)throw std::runtime_error(m);}
std::string upper(std::string s){for(auto& c:s)if(c>='a'&&c<='z')c=static_cast<char>(c-'a'+'A');return s;}
std::optional<double> number(const Json& j){
    if(j.kind!=Json::Kind::String&&j.kind!=Json::Kind::Number)return {};
    double d=0;auto r=std::from_chars(j.scalar.data(),j.scalar.data()+j.scalar.size(),d);
    if(r.ec!=std::errc{}||r.ptr!=j.scalar.data()+j.scalar.size()||!std::isfinite(d))return {};return d;
}
std::optional<double> value(const Json& j,std::initializer_list<const char*> keys){for(auto k:keys){auto n=number(get(j,k));if(n)return n;}return {};}
Json real(double d){need(std::isfinite(d),"Nonfinite practical statistic");char b[96];auto r=std::to_chars(b,b+sizeof(b),d);need(r.ec==std::errc{},"Number serialization");return parseJson(std::string_view(b,r.ptr-b));}
Json opt(std::optional<double> d){return d?real(*d):Json{};}
using Rows=std::vector<Json>;
Rows csv(const fs::path& p){
    if(p.empty())return {};auto a=parseCsv(readFile(p));Rows rows;if(a.empty())return rows;
    std::set<std::string> cols(a[0].begin(),a[0].end());need(cols.size()==a[0].size(),"Duplicate CSV column");
    for(std::size_t i=1;i<a.size();++i){need(a[i].size()==a[0].size(),"CSV row width mismatch");std::map<std::string,Json> r;for(std::size_t k=0;k<a[0].size();++k)r[a[0][k]]=Json::string(a[i][k]);rows.push_back(Json::record(r));}return rows;
}
std::vector<double> vals(const Rows& rows,std::initializer_list<const char*> keys){std::vector<double> r;for(auto& j:rows){auto n=value(j,keys);if(n)r.push_back(*n);}return r;}
Json med(std::vector<double> a){if(a.empty())return {};return real(summarize(a,16.6667).median);}
Json pct(std::vector<double> a,double q){if(a.empty())return {};std::sort(a.begin(),a.end());return real(a[std::min(a.size()-1,static_cast<std::size_t>(std::ceil(a.size()*q)-1))]);}
Json maxv(const std::vector<double>& a){return a.empty()?Json{}:real(*std::max_element(a.begin(),a.end()));}
Json last(const std::vector<double>& a){return a.empty()?Json{}:real(a.back());}
bool suffix(std::wstring s,std::wstring k){return s.size()>=k.size()&&s.substr(s.size()-k.size())==k;}
std::vector<fs::path> files(const fs::path& root,const wchar_t* end){
    std::vector<fs::path> r;for(auto& e:fs::recursive_directory_iterator(root)){auto a=GetFileAttributesW(e.path().c_str());need(a!=INVALID_FILE_ATTRIBUTES&&!(a&FILE_ATTRIBUTE_REPARSE_POINT),"Reparse path in report");if(e.is_regular_file()&&suffix(e.path().filename().wstring(),end))r.push_back(e.path());}std::sort(r.begin(),r.end());return r;
}
fs::path partner(const fs::path& p,const wchar_t* end){auto n=p.filename().wstring();n.resize(n.size()-std::wstring(L"_thesis_edits.csv").size());auto f=p.parent_path()/(n+end);return fs::is_regular_file(f)?f:fs::path{};}
Rows window(const Rows& rows,double start,unsigned size){Rows r;for(auto& j:rows){auto n=value(j,{"globalFrameIndex","sourceFrameIndex","measuredFrameIndex","frame","source_frame"});if(n&&std::trunc(*n)>=start&&std::trunc(*n)<=start+size)r.push_back(j);}return r;}
void table(const fs::path& p,const Rows& rows){
    std::set<std::string> cols;for(auto& r:rows)for(auto& v:r.object)cols.insert(v.first);std::vector<std::vector<std::string>> a{{cols.begin(),cols.end()}};
    for(auto& r:rows){std::vector<std::string> row;for(auto& c:cols)row.push_back(get(r,c).scalar);a.push_back(row);}writeNewFile(p,dumpCsv(a));
}
std::uint32_t le(const std::string& s,std::size_t p,unsigned n){need(p+n<=s.size(),"Truncated BMP header");std::uint32_t v=0;for(unsigned i=0;i<n;++i)v|=std::uint32_t(static_cast<unsigned char>(s[p+i]))<<(8*i);return v;}
struct Bmp{
    std::string bytes;std::uint64_t width,height,offset,stride,bpp;bool top;
    explicit Bmp(const fs::path& p):bytes(readFile(p)){
        need(bytes.size()>=54&&bytes.substr(0,2)=="BM","Not BMP");auto w=static_cast<std::int32_t>(le(bytes,18,4)),h=static_cast<std::int32_t>(le(bytes,22,4));auto bits=le(bytes,28,2);
        need(w>0&&h!=0&&(bits==24||bits==32)&&le(bytes,30,4)==0&&le(bytes,26,2)==1,"Unsupported BMP");
        width=w;height=h<0?-std::int64_t(h):h;top=h<0;offset=le(bytes,10,4);bpp=bits/8;stride=((width*bits+31)/32)*4;
        need(offset>=54&&offset<=bytes.size()&&stride>0&&height<=(bytes.size()-offset)/stride,"Truncated BMP");
    }
    unsigned channel(std::uint64_t x,std::uint64_t y,unsigned c)const{return static_cast<unsigned char>(bytes[static_cast<std::size_t>(offset+(top?y:height-1-y)*stride+x*bpp+c)]);}
};
Rows visual(const fs::path& root){
    std::map<std::string,std::map<std::string,fs::path>> pairs;
    for(auto& p:files(root,L"_visual.bmp")){
        auto n=utf8(p.filename().wstring());std::string method;
        if(n.find("_B0_")!=std::string::npos)method="B0";else if(n.find("_P_")!=std::string::npos)method="P";else continue;
        auto k="_"+method+"_";for(std::size_t i=0;(i=n.find(k,i))!=std::string::npos;){n.replace(i,k.size(),"_METHOD_");i+=8;}
        need(pairs[utf8(p.parent_path().parent_path().wstring())+"::"+n].emplace(method,p).second,"Duplicate visual partner");
    }
    Rows r;for(auto& kv:pairs){if(!kv.second.count("B0")||!kv.second.count("P"))continue;auto a=kv.second.at("B0"),b=kv.second.at("P");auto j=Json::record({{"a",path(a)},{"b",path(b)},{"pairKey",Json::string(kv.first)},{"comparable",Json::boolean(false)}});
        try{Bmp x(a),y(b);if(x.width!=y.width||x.height!=y.height)j.object["reason"]=Json::string("dimension_mismatch");
            else{double sq=0,sa=0;unsigned mx=0;for(std::uint64_t i=0;i<x.height;++i)for(std::uint64_t k=0;k<x.width;++k)for(unsigned c=0;c<3;++c){auto d=static_cast<unsigned>(std::abs(int(x.channel(k,i,c))-int(y.channel(k,i,c))));sq+=d*d;sa+=d;mx=std::max(mx,d);}
                auto n=double(x.width)*x.height*3;j.object["comparable"]=Json::boolean(true);j.object["width"]=Json::number(x.width);j.object["height"]=Json::number(x.height);j.object["meanAbsoluteChannelError"]=real(sa/n);j.object["rmsChannelError"]=real(std::sqrt(sq/n));j.object["maxChannelError"]=Json::number(mx);}
        }catch(const std::exception& e){j.object["reason"]=Json::string(e.what());}r.push_back(j);
    }return r;
}
const std::map<std::string,std::string> counters={{"dynamic","counter_0"},{"static_reuse","counter_1"},{"repair","counter_3"},{"follower_rebuilt_points","counter_43"},{"render_regenerated_vertices","counter_44"},{"dependency_fallback","counter_50"},{"render_fallback","counter_51"},{"transition_bytes","counter_52"},{"payload_read_bytes","counter_55"},{"payload_write_bytes","counter_56"}};
}
int practicalReport(const fs::path& input,const fs::path& output,unsigned size){
    auto root=fs::canonical(input),out=fs::absolute(output);
    for(auto f:{L"thesis_practical_episode_summary.csv",L"thesis_practical_case_method_summary.csv",L"thesis_practical_visual_pairs.json",L"thesis_practical_report.json"})need(!fs::exists(out/f),"Report output exists");
    Rows episodes,gaps,parity,ag;
    for(auto& ef:files(root,L"_thesis_edits.csv")){
        auto ff=partner(ef,L"_frames.csv"),nf=partner(ef,L"_novelty01.csv");auto fr=csv(ff),nr=csv(nf);
        for(auto e:csv(ef)){
            auto gap=[&](std::string reason){gaps.push_back(Json::record({{"editFile",path(ef)},{"episode",get(e,"episode")},{"reason",Json::string(reason)}}));};
            auto start=value(e,{"frame"});if(!start){gap("missing_episode_frame");continue;}
            auto fw=window(fr,std::trunc(*start),size),nw=window(nr,std::trunc(*start),size);auto method=upper(str(e,"method_label"));
            auto total=value(e,{"total_group_count"}).value_or(0),direct=value(e,{"direct_group_count"}).value_or(0);
            auto dyn=number(maxv(vals(nw,{"counter_0"}))),rep=number(maxv(vals(nw,{"counter_3"})));
            std::optional<double> updated;std::string source;
            if(method=="B0"&&total>0){updated=total;source="B0_full_dynamic_contract";}else if(dyn||rep){auto n=dyn.value_or(0)+rep.value_or(0);updated=total>0?std::min(total,n):n;source="counter_dynamic_plus_repair";}else source="missing_group_execution_evidence";
            auto ms=vals(fw,{"frameIntervalMilliseconds","renderFrameMilliseconds","frameMilliseconds"}),follower=vals(fw,{"followerReconstructionGpuMilliseconds"}),render=vals(fw,{"renderPreparationGpuMilliseconds"});
            auto row=e;auto& r=row.object;r["edit_file"]=path(ef);r["frame_csv"]=path(ff);r["novelty_csv"]=path(nf);r["updated_group_count"]=opt(updated);r["updated_group_source"]=Json::string(source);
            r["update_ratio"]=updated&&total?real(*updated/total):Json{};r["reuse_ratio"]=updated&&total?real(1-*updated/total):Json{};r["update_amplification"]=updated&&direct?real(*updated/direct):Json{};
            r["post_edit_frame_median_ms"]=med(ms);r["post_edit_frame_p95_ms"]=pct(ms,.95);r["post_edit_frame_p99_ms"]=pct(ms,.99);r["post_edit_frame_max_ms"]=maxv(ms);
            r["post_edit_over_16_6667_ratio"]=ms.empty()?Json{}:real(double(std::count_if(ms.begin(),ms.end(),[](double v){return v>16.6667;}))/ms.size());
            r["edit_to_first_present_ms"]=opt(value(e,{"edit_to_first_present_ms"}));r["post_edit_follower_gpu_median_ms"]=med(follower);r["post_edit_follower_gpu_p95_ms"]=pct(follower,.95);r["post_edit_render_prep_gpu_median_ms"]=med(render);r["post_edit_render_prep_gpu_p95_ms"]=pct(render,.95);
            for(auto k:{"position_rmse_mm","position_max_mm","follower_error_mm","render_error_mm","ground_truth_samples"})r[k]=last(vals(nw,{k}));
            // Keep full integer hash text rather than converting 64-bit hashes to double.
            for(auto kv:std::map<std::string,std::string>{{"state_sequence_hash","stateSequenceHash"},{"compaction_sequence_hash","compactionSequenceHash"},{"final_position_hash","finalPositionHash"}}){Json v;for(auto& frame:fw)if(!str(frame,kv.second).empty())v=get(frame,kv.second);r[kv.first]=v;}
            for(auto& kv:counters)r[kv.first+"_max"]=maxv(vals(nw,{kv.second.c_str()}));
            episodes.push_back(row);if(fw.empty())gap("missing_frame_window");if(value(e,{"first_present_observed"}).value_or(0)!=1)gap("missing_first_present_observation");
            if(!fw.empty()&&follower.empty())gap("missing_follower_gpu_timing");if(!fw.empty()&&render.empty())gap("missing_render_preparation_gpu_timing");if(method=="P"&&nw.empty())gap("missing_novelty_window");if(!updated)gap(source);
        }
    }
    std::map<std::pair<std::string,std::string>,std::map<std::string,std::set<std::string>>> hashes;
    std::map<std::pair<std::string,std::string>,Rows> groups;
    for(auto& r:episodes){auto h=str(r,"physical_edit_hash");if(!h.empty())hashes[{str(r,"case"),str(r,"episode")}][upper(str(r,"method_label"))].insert(h);groups[{str(r,"case"),str(r,"method_label")}].push_back(r);}
    for(auto& kv:hashes)if(kv.second.count("B0")&&kv.second.count("P")&&kv.second.at("B0")!=kv.second.at("P")){auto list=[](const std::set<std::string>& s){Rows r;for(auto& v:s)r.push_back(Json::string(v));return Json::list(r);};parity.push_back(Json::record({{"case",Json::string(kv.first.first)},{"episode",Json::string(kv.first.second)},{"B0",list(kv.second.at("B0"))},{"P",list(kv.second.at("P"))}}));}
    for(auto& kv:groups){
        auto r=Json::record({{"case",Json::string(kv.first.first)},{"method",Json::string(kv.first.second)},{"episode_count",Json::number(kv.second.size())}});
        for(auto p:std::map<std::string,std::string>{{"median_update_ratio","update_ratio"},{"median_reuse_ratio","reuse_ratio"},{"median_update_amplification","update_amplification"},{"median_post_edit_frame_ms","post_edit_frame_median_ms"},{"p95_post_edit_frame_ms","post_edit_frame_p95_ms"},{"median_edit_to_first_present_ms","edit_to_first_present_ms"},{"p95_edit_to_first_present_ms","edit_to_first_present_ms"},{"median_follower_gpu_ms","post_edit_follower_gpu_median_ms"},{"p95_follower_gpu_ms","post_edit_follower_gpu_p95_ms"},{"median_render_prep_gpu_ms","post_edit_render_prep_gpu_median_ms"},{"p95_render_prep_gpu_ms","post_edit_render_prep_gpu_p95_ms"},{"median_follower_rebuilt_points","follower_rebuilt_points_max"},{"median_render_regenerated_vertices","render_regenerated_vertices_max"},{"median_position_rmse_mm","position_rmse_mm"}}){auto v=vals(kv.second,{p.second.c_str()});r.object[p.first]=p.first.rfind("p95_",0)==0?pct(v,.95):med(v);}ag.push_back(r);
    }
    auto vis=visual(root);fs::create_directories(out);auto ep=out/L"thesis_practical_episode_summary.csv",ac=out/L"thesis_practical_case_method_summary.csv",vp=out/L"thesis_practical_visual_pairs.json";
    table(ep,episodes);table(ac,ag);writeNewJson(vp,Json::list(vis));
    auto summary=Json::record({{"schema",Json::string("hairgpu-thesis-practical-report-v3")},{"episodeCount",Json::number(episodes.size())},{"caseMethodRowCount",Json::number(ag.size())},{"physicalEditParityIssueCount",Json::number(parity.size())},{"evidenceGapCount",Json::number(gaps.size())},{"visualPairCount",Json::number(vis.size())},{"passedInputParity",Json::boolean(parity.empty())},{"passedEvidenceCompleteness",Json::boolean(!episodes.empty()&&gaps.empty())},{"physicalEditParityIssues",Json::list(parity)},{"evidenceGaps",Json::list(gaps)},{"episodeCsv",path(ep)},{"caseMethodCsv",path(ac)},{"visualPairsJson",path(vp)}});
    writeNewJson(out/L"thesis_practical_report.json",summary);std::cout<<dumpJson(summary)<<"\n";return parity.empty()?0:2;
}
void practicalReportSelfTest(){
    need(pct({1,2,3},.95).scalar=="3"&&med({1,3}).scalar=="2","Edit quantile");
    auto root=fs::temp_directory_path()/(L"HairPracticalTest_"+std::to_wstring(GetCurrentProcessId())+L"_"+std::to_wstring(GetTickCount64()));need(fs::create_directory(root),"Practical test directory");
    try{
        writeNewFile(root/L"run_thesis_edits.csv","case,episode,frame,method_label,total_group_count,direct_group_count,first_present_observed,edit_to_first_present_ms\nT01,1,1,B0,100,10,1,3\n");
        writeNewFile(root/L"run_frames.csv","frame,frameMilliseconds,followerReconstructionGpuMilliseconds,renderPreparationGpuMilliseconds\n1,12,1,2\n2,18,2,3\n");
        need(practicalReport(root,root/L"report",8)==0,"Practical report failed");auto j=parseJson(readFile(root/L"report/thesis_practical_report.json"));need(str(j,"passedEvidenceCompleteness")=="true"&&str(j,"episodeCount")=="1","Practical fixture evidence");
    }catch(...){std::error_code ec;fs::remove_all(root,ec);throw;}fs::remove_all(root);
}
}
