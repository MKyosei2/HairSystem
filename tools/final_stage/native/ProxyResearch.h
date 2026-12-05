#pragma once
#include "NativeSqlite.h"
namespace experiment {
struct ProxyResearchData {
    std::vector<Json> teacherFrames,activePlan;
    Json teacherSummary,priorModel,residualModel,activeSummary,correctiveSummary,externalSummary,fullRmse,uncertaintyMae;
};
ProxyResearchData evaluateProxyResearch(const std::vector<Json>& teacher,const Json& teacherSummary,const Json& metrics,const std::string& method);
Json proxyResearchPersist(NativeSqlite& db,std::uint64_t run,const fs::path& root,const std::wstring& stem,const ProxyResearchData& data,const std::string& scenario,const std::string& created);
}
