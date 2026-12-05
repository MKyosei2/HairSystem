#include "Foundation.h"
#include <algorithm>
#include <charconv>
#include <limits>
#include <regex>
#include <set>
#include <stdexcept>
namespace experiment {
namespace {
using U=std::uint64_t;
U number(const Json& j){
    U n=0;const auto& s=j.scalar;
    auto r=std::from_chars(s.data(),s.data()+s.size(),n);
    if(j.kind!=Json::Kind::Number||r.ec!=std::errc{}||r.ptr!=s.data()+s.size())throw std::runtime_error("Invalid resource count");
    return n;
}
U add(U a,U b){if(b>std::numeric_limits<U>::max()-a)throw std::runtime_error("Resource count overflow");return a+b;}
U mul(U a,U b){if(a&&b>std::numeric_limits<U>::max()/a)throw std::runtime_error("Resource byte overflow");return a*b;}
U ceilDiv(U a,U b){if(!b)throw std::runtime_error("Zero resource divisor");return a/b+(a%b!=0);}
Json real(double n){char b[96];auto r=std::to_chars(b,b+sizeof(b),n,std::chars_format::general);if(r.ec!=std::errc{})throw std::runtime_error("Number conversion");return parseJson(std::string_view(b,r.ptr-b));}
std::string lower(std::string s){for(char& c:s)if(c>='A'&&c<='Z')c=static_cast<char>(c-'A'+'a');return s;}
std::string name(const fs::path& p){return utf8(p.generic_wstring());}
}
Json resourceEstimate(const fs::path& repo){
    const auto frozen=parseJson(readFile(repo/L"docs/sample_assets/novelty01_frozen_parameters.json"));
    const auto& w=frozen.object.at("fixedWorkload");const auto& p=frozen.object.at("parameters");
    auto workload=[&](const char* k){return number(w.object.at(k));};
    auto param=[&](const char* k){return number(p.object.at(k).object.at("value"));};
    const auto guides=workload("guides"),followers=workload("followers"),strands=workload("displayStrands"),points=workload("pointsPerStrand"),groups=workload("guideGroups");
    const auto blocks=ceilDiv(groups,param("groupsPerBlock")),capacity=ceilDiv(mul(groups,param("payloadCapacityPercent")),100),generations=param("payloadGenerationCount"),total=mul(strands,points),gp=mul(guides,points);
    auto bytes=[](U count,U stride,U g=1){return Json::number(mul(mul(count,stride),g));};
    auto resources=Json::record({
        {"core",bytes(groups,64)},{"coreExtension",bytes(groups,64)},{"staticCache",bytes(groups,64)},{"descriptor",bytes(groups,64)},
        {"blockDescriptor",bytes(blocks,64)},{"payloadGenerations",bytes(capacity,64,generations)},{"payloadOwnerGenerations",bytes(capacity,16,generations)},
        {"flagsAndPrefix",bytes(groups,16,2)},{"dynamicStaticRepairInvalidLists",bytes(groups,4,4)},{"sharedCandidates",bytes(groups,48,2)},
        {"guideDirtyRanges",bytes(guides,16)},{"followerDirtyRanges",bytes(followers,16)},{"renderDirtyRanges",bytes(strands,16)},
        {"renderPositionCache",bytes(total,16)},{"selfCollisionHashHeads",bytes(32768,4)},{"selfCollisionNext",bytes(gp,4)},
        {"countersAndIndirectArgs",Json::number(64*4+16*4)},{"readbackRing",bytes(add(64*4,mul(groups,8)),8)}});
    auto ground=Json::record({{"groundTruthPositionsPingPong",bytes(total,16,4)},{"groundTruthDistanceLambda",bytes(gp,4)},{"groundTruthBendLambda",bytes(gp,4)},{"groundTruthMetrics",bytes(groups,32)}});
    auto common=Json::record({{"currentPositionsPingPong",bytes(total,16,2)},{"previousPositionsPingPong",bytes(total,16,2)},{"restPositions",bytes(total,16)}});
    auto sum=[](const Json& j){U n=0;for(const auto& x:j.object)n=add(n,number(x.second));return n;};
    const auto steady=sum(resources),g=sum(ground),c=sum(common),peak=add(add(steady,g),c);constexpr double mib=1048576.0;
    return Json::record({{"schema",Json::string("hairgpu-novelty01-resource-audit-v1")},
        {"note",Json::string("engineering estimate; formal DXGI/process-local measurements remain required")},
        {"counts",Json::record({{"groups",Json::number(groups)},{"blocks",Json::number(blocks)},{"payloadCapacity",Json::number(capacity)},{"payloadGenerations",Json::number(generations)},{"totalPoints",Json::number(total)}})},
        {"proposalResourcesBytes",resources},{"commonViewerResourcesBytes",common},{"groundTruthAdditionalBytes",ground},
        {"totals",Json::record({{"proposalSteadyBytes",Json::number(steady)},{"proposalSteadyMiB",real(steady/mib)},{"commonViewerBytes",Json::number(c)},{"commonViewerMiB",real(c/mib)},{"groundTruthAdditionalBytes",Json::number(g)},{"groundTruthAdditionalMiB",real(g/mib)},{"qualityRunPeakEstimateBytes",Json::number(peak)},{"qualityRunPeakEstimateMiB",real(peak/mib)}})},
        {"gtx1660SixGiBBudgetPassed",Json::boolean(peak<=6ull*1024*1048576)}});
}
Json namingAudit(const fs::path& repoInput){
    auto repo=fs::canonical(repoInput);
    const std::set<std::string> excluded={".git",".vs","bin","bin-int","build_check","generated_scaffold","generated_scaffold_v5"};
    std::vector<fs::path> files;
    for(auto i=fs::recursive_directory_iterator(repo);i!=fs::recursive_directory_iterator();++i){
        if(i->is_directory()&&excluded.count(name(i->path().filename()))){i.disable_recursion_pending();continue;}
        if(i->is_regular_file())files.push_back(i->path());
    }
    std::sort(files.begin(),files.end());
    std::map<std::string,std::string> headers;
    for(const auto& e:fs::recursive_directory_iterator(repo/L"include"))if(e.is_regular_file()&&e.path().extension()==L".h"){
        auto rel=name(e.path().lexically_relative(repo/L"include"));headers[lower(rel)]=rel;
    }
    const std::regex cpp(R"(^[A-Z][A-Za-z0-9]*\.(cpp|h)$)"),py(R"(^[a-z][a-z0-9_]*\.py$)"),inc(R"rx(#include\s+"([^"]+)")rx");
    std::vector<Json> issues;
    for(const auto& path:files){
        auto rel=path.lexically_relative(repo);auto top=name(*rel.begin()),ext=name(path.extension()),file=name(path.filename()),display=name(rel);
        if((top=="src"||top=="include"||top=="apps")&&(ext==".cpp"||ext==".h")&&!std::regex_match(file,cpp))issues.push_back(Json::string("C++ file name should be PascalCase: "+display));
        if(top=="tools"&&ext==".py"&&!std::regex_match(file,py))issues.push_back(Json::string("Python file name should be snake_case: "+display));
        if(ext!=".cpp"&&ext!=".h")continue;
        auto raw=readFile(path);std::string_view lines(raw);unsigned line=0;
        while(!lines.empty()){
            ++line;auto end=lines.find('\n');std::string s(lines.substr(0,end));
            if(end==std::string_view::npos)lines={};else lines.remove_prefix(end+1);
            std::smatch m;if(std::regex_search(s,m,inc)){
                auto observed=m[1].str();auto h=headers.find(lower(observed));
                if(h!=headers.end()&&h->second!=observed)issues.push_back(Json::string("Include path casing mismatch: "+display+":"+std::to_string(line)+" -> "+observed+" should be "+h->second));
            }
        }
    }
    return Json::record({{"passed",Json::boolean(issues.empty())},{"issues",Json::list(issues)}});
}
}
