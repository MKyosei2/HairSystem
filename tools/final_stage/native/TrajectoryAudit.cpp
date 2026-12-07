#include "Foundation.h"
#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <cstring>
#include <fstream>
#include <limits>
#include <stdexcept>
#include <optional>
#define WIN32_LEAN_AND_MEAN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
namespace experiment {
namespace {
using U=std::uint64_t;
void need(bool b,const char* m){if(!b)throw std::runtime_error(m);}
Json real(double d){need(std::isfinite(d),"Nonfinite trajectory statistic");char b[96];auto r=std::to_chars(b,b+sizeof(b),d,std::chars_format::general);need(r.ec==std::errc{},"Trajectory number format");return parseJson(std::string_view(b,r.ptr-b));}
Json opt(const std::optional<double>& d){return d?real(*d):Json{};}
void maxOpt(std::optional<double>& a,double x){if(!a||x>*a)a=x;}
std::uint32_t le(const char* p){std::uint32_t n=0;for(unsigned i=0;i<4;++i)n|=std::uint32_t(static_cast<unsigned char>(p[i]))<<(8*i);return n;}
void exact(std::istream& in,char* p,std::size_t n){in.read(p,static_cast<std::streamsize>(n));need(static_cast<std::size_t>(in.gcount())==n,"Truncated trajectory payload");}
template<std::size_t N> bool readHeader(std::istream& in,std::array<std::uint32_t,N>& h){
    std::array<char,N*4> b{};in.read(b.data(),b.size());
    if(in.gcount()==0&&in.eof())return false;
    need(in.gcount()==static_cast<std::streamsize>(b.size()),"Truncated trajectory header");
    for(unsigned i=0;i<N;++i)h[i]=le(b.data()+4*i);return true;
}
struct Snapshot {
    std::array<std::uint32_t,5> h{};std::vector<float> p,old;
};
struct Reader {
    std::ifstream in;std::optional<U> last;
    explicit Reader(const fs::path& p):in(p,std::ios::binary){need(bool(in),"Cannot open trajectory");}
    bool next(Snapshot& s){
        if(!readHeader(in,s.h))return false;
        auto [magic,frame,count,particles,guides]=s.h;
        need(magic==0x47545231&&(!last||frame>*last)&&particles>=2&&guides>=1&&U(guides)*particles==count&&count<=16000000,"Invalid Guide snapshot identity");last=frame;
        static_assert(sizeof(float)==4&&std::numeric_limits<float>::is_iec559);
        // Windows x64 is little-endian. Read one snapshot at a time.
        s.p.resize(std::size_t(count)*4);s.old.resize(s.p.size());
        exact(in,reinterpret_cast<char*>(s.p.data()),s.p.size()*4);
        exact(in,reinterpret_cast<char*>(s.old.data()),s.old.size()*4);return true;
    }
};
struct CertReader {
    std::ifstream in;std::optional<U> last;std::array<std::uint32_t,4> h{};std::vector<std::uint32_t> flags;
    explicit CertReader(const fs::path& p):in(p,std::ios::binary){need(bool(in),"Cannot open classification");}
    bool next(){
        if(!readHeader(in,h))return false;
        need(h[0]==0x43455231&&(!last||h[1]>*last)&&h[2]>0&&h[2]<=16000000&&h[3]<=1,"Invalid classification identity");last=h[1];
        flags.resize(h[3]?std::size_t(h[2])*4:0);
        if(!flags.empty())exact(in,reinterpret_cast<char*>(flags.data()),flags.size()*4);return true;
    }
};
bool finite(const std::vector<float>& a,std::size_t i){return std::isfinite(a[i])&&std::isfinite(a[i+1])&&std::isfinite(a[i+2]);}
double d2(const std::vector<float>& a,std::size_t i,const std::vector<float>& b,std::size_t j){
    double s=0;for(unsigned k=0;k<3;++k){double d=double(a[i+k])-double(b[j+k]);s+=d*d;}return s;
}
struct Coverage {
    U next,stop,count=0;
    Coverage(U first,U last):next(first),stop(last){
        need(first<last&&last<=U(std::numeric_limits<std::uint32_t>::max())+1,"Invalid measurement window");next+=((120-next%120)%120);
    }
    void observe(U frame){need(frame==next&&frame<stop,"Snapshot coverage mismatch");next+=120;++count;}
    void finish(){need(count>0&&next>=stop,"Snapshot coverage mismatch");}
};
}
Json compareTrajectories(const fs::path& left,const fs::path& reference,U first,U stop,double dt){
    need(std::isfinite(dt)&&dt>0,"Invalid timestep");Coverage coverage(first,stop);
    Reader a(left),b(reference);Snapshot p,q;std::vector<Json> rows;
    U invalidTotal=0;std::optional<double> maxPosition,maxVelocity;std::vector<std::pair<double,double>> trend;
    for(;;){
        bool x=a.next(p),y=b.next(q);need(x==y,"Mismatched Guide snapshot count");if(!x)break;
        need(p.h==q.h,"Mismatched Guide snapshot identities");
        const auto frame=p.h[1],count=p.h[2],particles=p.h[3],guides=p.h[4];if(frame<first||frame>=stop)continue;
        coverage.observe(frame);double sq=0,vsq=0,maxSq=0,maxV=0,maxLength=0;U invalid=0,valid=0,worst=0;
        for(U k=0;k<count;++k){
            auto i=std::size_t(k)*4;
            if(!finite(p.p,i)||!finite(q.p,i)||!finite(p.old,i)||!finite(q.old,i)){++invalid;continue;}
            double pos=d2(p.p,i,q.p,i),v=0;
            for(unsigned j=0;j<3;++j){double d=(double(p.p[i+j])-p.old[i+j])-(double(q.p[i+j])-q.old[i+j]);v+=d*d;}
            v/=dt*dt;sq+=pos;vsq+=v;++valid;if(pos>=maxSq){maxSq=pos;worst=k;}maxV=std::max(maxV,v);
            if(k%particles&&finite(p.p,i-4)&&finite(q.p,i-4))maxLength=std::max(maxLength,std::abs(std::sqrt(d2(p.p,i,p.p,i-4))-std::sqrt(d2(q.p,i,q.p,i-4)))*1000);
        }
        invalidTotal+=invalid;auto metric=[&](double d){return valid?real(d):Json{};};
        double rmse=valid?std::sqrt(sq/valid)*1000:0,vrmse=valid?std::sqrt(vsq/valid)*1000:0,mp=std::sqrt(maxSq)*1000,mv=std::sqrt(maxV)*1000;
        if(valid){maxOpt(maxPosition,mp);maxOpt(maxVelocity,mv);if(!invalid)trend.emplace_back(frame,rmse);}
        rows.push_back(Json::record({{"frame",Json::number(frame)},{"points",Json::number(count)},{"guides",Json::number(guides)},{"particles_per_guide",Json::number(particles)},
            {"invalid_points",Json::number(invalid)},{"valid_points",Json::number(valid)},{"position_rmse_mm",metric(rmse)},{"position_max_mm",metric(mp)},
            {"velocity_rmse_mm_per_s",metric(vrmse)},{"velocity_max_mm_per_s",metric(mv)},{"segment_length_difference_max_mm",metric(maxLength)},
            {"worst_guide",valid?Json::number(worst/particles):Json{}},{"worst_local_point",valid?Json::number(worst%particles):Json{}}}));
    }
    coverage.finish();std::optional<double> slope;
    if(trend.size()>=2&&trend.size()==rows.size()){double xm=0,ym=0,xx=0,xy=0;for(auto t:trend){xm+=t.first;ym+=t.second;}xm/=trend.size();ym/=trend.size();for(auto t:trend){xx+=(t.first-xm)*(t.first-xm);xy+=(t.first-xm)*(t.second-ym);}slope=1000*xy/xx;}
    auto edge=[](const Json& r){return r.object.at("invalid_points").scalar=="0"?r.object.at("position_rmse_mm"):Json{};};
    return Json::record({{"samples",Json::list(rows)},{"sample_frames",Json::number(rows.size())},{"position_rmse_trend_mm_per_1000_frames",opt(slope)},
        {"position_rmse_first_mm",edge(rows.front())},{"position_rmse_last_mm",edge(rows.back())},{"invalid_points",Json::number(invalidTotal)},
        {"position_max_mm",opt(maxPosition)},{"velocity_max_mm_per_s",opt(maxVelocity)},{"scope",Json::string("Independent trajectories sampled every 120 frames; not analytic ground truth.")}});
}
Json auditStaticClassification(const fs::path& left,const fs::path& reference,const fs::path& flags,U first,U stop,double threshold){
    need(std::isfinite(threshold)&&threshold>0,"Invalid certificate criteria");Coverage coverage(first,stop);Reader a(left),b(reference);CertReader c(flags);Snapshot p,q;
    U partial=0,statics=0,invalid=0,excessive=0;std::optional<double> maximum;
    for(;;){
        bool x=a.next(p),y=b.next(q),z=c.next();need(x==y&&x==z,"Classification/trajectory snapshot count mismatch");if(!x)break;
        need(p.h==q.h&&p.h[1]==c.h[1]&&U(p.h[4])*(p.h[3]-1)==c.h[2],"Classification/trajectory frame mismatch");
        if(p.h[1]<first||p.h[1]>=stop)continue;coverage.observe(p.h[1]);if(!c.h[3])continue;++partial;
        for(U i=0;i<c.h[2];++i){
            auto k=std::size_t(i)*4;auto d=c.flags[k],r=c.flags[k+1],repair=c.flags[k+2],bad=c.flags[k+3];
            need(d<=1&&r<=1&&repair<=1&&bad<=1&&d+r+repair==1&&bad<=repair,"Invalid classification flags");if(!r)continue;++statics;
            U points=p.h[3],start=(i/(points-1))*points+i%(points-1);auto j=std::size_t(start)*4;
            if(!finite(p.p,j)||!finite(q.p,j)||!finite(p.p,j+4)||!finite(q.p,j+4)){++invalid;continue;}
            double error=std::sqrt(std::max(d2(p.p,j,q.p,j),d2(p.p,j+4,q.p,j+4)))*1000;
            maxOpt(maximum,error);if(error>threshold)++excessive;
        }
    }
    coverage.finish();auto valid=statics-invalid;
    return Json::record({{"status",Json::string(invalid||!valid?"INCONCLUSIVE":excessive?"NOT_SUPPORTED":"SUPPORTED")},{"sample_frames",Json::number(coverage.count)},
        {"partial_sample_frames",Json::number(partial)},{"static_group_samples",Json::number(statics)},{"invalid_static_samples",Json::number(invalid)},
        {"static_error_exceedances",Json::number(excessive)},{"static_error_exceedance_ratio",valid?real(double(excessive)/valid):Json{}},
        {"max_static_endpoint_error_mm",opt(maximum)},{"threshold_mm",real(threshold)},
        {"scope",Json::string("sampled pre-solve static classifications joined to independent full-update trajectory; not causal false-negative rate or all-frame proof")}});
}
void trajectorySelfTest(){
    auto root=fs::temp_directory_path()/(L"HairTrajectory_"+std::to_wstring(GetCurrentProcessId())+L"_"+std::to_wstring(GetTickCount64()));
    need(fs::create_directory(root),"Trajectory test directory exists");
    auto put=[](std::string& s,std::uint32_t n){for(unsigned i=0;i<4;++i)s+=static_cast<char>((n>>(8*i))&255);};
    try{
        std::string h;for(auto v:{0x47545231u,120u,2u,2u,1u})put(h,v);
        std::string p=h,q=h;for(unsigned i=0;i<16;++i){float x=i==4?0.001f:0;std::uint32_t raw;std::memcpy(&raw,&x,4);put(p,raw);put(q,0);}
        writeNewFile(root/L"p.bin",p);writeNewFile(root/L"q.bin",q);
        auto r=compareTrajectories(root/L"p.bin",root/L"q.bin",120,121,1.0/60);
        need(std::abs(std::stod(r.object.at("position_max_mm").scalar)-1)<1e-5,"Trajectory position test");
        need(std::abs(std::stod(r.object.at("velocity_max_mm_per_s").scalar)-60)<1e-4,"Trajectory velocity test");
        std::string c;for(auto v:{0x43455231u,120u,1u,1u,0u,1u,0u,0u})put(c,v);writeNewFile(root/L"c.bin",c);
        need(auditStaticClassification(root/L"p.bin",root/L"q.bin",root/L"c.bin",120,121,0.5).object.at("status").scalar=="NOT_SUPPORTED","Certificate test");
        writeNewFile(root/L"broken.bin",q.substr(0,q.size()-1));bool rejected=false;try{compareTrajectories(root/L"p.bin",root/L"broken.bin",120,121,1.0/60);}catch(...){rejected=true;}need(rejected,"Truncated trajectory accepted");
    }catch(...){std::error_code ec;fs::remove_all(root,ec);throw;}fs::remove_all(root);
}
}
