#include "Foundation.h"
#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <limits>
#include <stdexcept>

namespace experiment {
namespace {
void need(bool v,const char* m){if(!v)throw std::runtime_error(m);}
Json real(double d){
    need(std::isfinite(d),"Nonfinite visual metric");char b[128];
    auto r=std::to_chars(b,b+sizeof(b),d,std::chars_format::general);
    need(r.ec==std::errc{},"Visual numeric format error");return parseJson(std::string_view(b,r.ptr-b));
}
double number(const Json& j){
    need(j.kind==Json::Kind::Number,"Visual threshold is not numeric");double v=0;
    auto r=std::from_chars(j.scalar.data(),j.scalar.data()+j.scalar.size(),v,std::chars_format::general);
    need(r.ec==std::errc{}&&r.ptr==j.scalar.data()+j.scalar.size()&&std::isfinite(v),"Invalid visual threshold");return v;
}
double get(const Json& j,const char* k,double fallback){
    auto it=j.object.find(k);return it==j.object.end()?fallback:number(it->second);
}
std::uint32_t le(std::string_view b,std::size_t pos,unsigned n){
    need(pos<=b.size()&&n<=b.size()-pos,"Truncated BMP header");
    std::uint32_t v=0;for(unsigned i=0;i<n;++i)v|=static_cast<std::uint32_t>(static_cast<unsigned char>(b[pos+i]))<<(8*i);return v;
}
std::int64_t signed32(std::uint32_t x){return x<=0x7fffffffU?static_cast<std::int64_t>(x):static_cast<std::int64_t>(x)-4294967296LL;}
Json analyze(std::string_view b,unsigned maximumAxisSamples=256){
    need(maximumAxisSamples>=1&&maximumAxisSamples<=32768,"Invalid visual sample limit");
    need(b.size()>=54&&b.substr(0,2)=="BM","Not a BMP file");
    const auto offset=le(b,10,4),dib=le(b,14,4),bits=le(b,28,2);
    need(dib>=40&&static_cast<std::uint64_t>(offset)>=14ull+dib,"Unsupported BMP header");
    auto w64=signed32(le(b,18,4)),sh=signed32(le(b,22,4)),h64=sh<0?-sh:sh;
    need(w64>0&&h64>0&&w64<=32768&&h64<=32768&&le(b,26,2)==1,"Invalid BMP geometry");
    need((bits==24||bits==32)&&le(b,30,4)==0,"Unsupported BMP encoding");
    const int w=static_cast<int>(w64),h=static_cast<int>(h64);
    const std::uint64_t stride=((static_cast<std::uint64_t>(w)*bits+31)/32)*4;
    need(static_cast<std::uint64_t>(offset)+stride*h<=b.size(),"Truncated BMP pixels");
    const int axis=static_cast<int>(maximumAxisSamples);
    const int sx=std::max(1,w/axis),sy=std::max(1,h/axis),ex=std::max(1,w/16),ey=std::max(1,h/16);
    auto pixel=[&](int x,int y){
        auto p=static_cast<std::size_t>(offset+stride*(sh<0?y:h-1-y)+static_cast<std::uint64_t>(x)*(bits/8));
        auto u=[&](std::size_t i){return static_cast<int>(static_cast<unsigned char>(b[p+i]));};
        return std::array<int,4>{u(2),u(1),u(0),bits==32?u(3):255};
    };
    std::array<std::vector<int>,3> corners;
    for(int oy:{0,h-ey})for(int ox:{0,w-ex})for(int y=oy;y<oy+ey;y+=sy)for(int x=ox;x<ox+ex;x+=sx){
        auto p=pixel(x,y);for(unsigned c=0;c<3;++c)corners[c].push_back(p[c]);
    }
    std::array<int,3> bg{};for(unsigned c=0;c<3;++c){std::sort(corners[c].begin(),corners[c].end());bg[c]=corners[c][corners[c].size()/2];}
    auto luma=[](const std::array<int,4>& p){return 0.2126*p[0]+0.7152*p[1]+0.0722*p[2];};
    std::size_t n=0,fg=0;int minX=w,minY=h,maxX=-1,maxY=-1;double sum=0,squares=0;
    for(int y=0;y<h;y+=sy)for(int x=0;x<w;x+=sx){
        auto p=pixel(x,y);double l=luma(p);sum+=l;squares+=l*l;++n;
        if(p[3]>8&&std::max({std::abs(p[0]-bg[0]),std::abs(p[1]-bg[1]),std::abs(p[2]-bg[2])})>=18){
            ++fg;minX=std::min(minX,x);minY=std::min(minY,y);maxX=std::max(maxX,x);maxY=std::max(maxY,y);
        }
    }
    double mean=sum/static_cast<double>(n),variance=std::max(0.0,squares/static_cast<double>(n)-mean*mean);
    double box=fg?static_cast<double>(maxX-minX+sx)/w*static_cast<double>(maxY-minY+sy)/h:0;
    Json bounds;
    if(fg)bounds=Json::record({{"minX",real(static_cast<double>(minX)/w)},{"minY",real(static_cast<double>(minY)/h)},
        {"maxX",real(std::min(1.0,static_cast<double>(maxX+sx)/w))},{"maxY",real(std::min(1.0,static_cast<double>(maxY+sy)/h))}});
    std::array<double,256> hashL{};double hs=0;unsigned idx=0;
    for(int y=0;y<16;++y)for(int x=0;x<16;++x){
        auto l=luma(pixel(std::min(w-1,static_cast<int>((x+0.5)*w/16)),std::min(h-1,static_cast<int>((y+0.5)*h/16))));
        hashL[idx++]=l;hs+=l;
    }
    std::string hash;const char* hex="0123456789abcdef";for(unsigned i=0;i<256;i+=4){
        unsigned digit=0;for(unsigned k=0;k<4;++k)digit=(digit<<1)|(hashL[i+k]>=hs/256?1u:0u);hash+=hex[digit];
    }
    return Json::record({{"schemaVersion",Json::string("hairgpu-visual-metrics-v1")},{"width",Json::number(w)},{"height",Json::number(h)},
        {"bitsPerPixel",Json::number(bits)},{"sampleCount",Json::number(n)},{"backgroundRgb",Json::list({Json::number(bg[0]),Json::number(bg[1]),Json::number(bg[2])})},
        {"nonBackgroundRatio",real(static_cast<double>(fg)/n)},{"foregroundBoundingBoxRatio",real(std::min(1.0,box))},
        {"foregroundBoundingBox",bounds},{"meanLuminance",real(mean)},{"luminanceStdDev",real(std::sqrt(variance))},
        {"averageHash256",Json::string(hash)},{"sha256",Json::string(sha256Bytes(b))}});
}
}
Json analyzeVisualBmp(const fs::path& path,unsigned maximumAxisSamples){return analyze(readFile(path),maximumAxisSamples);}
Json auditVisualBmp(const fs::path& path,const Json& config){
    auto m=analyzeVisualBmp(path);
    bool ok=number(m.object.at("width"))==get(config,"width",1920)&&number(m.object.at("height"))==get(config,"height",1080);
    auto foreground=number(m.object.at("nonBackgroundRatio")),bounds=number(m.object.at("foregroundBoundingBoxRatio")),sd=number(m.object.at("luminanceStdDev"));
    ok=ok&&foreground>=get(config,"minimum_visual_non_background_ratio",0.005)&&foreground<=get(config,"maximum_visual_non_background_ratio",0.92)
        &&bounds>=get(config,"minimum_visual_bounding_box_ratio",0.01)&&bounds<=get(config,"maximum_visual_bounding_box_ratio",0.98)
        &&sd>=get(config,"minimum_visual_luminance_stddev",2.0);
    return Json::record({{"schema",Json::string("hairsystem-cpp-development-visual-audit-v1")},{"formalEvidence",Json::boolean(false)},
        {"integrityPassed",Json::boolean(ok)},{"metrics",m}});
}
void visualSelfTest(){
    // 32x32 uncompressed 24-bit BMP, black background and 16x16 white center.
    std::string b(54+32*32*3,'\0');b[0]='B';b[1]='M';
    auto put=[&](unsigned p,unsigned v,unsigned n){for(unsigned i=0;i<n;++i)b[p+i]=static_cast<char>((v>>(8*i))&255);};
    put(2,static_cast<unsigned>(b.size()),4);put(10,54,4);put(14,40,4);put(18,32,4);put(22,32,4);put(26,1,2);put(28,24,2);
    for(int y=8;y<24;++y)for(int x=8;x<24;++x)for(int c=0;c<3;++c)b[54+(y*32+x)*3+c]=static_cast<char>(255);
    auto m=analyze(b);
    need(number(analyze(b,8).object.at("sampleCount"))==64,"Visual custom sample limit");
    need(number(m.object.at("nonBackgroundRatio"))==0.25&&number(m.object.at("foregroundBoundingBoxRatio"))==0.25,"Visual metrics self-test");
    bool rejected=false;try{(void)analyze(std::string_view(b).substr(0,100));}catch(...){rejected=true;}need(rejected,"Truncated BMP accepted");
}
}
