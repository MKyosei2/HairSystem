#pragma once
#include "NativeSqlite.h"
namespace experiment {
void initializeFinalDatabase(NativeSqlite& db,const fs::path& schema);
std::uint64_t importFinalRun(NativeSqlite& db,const Json& metadata,const fs::path& directory,const std::string& rawName);
void finalDatabaseSelfTest(const fs::path& schema,const fs::path& output);
void workbookScaleSelfTest(const fs::path& output);
void finalDatabaseScaleSelfTest(const fs::path& repo,const fs::path& output);
void exportNativeFormalDatabase(const fs::path& session,const fs::path& schema,const fs::path& output);
}
