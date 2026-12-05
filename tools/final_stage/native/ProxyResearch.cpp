#include "ProxyResearch.h"
#include <algorithm>
#include <charconv>
#include <cmath>
#include <limits>
#include <map>
#include <numeric>
#include <set>
#include <stdexcept>
namespace experiment {
namespace {
using Rows=std::vector<Json>;using Vec=std::vector<double>;using Mat=std::vector<Vec>;
const Json nil;
const Json& get(const Json& j,const std::string& k){auto i=j.object.find(k);return i==j.object.end()?nil:i->second;}
void need(bool v,const std::string& m){if(!v)throw std::runtime_error(m);}
double number(const Json& j){need(j.kind==Json::Kind::Number||j.kind==Json::Kind::String,"Missing proxy numeric field");double v=0;auto r=std::from_chars(j.scalar.data(),j.scalar.data()+j.scalar.size(),v);need(r.ec==std::errc{}&&r.ptr==j.scalar.data()+j.scalar.size()&&std::isfinite(v),"Invalid proxy numeric value");return v;}
double n(const Json& j,const std::string& k){return number(get(j,k));}
std::uint64_t index(const Json& j,const std::string& k){auto v=n(j,k);need(v>=0&&v<=4294967295.&&std::floor(v)==v,"Invalid teacher index");return static_cast<std::uint64_t>(v);}
Json real(double v){char b[96];auto r=std::to_chars(b,b+sizeof(b),v);need(std::isfinite(v)&&r.ec==std::errc{},"Invalid model result");return parseJson(std::string_view(b,r.ptr-b));}
Json path(const fs::path& p){return Json::string(utf8(p.wstring()));}
Json strings(const std::vector<std::string>& a){Rows r;for(auto& s:a)r.push_back(Json::string(s));return Json::list(r);}
Json vector(const Vec& v){Rows r;for(auto x:v)r.push_back(real(x));return Json::list(r);}
double dot(const Vec& a,const Vec& b){double s=0;for(std::size_t i=0;i<a.size();++i)s+=a[i]*b[i];need(std::isfinite(s),"Model dot overflow");return s;}
struct Fit{Json model;Mat errors;};
Fit fit(const Rows& rows,const std::vector<std::string>& features,const std::vector<std::string>& targets){
    need(!rows.empty(),"No teacher rows for fit");const std::size_t p=features.size()+1,m=rows.size(),t=targets.size();Mat x(p,Vec(m,1.)),y(t,Vec(m)),v(p,Vec(p,0.));
    for(std::size_t i=0;i<m;++i){for(std::size_t j=1;j<p;++j)x[j][i]=n(rows[i],features[j-1]);for(std::size_t j=0;j<t;++j)y[j][i]=n(rows[i],targets[j]);}for(std::size_t i=0;i<p;++i)v[i][i]=1.;
    // One-sided Jacobi SVD. The right singular vectors give the minimum-norm
    // solution even when features are linearly dependent; never invert X^T X.
    const double eps=std::numeric_limits<double>::epsilon();bool converged=false;
    for(unsigned sweep=0;sweep<120;++sweep){bool changed=false;
        for(std::size_t a=0;a<p;++a)for(std::size_t b=a+1;b<p;++b){
            double aa=dot(x[a],x[a]),bb=dot(x[b],x[b]),ab=dot(x[a],x[b]);if(aa==0||bb==0||std::abs(ab)<=8*eps*std::sqrt(aa)*std::sqrt(bb))continue;
            double tau=(bb-aa)/(2*ab);double rot=(tau>=0?1.:-1.)/(std::abs(tau)+std::hypot(1.,tau));double c=1/std::hypot(1.,rot),s=c*rot;
            for(std::size_t i=0;i<m;++i){double u=x[a][i],w=x[b][i];x[a][i]=c*u-s*w;x[b][i]=s*u+c*w;}
            for(std::size_t i=0;i<p;++i){double u=v[a][i],w=v[b][i];v[a][i]=c*u-s*w;v[b][i]=s*u+c*w;}changed=true;
        }if(!changed){converged=true;break;}
    }
    need(converged,"Jacobi SVD did not converge");Vec norm(p);for(std::size_t j=0;j<p;++j)norm[j]=std::sqrt(dot(x[j],x[j]));double maximum=*std::max_element(norm.begin(),norm.end()),cutoff=eps*std::max(p,m)*maximum;
    Mat coef(p,Vec(t,0.));unsigned rank=0;for(std::size_t j=0;j<p;++j)if(norm[j]>cutoff){++rank;double denominator=norm[j]*norm[j];for(std::size_t k=0;k<t;++k){auto weight=dot(x[j],y[k])/denominator;for(std::size_t a=0;a<p;++a)coef[a][k]+=v[j][a]*weight;}}
    Mat errors(m,Vec(t));double square=0,absolute=0;for(std::size_t i=0;i<m;++i)for(std::size_t k=0;k<t;++k){double pred=coef[0][k];for(std::size_t j=1;j<p;++j)pred+=coef[j][k]*n(rows[i],features[j-1]);double e=pred-y[k][i];errors[i][k]=e;square+=e*e;absolute+=std::abs(e);}
    Rows coefficients;for(auto& c:coef)coefficients.push_back(vector(c));
    return {Json::record({{"feature_names",strings(features)},{"target_names",strings(targets)},{"coefficients",Json::list(coefficients)},{"rmse",real(std::sqrt(square/(m*t)))},{"mae",real(absolute/(m*t))},{"solver",Json::string("one-sided-jacobi-svd")},{"rank",Json::number(rank)},{"formalEvidence",Json::boolean(false)}}),std::move(errors)};
}
std::string table(const Rows& r,const std::vector<std::string>& cols){std::vector<std::vector<std::string>> a{cols};for(auto& j:r){std::vector<std::string> row;for(auto& k:cols)row.push_back(get(j,k).scalar);a.push_back(row);}return dumpCsv(a);}
Json record(std::initializer_list<std::pair<const std::string,Json>> rows){return Json::record(std::map<std::string,Json>(rows));}
}
ProxyResearchData evaluateProxyResearch(const Rows& teacher,const Json& teacherSummary,const Json& metrics,const std::string& method){
    need(method=="A"||method=="B"||method=="C"||method=="D","Invalid proxy method");need(!teacher.empty(),"Empty teacher dataset");
    ProxyResearchData r;r.teacherSummary=teacherSummary;
    std::map<std::uint64_t,Rows> frames;std::set<std::uint64_t> clusters;std::map<std::string,std::uint64_t> contacts={{"hand",0},{"chair",0},{"accessory",0},{"object",0}};
    for(auto& row:teacher){frames[index(row,"frame_index")].push_back(row);clusters.insert(index(row,"cluster_index"));}
    unsigned clusterCount=static_cast<unsigned>(std::max<std::size_t>(1,clusters.size()));unsigned budget=method=="A"?clusterCount:method=="B"?std::max(1u,static_cast<unsigned>(std::ceil(clusterCount*.10))):std::max(2u,static_cast<unsigned>(std::ceil(clusterCount*(method=="C"?.35:.25))));
    auto average=[](const Rows& a,const std::string& key){double s=0;for(auto& x:a)s+=n(x,key);return s/a.size();};
    double selectedCount=0,selectedGuides=0,selectedScore=0,util=0,contact=0,uncertainty=0;
    for(auto& f:frames){
        auto& a=f.second;std::map<std::string,Json> summary;summary["frame_index"]=Json::number(f.first);
        for(auto k:{"velocity","displacement","uncertainty","contact_risk","visibility"})summary[std::string("average_")+k]=real(average(a,k));
        summary["active_label_ratio"]=real(average(a,"active_label"));std::map<std::string,std::uint64_t> totals;for(auto& kv:contacts)totals[kv.first]=0;
        std::map<std::uint64_t,Rows> bucket;
        for(auto& row:a){auto type=get(row,"external_contact_type").scalar;if(contacts.count(type)&&n(row,"external_contact_flag")!=0){++contacts[type];++totals[type];}bucket[index(row,"cluster_index")].push_back(row);}
        for(auto& kv:totals)summary[kv.first+"_contact_count"]=Json::number(kv.second);r.teacherFrames.push_back(Json::record(summary));
        Rows candidates;for(auto& kv:bucket){auto& b=kv.second;auto vel=average(b,"velocity"),disp=average(b,"displacement"),unc=average(b,"uncertainty"),ct=average(b,"contact_risk"),vis=average(b,"visibility"),sil=average(b,"silhouette_weight");auto score=std::min(1.,.28*std::min(vel/2.,1.)+.22*std::min(disp/.05,1.)+.16*vis+.12*sil+.12*unc+.10*ct);
            candidates.push_back(record({{"frame_index",Json::number(f.first)},{"cluster_index",Json::number(kv.first)},{"guide_count",Json::number(b.size())},{"score",real(score)},{"avg_uncertainty",real(unc)},{"avg_contact_risk",real(ct)},{"avg_visibility",real(vis)}}));}
        std::sort(candidates.begin(),candidates.end(),[](const Json& a,const Json& b){auto x=n(a,"score"),y=n(b,"score");return x!=y?x>y:index(a,"cluster_index")<index(b,"cluster_index");});
        auto take=std::min<std::size_t>(budget,candidates.size());double score=0,fc=0,fu=0;selectedCount+=take;util+=double(take)/budget;
        for(std::size_t i=0;i<candidates.size();++i){auto& c=candidates[i];bool selected=i<take;c.object["selected"]=Json::number(selected?1:0);if(selected){selectedGuides+=n(c,"guide_count");score+=n(c,"score");}fc+=n(c,"avg_contact_risk");fu+=n(c,"avg_uncertainty");r.activePlan.push_back(c);}
        selectedScore+=score/std::max<std::size_t>(1,take);contact+=fc/candidates.size();uncertainty+=fu/candidates.size();
    }
    double count=static_cast<double>(frames.size());r.activeSummary=record({{"clusterBudget",Json::number(budget)},{"averageSelectedClusterCount",real(selectedCount/count)},{"averageSelectedGuideCount",real(selectedGuides/count)},{"averageSelectedScore",real(selectedScore/count)},{"averageBudgetUtilization",real(util/count)},{"averageContactRisk",real(contact/count)},{"averageUncertainty",real(uncertainty/count)},{"frameCount",Json::number(frames.size())},{"formalEvidence",Json::boolean(false)}});
    auto prior=fit(teacher,{"root_x","root_y","root_z","visibility","silhouette_weight"},{"prior_x","prior_y","prior_z"}),residual=fit(teacher,{"prior_x","prior_y","prior_z","velocity","displacement","uncertainty","contact_risk","visibility","external_contact_flag"},{"residual_x","residual_y","residual_z"});
    r.priorModel=prior.model;r.residualModel=residual.model;double sum=0,unc=0;for(std::size_t i=0;i<teacher.size();++i){for(unsigned k=0;k<3;++k){double e=prior.errors[i][k]+residual.errors[i][k];sum+=e*e;}unc+=std::abs(n(teacher[i],"active_label")-n(teacher[i],"uncertainty"));}r.fullRmse=real(std::sqrt(sum/(teacher.size()*3)));r.uncertaintyMae=real(unc/teacher.size());
    unsigned idx=static_cast<unsigned>(method[0]-'A');const double reduction[]={.88,.18,.63,.79},sil[]={.82,.22,.58,.74},cost[]={3.8,.7,1.9,2.2},external[]={.84,.30,.68,.81};const char* modes[]={"full_physics","disabled","active_set_local","hybrid_local"};
    // Historical proxy constants are retained, explicitly NOT measured GPU results.
    // Original pipeline passes camel-case metrics and falls back to 1.
    double followers=get(metrics,"average_follower_per_guide").kind==Json::Kind::Null?1:std::max(1.,n(metrics,"average_follower_per_guide"));
    r.correctiveSummary=record({{"modeName",Json::string(modes[idx])},{"averageCorrectedStrandCount",real(selectedGuides/count*followers)},{"penetrationReductionRatio",real(reduction[idx])},{"silhouetteRecoveryRatio",real(sil[idx])},{"correctionCostMs",real(cost[idx]*std::max(.6,util/count))},{"formalEvidence",Json::boolean(false)},{"measurementClass",Json::string("historical_proxy_estimate")}});
    std::uint64_t total=0;for(auto& kv:contacts)total+=kv.second;
    r.externalSummary=record({{"handContactCount",Json::number(contacts.at("hand"))},{"chairContactCount",Json::number(contacts.at("chair"))},{"accessoryContactCount",Json::number(contacts.at("accessory"))},{"objectContactCount",Json::number(contacts.at("object"))},{"totalContactEventCount",Json::number(total)},{"contactPenetrationReductionRatio",real(external[idx])},{"formalEvidence",Json::boolean(false)},{"measurementClass",Json::string("historical_proxy_estimate")}});
    return r;
}
Json proxyResearchPersist(NativeSqlite& db,std::uint64_t run,const fs::path& root,const std::wstring& stem,const ProxyResearchData& d,const std::string& scenario,const std::string& created){
    auto file=[&](const wchar_t* suffix){return root/(stem+suffix);};auto runId=Json::number(run);auto time=Json::string(created);
    auto teacherId=Json::number(db.insert("teacher_datasets",record({{"run_id",runId},{"dataset_name",Json::string(utf8(stem)+"_teacher")},{"scenario_code",Json::string(scenario)},{"frame_count",get(d.teacherSummary,"frameCount")},{"fps",get(d.teacherSummary,"fps")},{"guide_count",get(d.teacherSummary,"guideCount")},{"cluster_count",get(d.teacherSummary,"clusterCount")},{"csv_path",path(file(L"_teacher.csv"))},{"summary_json_path",path(file(L"_teacher_summary.json"))},{"created_at",time},{"notes",Json::string("Proxy teacher dataset, not formal GPU evidence")}})));
    auto rows=d.teacherFrames;for(auto& r:rows)r.object["teacher_dataset_id"]=teacherId;db.insertRows("teacher_frame_summary",rows);
    auto model=[&](const Json& fit,const std::string& kind,const std::string& label){auto modelPath=file((wide("_"+kind+"_model.json")).c_str()),metricsPath=file((wide("_"+kind+"_metrics.json")).c_str());writeNewJson(modelPath,fit);writeNewJson(metricsPath,record({{"rmse",get(fit,"rmse")},{"mae",get(fit,"mae")},{"formalEvidence",Json::boolean(false)}}));return Json::number(db.insert("learned_models",record({{"run_id",runId},{"model_kind",Json::string(kind)},{"model_name",Json::string(label)},{"feature_schema_json",get(fit,"feature_names")},{"target_schema_json",get(fit,"target_names")},{"model_json_path",path(modelPath)},{"metrics_json_path",path(metricsPath)},{"rmse",get(fit,"rmse")},{"mae",get(fit,"mae")},{"created_at",time},{"notes",Json::string("Linear proxy model")}})));};
    auto prior=model(d.priorModel,"prior","quasi_static_prior_linear"),res=model(d.residualModel,"residual","dynamic_residual_linear");
    auto activeCsv=file(L"_active_set_plan.csv"),activeJson=file(L"_active_set_summary.json");writeNewFile(activeCsv,table(d.activePlan,{"frame_index","cluster_index","guide_count","score","avg_uncertainty","avg_contact_risk","avg_visibility","selected"}));writeNewJson(activeJson,d.activeSummary);
    auto active=record({{"run_id",runId},{"teacher_dataset_id",teacherId},{"plan_csv_path",path(activeCsv)},{"summary_json_path",path(activeJson)},{"created_at",time}});
    for(auto kv:std::map<std::string,std::string>{{"cluster_budget","clusterBudget"},{"average_selected_cluster_count","averageSelectedClusterCount"},{"average_selected_guide_count","averageSelectedGuideCount"},{"average_selected_score","averageSelectedScore"},{"average_budget_utilization","averageBudgetUtilization"},{"average_contact_risk","averageContactRisk"},{"average_uncertainty","averageUncertainty"}})active.object[kv.first]=get(d.activeSummary,kv.second);
    auto activeId=Json::number(db.insert("active_set_evaluations",active));
    auto correctiveJson=file(L"_corrective_summary.json");writeNewJson(correctiveJson,d.correctiveSummary);
    auto corrective=record({{"run_id",runId},{"active_set_eval_id",activeId},{"summary_json_path",path(correctiveJson)},{"created_at",time}});
    for(auto kv:std::map<std::string,std::string>{{"mode_name","modeName"},{"average_corrected_strand_count","averageCorrectedStrandCount"},{"penetration_reduction_ratio","penetrationReductionRatio"},{"silhouette_recovery_ratio","silhouetteRecoveryRatio"},{"correction_cost_ms","correctionCostMs"}})corrective.object[kv.first]=get(d.correctiveSummary,kv.second);
    auto correctiveId=Json::number(db.insert("corrective_physics_evaluations",corrective));
    auto extJson=file(L"_external_contact_summary.json");writeNewJson(extJson,d.externalSummary);
    auto ext=record({{"run_id",runId},{"active_set_eval_id",activeId},{"summary_json_path",path(extJson)},{"created_at",time}});
    for(auto kv:std::map<std::string,std::string>{{"hand_contact_count","handContactCount"},{"chair_contact_count","chairContactCount"},{"accessory_contact_count","accessoryContactCount"},{"object_contact_count","objectContactCount"},{"total_contact_event_count","totalContactEventCount"},{"contact_penetration_reduction_ratio","contactPenetrationReductionRatio"}})ext.object[kv.first]=get(d.externalSummary,kv.second);
    auto extId=Json::number(db.insert("external_contact_evaluations",ext));
    return record({{"prior_rmse",get(d.priorModel,"rmse")},{"residual_rmse",get(d.residualModel,"rmse")},{"full_model_rmse",d.fullRmse},{"uncertainty_mae",d.uncertaintyMae},{"teacher_dataset_id",teacherId},{"prior_model_id",prior},{"residual_model_id",res},{"active_set_eval_id",activeId},{"corrective_eval_id",correctiveId},{"external_contact_eval_id",extId}});
}
void proxyResearchSelfTest(){
    Rows rows;for(unsigned i=0;i<20;++i){double x=i*.1;rows.push_back(record({{"x",real(x)},{"duplicate",real(x)},{"y",real(2+6*x)}}));}
    auto model=fit(rows,{"x","duplicate"},{"y"}).model;need(n(model,"rmse")<1e-10&&index(model,"rank")==2,"Rank-deficient proxy fit");auto& c=get(model,"coefficients").array;need(std::abs(number(c[0].array[0])-2)<1e-10&&std::abs(number(c[1].array[0])-3)<1e-10&&std::abs(number(c[2].array[0])-3)<1e-10,"Minimum norm fit");
}
}
