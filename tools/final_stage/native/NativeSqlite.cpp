#include "NativeSqlite.h"
#include <charconv>
#include <cmath>
#include <stdexcept>
#define WIN32_LEAN_AND_MEAN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
namespace experiment {
namespace {
struct sqlite3;struct sqlite3_stmt;
using Dtor=void(*)(void*);
constexpr int OK=0,ROW=100,DONE=101;
void need(bool b,const std::string& m){if(!b)throw std::runtime_error(m);}
bool identifier(const std::string& s){return !s.empty()&&s.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_")==std::string::npos;}
std::string quoted(const std::string& s){need(identifier(s),"Unsafe SQL identifier");return "\""+s+"\"";}
std::string join(const std::vector<std::string>& a,const std::string& sep){std::string s;for(auto& v:a){if(!s.empty())s+=sep;s+=v;}return s;}
Json real(double d){char b[96];auto r=std::to_chars(b,b+sizeof(b),d);need(std::isfinite(d)&&r.ec==std::errc{},"Nonfinite SQLite number");return parseJson(std::string_view(b,r.ptr-b));}
}
struct NativeSqlite::Impl {
    HMODULE module=nullptr;sqlite3* db=nullptr;
    int(*open)(const char*,sqlite3**,int,const char*)=nullptr;int(*close)(sqlite3*)=nullptr;const char*(*errmsg)(sqlite3*)=nullptr;
    int(*exec)(sqlite3*,const char*,int(*)(void*,int,char**,char**),void*,char**)=nullptr;void(*freeSql)(void*)=nullptr;
    int(*prepare)(sqlite3*,const char*,int,sqlite3_stmt**,const char**)=nullptr;int(*finalize)(sqlite3_stmt*)=nullptr;int(*step)(sqlite3_stmt*)=nullptr;int(*reset)(sqlite3_stmt*)=nullptr;int(*clear)(sqlite3_stmt*)=nullptr;
    int(*paramCount)(sqlite3_stmt*)=nullptr;int(*bindNull)(sqlite3_stmt*,int)=nullptr;int(*bindInt)(sqlite3_stmt*,int,std::int64_t)=nullptr;int(*bindDouble)(sqlite3_stmt*,int,double)=nullptr;int(*bindText)(sqlite3_stmt*,int,const char*,int,Dtor)=nullptr;
    int(*colCount)(sqlite3_stmt*)=nullptr;const char*(*colName)(sqlite3_stmt*,int)=nullptr;int(*colType)(sqlite3_stmt*,int)=nullptr;std::int64_t(*colInt)(sqlite3_stmt*,int)=nullptr;double(*colDouble)(sqlite3_stmt*,int)=nullptr;const unsigned char*(*colText)(sqlite3_stmt*,int)=nullptr;int(*colBytes)(sqlite3_stmt*,int)=nullptr;std::int64_t(*lastId)(sqlite3*)=nullptr;
    template<class T>void symbol(T& out,const char* name){out=reinterpret_cast<T>(GetProcAddress(module,name));need(out!=nullptr,std::string("Windows SQLite export unavailable: ")+name);}
    explicit Impl(const fs::path& path){
        module=LoadLibraryExW(L"winsqlite3.dll",nullptr,LOAD_LIBRARY_SEARCH_SYSTEM32);need(module!=nullptr,"Windows SQLite (winsqlite3.dll) unavailable");
        try{
            symbol(open,"sqlite3_open_v2");symbol(close,"sqlite3_close");symbol(errmsg,"sqlite3_errmsg");symbol(exec,"sqlite3_exec");symbol(freeSql,"sqlite3_free");symbol(prepare,"sqlite3_prepare_v2");symbol(finalize,"sqlite3_finalize");symbol(step,"sqlite3_step");symbol(reset,"sqlite3_reset");symbol(clear,"sqlite3_clear_bindings");symbol(paramCount,"sqlite3_bind_parameter_count");symbol(bindNull,"sqlite3_bind_null");symbol(bindInt,"sqlite3_bind_int64");symbol(bindDouble,"sqlite3_bind_double");symbol(bindText,"sqlite3_bind_text");symbol(colCount,"sqlite3_column_count");symbol(colName,"sqlite3_column_name");symbol(colType,"sqlite3_column_type");symbol(colInt,"sqlite3_column_int64");symbol(colDouble,"sqlite3_column_double");symbol(colText,"sqlite3_column_text");symbol(colBytes,"sqlite3_column_bytes");symbol(lastId,"sqlite3_last_insert_rowid");
            check(open(utf8(path.wstring()).c_str(),&db,2|4,nullptr),"Open SQLite database");
        }catch(...){if(db&&close)close(db);FreeLibrary(module);throw;}
    }
    ~Impl(){if(db)close(db);if(module)FreeLibrary(module);}
    void check(int rc,const std::string& context){if(rc!=OK)throw std::runtime_error(context+": "+(db?std::string(errmsg(db)):"SQLite failure"));}
    struct Statement{Impl& owner;sqlite3_stmt* stmt=nullptr;Statement(Impl& o,const std::string& sql):owner(o){const char* tail=nullptr;auto rc=owner.prepare(owner.db,sql.c_str(),-1,&stmt,&tail);if(rc!=OK){if(stmt)owner.finalize(stmt);owner.check(rc,"Prepare SQL");}if(!stmt||!tail||std::string(tail).find_first_not_of(" \r\n\t;")!=std::string::npos){if(stmt)owner.finalize(stmt);throw std::runtime_error("Expected exactly one SQL statement");}}~Statement(){if(stmt)owner.finalize(stmt);}};
    void bind(sqlite3_stmt* st,const std::vector<Json>& args){
        need(paramCount(st)==static_cast<int>(args.size()),"SQL parameter count");
        for(std::size_t i=0;i<args.size();++i){auto& v=args[i];int k=static_cast<int>(i+1),rc=OK;
            if(v.kind==Json::Kind::Null)rc=bindNull(st,k);
            else if(v.kind==Json::Kind::Bool)rc=bindInt(st,k,v.scalar=="true"?1:0);
            else if(v.kind==Json::Kind::Number){std::int64_t x=0;auto a=std::from_chars(v.scalar.data(),v.scalar.data()+v.scalar.size(),x);if(a.ec==std::errc{}&&a.ptr==v.scalar.data()+v.scalar.size())rc=bindInt(st,k,x);else{double d=0;auto b=std::from_chars(v.scalar.data(),v.scalar.data()+v.scalar.size(),d);need(b.ec==std::errc{}&&b.ptr==v.scalar.data()+v.scalar.size()&&std::isfinite(d),"Invalid numeric SQL binding");rc=bindDouble(st,k,d);}}
            else{auto s=v.kind==Json::Kind::String?v.scalar:dumpJson(v);need(s.size()<=0x7fffffffu,"SQL string too long");rc=bindText(st,k,s.data(),static_cast<int>(s.size()),reinterpret_cast<Dtor>(static_cast<std::intptr_t>(-1)));}
            check(rc,"Bind SQL parameter");
        }
    }
    Json value(sqlite3_stmt* st,int i){switch(colType(st,i)){case 1:return parseJson(std::to_string(colInt(st,i)));case 2:return real(colDouble(st,i));case 3:{auto p=colText(st,i);auto n=colBytes(st,i);need(n>=0&&(p||n==0),"Invalid SQLite text");return Json::string(n?std::string(reinterpret_cast<const char*>(p),static_cast<std::size_t>(n)):"");}case 5:return {};default:throw std::runtime_error("SQLite BLOB export unsupported");}}
};
NativeSqlite::NativeSqlite(const fs::path& p){need(!p.empty(),"Database path required");auto a=fs::absolute(p);fs::create_directories(a.parent_path());impl_=std::make_unique<Impl>(a);script("PRAGMA foreign_keys=ON; PRAGMA busy_timeout=5000;");}
NativeSqlite::~NativeSqlite()=default;
void NativeSqlite::script(const std::string& sql){char* err=nullptr;auto rc=impl_->exec(impl_->db,sql.c_str(),nullptr,nullptr,&err);std::string msg=err?err:"";if(err)impl_->freeSql(err);if(rc!=OK)throw std::runtime_error("SQL script failed: "+msg);}
SqlRows NativeSqlite::query(const std::string& sql,const std::vector<Json>& args){Impl::Statement st(*impl_,sql);impl_->bind(st.stmt,args);SqlRows out;for(int i=0;i<impl_->colCount(st.stmt);++i)out.columns.push_back(impl_->colName(st.stmt,i));int rc;while((rc=impl_->step(st.stmt))==ROW){std::map<std::string,Json> j;for(int i=0;i<static_cast<int>(out.columns.size());++i)need(j.emplace(out.columns[i],impl_->value(st.stmt,i)).second,"Duplicate SQL result column");out.rows.push_back(Json::record(j));}need(rc==DONE,std::string("SQL execution failed: ")+impl_->errmsg(impl_->db));return out;}
SqlRows NativeSqlite::streamRows(const std::string& sql,const std::vector<Json>& args,std::size_t expectedRows){
    SqlRows out;
    {Impl::Statement st(*impl_,sql);impl_->bind(st.stmt,args);for(int i=0;i<impl_->colCount(st.stmt);++i)out.columns.push_back(impl_->colName(st.stmt,i));}
    auto columns=out.columns;out.streamedCount=expectedRows;
    out.stream=[this,sql,args,columns,expectedRows](const SqlRowVisitor& visitor){
        Impl::Statement st(*impl_,sql);impl_->bind(st.stmt,args);std::size_t count=0;int rc;
        while((rc=impl_->step(st.stmt))==ROW){
            need(count<expectedRows,"Streamed SQL row count exceeded");std::map<std::string,Json> row;
            for(int i=0;i<static_cast<int>(columns.size());++i)need(row.emplace(columns[i],impl_->value(st.stmt,i)).second,"Duplicate SQL result column");
            visitor(Json::record(std::move(row)));++count;
        }
        need(rc==DONE&&count==expectedRows,"Streamed SQL row count or execution mismatch");
    };return out;
}
std::uint64_t NativeSqlite::insert(const std::string& table,const Json& row,bool ignore){need(row.kind==Json::Kind::Object&&!row.object.empty(),"SQL row object required");std::vector<std::string> cols,marks;std::vector<Json> args;for(auto& kv:row.object){cols.push_back(quoted(kv.first));marks.push_back("?");args.push_back(kv.second);}query("INSERT "+std::string(ignore?"OR IGNORE ":"")+"INTO "+quoted(table)+"("+join(cols,",")+") VALUES("+join(marks,",")+")",args);auto id=impl_->lastId(impl_->db);need(id>=0,"Negative row id");return static_cast<std::uint64_t>(id);}
void NativeSqlite::insertRows(const std::string& table,const std::vector<Json>& rows){
    if(rows.empty())return;std::vector<std::string> cols,keys,marks;for(auto& kv:rows.front().object){cols.push_back(quoted(kv.first));keys.push_back(kv.first);marks.push_back("?");}need(!keys.empty(),"Empty SQL bulk row");
    Impl::Statement st(*impl_,"INSERT INTO "+quoted(table)+"("+join(cols,",")+") VALUES("+join(marks,",")+")");
    for(auto& row:rows){need(row.kind==Json::Kind::Object&&row.object.size()==keys.size(),"Bulk row schema mismatch");std::vector<Json> args;for(auto& k:keys)args.push_back(row.object.at(k));impl_->bind(st.stmt,args);need(impl_->step(st.stmt)==DONE,std::string("Bulk SQL insertion failed: ")+impl_->errmsg(impl_->db));impl_->check(impl_->reset(st.stmt),"Reset SQL");impl_->check(impl_->clear(st.stmt),"Clear SQL bindings");}
}
void initializePhaseDatabase(NativeSqlite& db,const fs::path& schema){
    db.script(readFile(schema));db.script("BEGIN IMMEDIATE");
    try{
        for(auto r:std::vector<std::vector<std::string>>{{"S1","Normal Motion","Baseline motion without severe contact"},{"S2","High Acceleration","Abrupt motion stressing temporal stability"},{"S3","Contact","Body/object contact and penetration checks"},{"S4","Editing","Interactive edits and edit-to-run latency"}})db.insert("scenarios",Json::record({{"scenario_code",Json::string(r[0])},{"scenario_name",Json::string(r[1])},{"description",Json::string(r[2])}}),true);
        for(auto r:std::vector<std::pair<std::string,std::string>>{{"A","Pure Physics"},{"B","Prior + Residual Only"},{"C","Active-Set Physics Only"},{"D","Full Hybrid"}})db.insert("methods",Json::record({{"method_code",Json::string(r.first)},{"method_name",Json::string(r.second)}}),true);
        db.script("COMMIT");
    }catch(...){db.script("ROLLBACK");throw;}
}
void exportPhaseWorkbook(NativeSqlite& db,const fs::path& output){
    std::vector<std::pair<std::string,SqlRows>> sheets;
    for(auto name:{"experiments","scenarios","methods","runs","metrics_summary","metrics_frame","teacher_datasets","teacher_frame_summary","learned_models","active_set_evaluations","corrective_physics_evaluations","external_contact_evaluations"})sheets.push_back({name,db.query("SELECT * FROM "+quoted(name))});
    auto comparison=db.query(R"SQL(
        SELECT
            e.experiment_name,
            m.method_code,
            m.method_name,
            s.scenario_code,
            s.scenario_name,
            r.asset_name,
            ms.runtime_mode,
            ms.frame_count,
            ms.target_fps,
            ms.frame_time_p95_ms,
            ms.worst_frame_time_ms,
            ms.peak_ram_mb,
            ms.penetration_count_per_sec,
            ms.max_penetration_depth_mm,
            ms.silhouette_error,
            ms.clump_preservation_score,
            ms.edit_to_run_latency_ms,
            ms.prior_rmse,
            ms.residual_rmse,
            ms.full_model_rmse,
            ms.uncertainty_mae,
            ase.average_selected_cluster_count,
            ase.average_selected_guide_count,
            ase.average_budget_utilization,
            cpe.penetration_reduction_ratio,
            cpe.silhouette_recovery_ratio,
            cpe.correction_cost_ms,
            ece.total_contact_event_count,
            ece.contact_penetration_reduction_ratio,
            ms.valid,
            ms.validation_warning_count,
            ms.validation_error_count
        FROM runs r
        JOIN experiments e ON e.experiment_id = r.experiment_id
        JOIN methods m ON m.method_id = r.method_id
        JOIN scenarios s ON s.scenario_id = r.scenario_id
        LEFT JOIN metrics_summary ms ON ms.run_id = r.run_id
        LEFT JOIN active_set_evaluations ase ON ase.active_set_eval_id = ms.active_set_eval_id
        LEFT JOIN corrective_physics_evaluations cpe ON cpe.corrective_eval_id = ms.corrective_eval_id
        LEFT JOIN external_contact_evaluations ece ON ece.external_contact_eval_id = ms.external_contact_eval_id
        ORDER BY e.experiment_id DESC, r.run_id DESC
        )SQL");
    sheets.push_back({"phase7_comparison",comparison});
    auto a=db.query(R"SQL(
        SELECT
            e.experiment_name,
            s.scenario_code,
            r.asset_name,
            m.method_code,
            ms.frame_time_p95_ms,
            ms.max_penetration_depth_mm,
            ms.silhouette_error,
            ms.clump_preservation_score,
            ms.prior_rmse,
            ms.residual_rmse,
            cpe.penetration_reduction_ratio,
            ase.average_selected_cluster_count
        FROM runs r
        JOIN experiments e ON e.experiment_id = r.experiment_id
        JOIN methods m ON m.method_id = r.method_id
        JOIN scenarios s ON s.scenario_id = r.scenario_id
        LEFT JOIN metrics_summary ms ON ms.run_id = r.run_id
        LEFT JOIN active_set_evaluations ase ON ase.active_set_eval_id = ms.active_set_eval_id
        LEFT JOIN corrective_physics_evaluations cpe ON cpe.corrective_eval_id = ms.corrective_eval_id
        ORDER BY e.experiment_id, s.scenario_code, r.asset_name, m.method_code
        )SQL");
    std::map<std::string,std::map<std::string,Json>> groups;
    for(auto& row:a.rows){auto& o=row.object;auto key=dumpJson(Json::list({o.at("experiment_name"),o.at("scenario_code"),o.at("asset_name")}));groups[key][o.at("method_code").scalar]=row;}
    SqlRows ab;ab.columns={"experiment_name","scenario_code","asset_name","method_code","delta_p95_ms_vs_A","delta_penetration_mm_vs_A","delta_silhouette_error_vs_A","delta_clump_score_vs_A","prior_rmse","residual_rmse","penetration_reduction_ratio","average_selected_cluster_count"};
    for(auto& kv:groups)for(auto method:{"B","C","D"}){auto it=kv.second.find(method);if(it==kv.second.end())continue;auto& row=it->second.object;std::map<std::string,Json> r;
        for(auto k:{"experiment_name","scenario_code","asset_name","method_code","prior_rmse","residual_rmse","penetration_reduction_ratio","average_selected_cluster_count"})r[k]=row.at(k);
        for(auto metric:std::map<std::string,std::string>{{"delta_p95_ms_vs_A","frame_time_p95_ms"},{"delta_penetration_mm_vs_A","max_penetration_depth_mm"},{"delta_silhouette_error_vs_A","silhouette_error"},{"delta_clump_score_vs_A","clump_preservation_score"}}){auto b=kv.second.find("A");auto x=row.at(metric.second);if(b!=kv.second.end()&&x.kind==Json::Kind::Number&&b->second.object.at(metric.second).kind==Json::Kind::Number)r[metric.first]=real(std::stod(x.scalar)-std::stod(b->second.object.at(metric.second).scalar));else r[metric.first]=Json{};}
        ab.rows.push_back(Json::record(r));}
    sheets.push_back({"phase7_ablation",ab});writeNativeWorkbook(output,sheets);
}
}
