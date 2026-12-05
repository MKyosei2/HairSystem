#include "Foundation.h"
#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <utility>

namespace experiment {
namespace {
[[noreturn]] void invalid(const char* why) { throw std::runtime_error(why); }
std::string_view withoutBom(std::string_view s) {
    if (s.substr(0, 3) == "\xef\xbb\xbf") s.remove_prefix(3);
    return s;
}
void appendCodePoint(std::string& s, unsigned c) {
    if (c <= 0x7f) s += static_cast<char>(c);
    else if (c <= 0x7ff) { s += static_cast<char>(0xc0 | (c >> 6)); s += static_cast<char>(0x80 | (c & 63)); }
    else if (c <= 0xffff) { s += static_cast<char>(0xe0 | (c >> 12)); s += static_cast<char>(0x80 | ((c >> 6) & 63)); s += static_cast<char>(0x80 | (c & 63)); }
    else { s += static_cast<char>(0xf0 | (c >> 18)); s += static_cast<char>(0x80 | ((c >> 12) & 63)); s += static_cast<char>(0x80 | ((c >> 6) & 63)); s += static_cast<char>(0x80 | (c & 63)); }
}
class Parser {
    std::string_view s; std::size_t i = 0;
    char peek() const { return i < s.size() ? s[i] : '\0'; }
    bool take(char c) { if (i < s.size() && s[i] == c) { ++i; return true; } return false; }
    char next() { if (i >= s.size()) invalid("Unexpected end of JSON"); return s[i++]; }
    void ws() { while (i < s.size() && (s[i]==' ' || s[i]=='\t' || s[i]=='\n' || s[i]=='\r')) ++i; }
    void literal(std::string_view v) { if (s.substr(i,v.size()) != v) invalid("Invalid JSON literal"); i += v.size(); }
    unsigned hex4() {
        unsigned v=0;
        for(int j=0;j<4;++j) {
            char c=next(); unsigned x;
            if(c>='0'&&c<='9') x=c-'0'; else if(c>='a'&&c<='f') x=c-'a'+10; else if(c>='A'&&c<='F') x=c-'A'+10; else invalid("Invalid JSON unicode escape");
            v=(v<<4)|x;
        } return v;
    }
    std::string string() {
        if (!take('"')) invalid("Expected JSON string");
        std::string out;
        for (;;) {
            char c=next();
            if(c=='"') break;
            if(static_cast<unsigned char>(c)<32) invalid("Control character in JSON string");
            if(c!='\\') { out+=c; continue; }
            switch(next()) {
            case '"': out+='"'; break; case '\\': out+='\\'; break; case '/': out+='/'; break;
            case 'b': out+='\b'; break; case 'f': out+='\f'; break; case 'n': out+='\n'; break;
            case 'r': out+='\r'; break; case 't': out+='\t'; break;
            case 'u': {
                unsigned cp=hex4();
                if(cp>=0xd800&&cp<=0xdbff) {
                    if(!take('\\')||!take('u')) invalid("Unpaired JSON high surrogate");
                    unsigned low=hex4(); if(low<0xdc00||low>0xdfff) invalid("Invalid JSON low surrogate");
                    cp=0x10000+((cp-0xd800)<<10)+(low-0xdc00);
                } else if(cp>=0xdc00&&cp<=0xdfff) invalid("Unpaired JSON low surrogate");
                appendCodePoint(out,cp); break;
            }
            default: invalid("Invalid JSON escape");
            }
        }
        (void)wide(out); // strict UTF-8 including unescaped input bytes
        return out;
    }
    static bool digit(char c) { return c>='0'&&c<='9'; }
    Json number() {
        const auto start=i; take('-');
        if (!take('0')) { if(!digit(peek())) invalid("Invalid JSON number"); while(digit(peek())) ++i; }
        if(take('.')) { if(!digit(peek())) invalid("Invalid JSON fraction"); while(digit(peek())) ++i; }
        if(take('e')||take('E')) { if(!take('+')) take('-'); if(!digit(peek())) invalid("Invalid JSON exponent"); while(digit(peek())) ++i; }
        Json v; v.kind=Json::Kind::Number; v.scalar=std::string(s.substr(start,i-start)); return v;
    }
    Json value(unsigned depth) {
        if(depth>128) invalid("JSON nesting limit exceeded");
        ws();
        if(peek()=='"') return Json::string(string());
        if(take('{')) {
            std::map<std::string,Json> obj; ws();
            if(!take('}')) for(;;) {
                ws(); auto key=string(); ws(); if(!take(':')) invalid("Expected JSON colon");
                auto v=value(depth+1); if(!obj.emplace(std::move(key),std::move(v)).second) invalid("Duplicate JSON key");
                ws(); if(take('}')) break; if(!take(',')) invalid("Expected JSON comma");
            }
            return Json::record(std::move(obj));
        }
        if(take('[')) {
            std::vector<Json> arr; ws();
            if(!take(']')) for(;;) { arr.push_back(value(depth+1)); ws(); if(take(']')) break; if(!take(',')) invalid("Expected JSON comma"); }
            return Json::list(std::move(arr));
        }
        if(peek()=='t') { literal("true"); return Json::boolean(true); }
        if(peek()=='f') { literal("false"); return Json::boolean(false); }
        if(peek()=='n') { literal("null"); return {}; }
        if(peek()=='-'||digit(peek())) return number();
        invalid("Invalid JSON value");
    }
public:
    explicit Parser(std::string_view v):s(withoutBom(v)) {}
    Json parse() { auto v=value(0); ws(); if(i!=s.size()) invalid("Trailing JSON bytes"); return v; }
};
void quote(std::string& o, std::string_view s) {
    (void)wide(s);
    const char* hex="0123456789abcdef";
    o+='"';
    for(unsigned char c:s) {
        switch(c) {
        case '"': o+="\\\""; break; case '\\': o+="\\\\"; break;
        case '\b': o+="\\b"; break; case '\f': o+="\\f"; break; case '\n': o+="\\n"; break; case '\r': o+="\\r"; break; case '\t': o+="\\t"; break;
        default: if(c<32) { o+="\\u00"; o+=hex[c>>4]; o+=hex[c&15]; } else o+=static_cast<char>(c);
        }
    } o+='"';
}
void emit(std::string& o,const Json& v,unsigned depth) {
    if(depth>128) invalid("JSON nesting limit exceeded");
    switch(v.kind) {
    case Json::Kind::Null: o+="null"; break;
    case Json::Kind::Bool: if(v.scalar!="true"&&v.scalar!="false") invalid("Invalid boolean"); o+=v.scalar; break;
    case Json::Kind::Number: if(Parser(v.scalar).parse().kind!=Json::Kind::Number) invalid("Invalid numeric value"); o+=v.scalar; break;
    case Json::Kind::String: quote(o,v.scalar); break;
    case Json::Kind::Array: { o+='['; bool first=true; for(const auto& item:v.array) { if(!first)o+=','; first=false; emit(o,item,depth+1); } o+=']'; break; }
    case Json::Kind::Object: { o+='{'; bool first=true; for(const auto& kv:v.object) { if(!first)o+=','; first=false; quote(o,kv.first); o+=':'; emit(o,kv.second,depth+1); } o+='}'; break; }
    }
}
double percentile(const std::vector<double>& a,double fraction) {
    const double p=static_cast<double>(a.size()-1)*fraction;
    const auto low=static_cast<std::size_t>(std::floor(p)), high=static_cast<std::size_t>(std::ceil(p));
    if(low==high)return a[low];
    const double w=p-static_cast<double>(low);
    return a[low]*(1-w)+a[high]*w;
}
}
Json Json::boolean(bool v) { Json j; j.kind=Kind::Bool; j.scalar=v?"true":"false"; return j; }
Json Json::number(std::uint64_t v) { Json j; j.kind=Kind::Number; j.scalar=std::to_string(v); return j; }
Json Json::string(std::string v) { Json j; j.kind=Kind::String; j.scalar=std::move(v); return j; }
Json Json::list(std::vector<Json> v) { Json j; j.kind=Kind::Array; j.array=std::move(v); return j; }
Json Json::record(std::map<std::string,Json> v) { Json j; j.kind=Kind::Object; j.object=std::move(v); return j; }
Json parseJson(std::string_view s) { return Parser(s).parse(); }
std::string dumpJson(const Json& v) { std::string o; emit(o,v,0); return o; }
std::vector<Json> parseJsonLines(std::string_view s) {
    s=withoutBom(s); std::vector<Json> out;
    while(!s.empty()) {
        auto end=s.find('\n'); auto line=s.substr(0,end);
        if(line.find_first_not_of(" \t\r")!=std::string_view::npos) out.push_back(parseJson(line));
        if(end==std::string_view::npos) break; s.remove_prefix(end+1);
    } return out;
}
std::vector<std::vector<std::string>> parseCsv(std::string_view s) {
    s=withoutBom(s); (void)wide(s);
    std::vector<std::vector<std::string>> rows; std::vector<std::string> row; std::string field;
    enum State { Start, Plain, Quoted, Closed }; State state=Start; bool pending=false;
    auto pushField=[&] { row.push_back(std::move(field)); field.clear(); state=Start; };
    auto pushRow=[&] { pushField(); rows.push_back(std::move(row)); row.clear(); pending=false; };
    for(std::size_t i=0;i<s.size();++i) {
        char c=s[i]; pending=true;
        if(state==Quoted) {
            if(c=='"') { if(i+1<s.size()&&s[i+1]=='"') { field+='"'; ++i; } else state=Closed; }
            else field+=c;
            continue;
        }
        if(c==',') { pushField(); continue; }
        if(c=='\r'||c=='\n') { if(c=='\r'&&i+1<s.size()&&s[i+1]=='\n')++i; pushRow(); continue; }
        if(state==Closed) invalid("Unexpected bytes after quoted CSV field");
        if(c=='"') { if(state!=Start) invalid("Unexpected quote in CSV field"); state=Quoted; continue; }
        field+=c; state=Plain;
    }
    if(state==Quoted) invalid("Unterminated quoted CSV field");
    if(pending) pushRow();
    return rows;
}
std::string dumpCsv(const std::vector<std::vector<std::string>>& rows) {
    std::string out;
    for(const auto& row:rows) {
        if(row.empty()) invalid("CSV row must contain at least one field");
        bool first=true;
        for(const auto& field:row) {
            (void)wide(field);
            if(!first)out+=','; first=false;
            if(field.empty()||field.find_first_of(",\"\r\n")!=std::string::npos) { out+='"'; for(char c:field) { if(c=='"')out+='"'; out+=c; } out+='"'; }
            else out+=field;
        } out+="\r\n";
    } return out;
}
Statistics summarize(std::vector<double> a,double budget) {
    if(!std::isfinite(budget)) invalid("Nonfinite budget");
    a.erase(std::remove_if(a.begin(),a.end(),[](double v){return !std::isfinite(v);}),a.end());
    Statistics s; s.count=a.size(); if(a.empty())return s;
    std::sort(a.begin(),a.end());
    // Compensated sum, not a claim of bit-for-bit Python statistics.fmean parity.
    double sum=0, correction=0;
    for(double v:a) { double t=sum+v; if(std::abs(sum)>=std::abs(v))correction+=(sum-t)+v;else correction+=(v-t)+sum; sum=t; }
    s.mean=(sum+correction)/static_cast<double>(a.size());
    if(!std::isfinite(s.mean))invalid("Statistics overflow");
    s.median=percentile(a,0.5);s.p95=percentile(a,0.95);s.p99=percentile(a,0.99);
    s.minimum=a.front();s.maximum=a.back();
    s.overBudgetRate=static_cast<double>(std::count_if(a.begin(),a.end(),[&](double v){return v>budget;}))/static_cast<double>(a.size());
    return s;
}
}
