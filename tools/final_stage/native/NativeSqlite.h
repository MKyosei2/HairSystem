#pragma once
#include "Foundation.h"
#include <memory>
namespace experiment {
struct SqlRows {std::vector<std::string> columns;std::vector<Json> rows;};
class NativeSqlite {
    struct Impl;std::unique_ptr<Impl> impl_;
public:
    explicit NativeSqlite(const fs::path& path);
    ~NativeSqlite();
    NativeSqlite(const NativeSqlite&)=delete;
    NativeSqlite& operator=(const NativeSqlite&)=delete;
    void script(const std::string& sql);
    SqlRows query(const std::string& sql,const std::vector<Json>& parameters={});
    std::uint64_t insert(const std::string& table,const Json& row,bool ignore=false);
    void insertRows(const std::string& table,const std::vector<Json>& rows);
};
void initializePhaseDatabase(NativeSqlite& db,const fs::path& schema);
void exportPhaseWorkbook(NativeSqlite& db,const fs::path& output);
void writeNativeWorkbook(const fs::path& output,const std::vector<std::pair<std::string,SqlRows>>& sheets);
void nativeSqliteSelfTest(const fs::path& repo);
}
