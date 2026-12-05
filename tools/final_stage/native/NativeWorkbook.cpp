#include "NativeSqlite.h"
#include <algorithm>
#include <cmath>
#include <set>
#include <stdexcept>
#include <sstream>
#include <limits>
#include <fstream>
namespace experiment {
namespace {
void need(bool b,const char* m){if(!b)throw std::runtime_error(m);}
void u16(std::string& b,std::uint16_t n){for(unsigned i=0;i<2;++i)b.push_back(static_cast<char>((n>>(8*i))&255));}
void u32(std::string& b,std::uint32_t n){for(unsigned i=0;i<4;++i)b.push_back(static_cast<char>((n>>(8*i))&255));}
std::uint32_t crcUpdate(std::uint32_t x,std::string_view s){static const auto table=[](){std::vector<std::uint32_t> a(256);for(unsigned i=0;i<256;++i){auto y=static_cast<std::uint32_t>(i);for(unsigned n=0;n<8;++n)y=(y>>1)^((y&1)?0xedb88320u:0);a[i]=y;}return a;}();for(unsigned char ch:s)x=(x>>8)^table[(x^ch)&255];return x;}
std::uint32_t crc(std::string_view s){return crcUpdate(0xffffffffu,s)^0xffffffffu;}
struct Zip{
    fs::path output,stage,temp;std::ofstream file;std::string central,entry;std::uint64_t offset=0,length=0;
    std::uint32_t hash=0xffffffffu;unsigned count=0;std::set<std::string> names;bool opened=false;
    explicit Zip(const fs::path& target):output(fs::absolute(target)){
        fs::create_directories(output.parent_path());need(!fs::exists(output),"Workbook output already exists");
        stage=output;stage+=L".building";need(fs::create_directory(stage),"Workbook staging directory exists");
        temp=stage/L"workbook.tmp";file.open(temp,std::ios::binary|std::ios::trunc);
        if(!file){std::error_code ec;fs::remove_all(stage,ec);throw std::runtime_error("Cannot open workbook staging file");}
    }
    ~Zip(){file.close();std::error_code ec;fs::remove_all(stage,ec);}
    std::uint64_t position(){auto p=file.tellp();need(p>=std::streampos(0),"Workbook position failed");return static_cast<std::uint64_t>(static_cast<std::streamoff>(p));}
    void put(std::string_view data){need(data.size()<=0xffffffffull&&position()+data.size()<=0xffffffffull,"ZIP32 archive bound; split raw frames");file.write(data.data(),static_cast<std::streamsize>(data.size()));need(bool(file),"Workbook write failed");}
    void begin(const std::string& name){
        need(!opened&&name.size()<65536&&count<65535&&names.insert(name).second,"Invalid ZIP entry");
        entry=name;offset=position();length=0;hash=0xffffffffu;opened=true;
        std::string h;u32(h,0x04034b50);u16(h,20);u16(h,0x800);u16(h,0);u16(h,0);u16(h,33);u32(h,0);u32(h,0);u32(h,0);u16(h,static_cast<std::uint16_t>(name.size()));u16(h,0);h+=name;put(h);
    }
    void append(std::string_view data){need(opened&&length+data.size()<=0xffffffffull,"ZIP32 entry bound");put(data);hash=crcUpdate(hash,data);length+=data.size();}
    void end(){
        need(opened,"No ZIP entry");auto finish=position();auto size=static_cast<std::uint32_t>(length),sum=hash^0xffffffffu;
        std::string patch;u32(patch,sum);u32(patch,size);u32(patch,size);file.seekp(static_cast<std::streamoff>(offset+14));put(patch);file.seekp(static_cast<std::streamoff>(finish));need(bool(file),"Workbook seek failed");
        u32(central,0x02014b50);u16(central,20);u16(central,20);u16(central,0x800);u16(central,0);u16(central,0);u16(central,33);u32(central,sum);u32(central,size);u32(central,size);u16(central,static_cast<std::uint16_t>(entry.size()));u16(central,0);u16(central,0);u16(central,0);u16(central,0);u32(central,0);u32(central,static_cast<std::uint32_t>(offset));central+=entry;++count;opened=false;
    }
    void add(const std::string& name,const std::string& data){begin(name);append(data);end();}
    void finish(){
        need(!opened&&position()+central.size()+22<=0xffffffffull,"ZIP32 central directory bound");
        auto off=static_cast<std::uint32_t>(position()),size=static_cast<std::uint32_t>(central.size());put(central);
        std::string tail;u32(tail,0x06054b50);u16(tail,0);u16(tail,0);u16(tail,static_cast<std::uint16_t>(count));u16(tail,static_cast<std::uint16_t>(count));u32(tail,size);u32(tail,off);u16(tail,0);put(tail);file.flush();need(bool(file),"Workbook flush failed");file.close();need(bool(file),"Workbook close failed");need(!fs::exists(output),"Workbook appeared during export");fs::rename(temp,output);
    }
};
std::string xml(std::string_view s){std::string r;for(unsigned char c:s){if(c<32&&c!=9&&c!=10&&c!=13)continue;switch(c){case '&':r+="&amp;";break;case '<':r+="&lt;";break;case '>':r+="&gt;";break;case '"':r+="&quot;";break;case '\'':r+="&apos;";break;default:r+=static_cast<char>(c);}}return r;}
std::string col(std::size_t n){std::string s;do{s.insert(s.begin(),static_cast<char>('A'+n%26));if(n<26)break;n=n/26-1;}while(true);return s;}
std::string cell(const Json& j,const std::string& address,bool head){
    auto prefix="<c r=\""+address+"\""+(head?" s=\"1\"":"");
    if(j.kind==Json::Kind::Null)return prefix+"/>";
    if(j.kind==Json::Kind::Number)return prefix+"><v>"+j.scalar+"</v></c>";
    if(j.kind==Json::Kind::Bool)return prefix+" t=\"b\"><v>"+(j.scalar=="true"?"1":"0")+"</v></c>";
    auto value=j.kind==Json::Kind::String?j.scalar:dumpJson(j);
    // Excel's per-cell length limit is in UTF-16 code units; keep source in SQLite, reject silent truncation.
    need(wide(value).size()<=32767,"Excel cell exceeds 32767 UTF-16 characters");
    return prefix+" t=\"inlineStr\"><is><t xml:space=\"preserve\">"+xml(value)+"</t></is></c>";
}
constexpr auto declaration="<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>";
constexpr auto ns="http://schemas.openxmlformats.org/spreadsheetml/2006/main";
constexpr auto rel="http://schemas.openxmlformats.org/officeDocument/2006/relationships";
}
void writeNativeWorkbook(const fs::path& output,const std::vector<std::pair<std::string,SqlRows>>& sheets){
    need(!sheets.empty()&&sheets.size()<65530,"Workbook sheet count");need(crc("123456789")==0xcbf43926u,"CRC32 self-check");
    Zip z(output);std::string content=std::string(declaration)+"<Types xmlns=\"http://schemas.openxmlformats.org/package/2006/content-types\"><Default Extension=\"rels\" ContentType=\"application/vnd.openxmlformats-package.relationships+xml\"/><Default Extension=\"xml\" ContentType=\"application/xml\"/><Override PartName=\"/xl/workbook.xml\" ContentType=\"application/vnd.openxmlformats-officedocument.spreadsheetml.sheet.main+xml\"/><Override PartName=\"/xl/styles.xml\" ContentType=\"application/vnd.openxmlformats-officedocument.spreadsheetml.styles+xml\"/>";
    std::string book=std::string(declaration)+"<workbook xmlns=\""+ns+"\" xmlns:r=\""+rel+"\"><sheets>",rels=std::string(declaration)+"<Relationships xmlns=\"http://schemas.openxmlformats.org/package/2006/relationships\">";
    std::set<std::string> names;for(std::size_t i=0;i<sheets.size();++i){auto& name=sheets[i].first;auto& t=sheets[i].second;need(!name.empty()&&wide(name).size()<=31&&name.find_first_of("[]:*?/\\")==std::string::npos&&names.insert(name).second,"Invalid workbook sheet name");need(t.columns.size()<=16384&&t.size()<1048576,"Excel worksheet limit");
        auto id=std::to_string(i+1),file="worksheets/sheet"+id+".xml";book+="<sheet name=\""+xml(name)+"\" sheetId=\""+id+"\" r:id=\"rId"+id+"\"/>";rels+="<Relationship Id=\"rId"+id+"\" Type=\""+rel+"/worksheet\" Target=\""+file+"\"/>";content+="<Override PartName=\"/xl/"+file+"\" ContentType=\"application/vnd.openxmlformats-officedocument.spreadsheetml.worksheet+xml\"/>";
        std::string w=std::string(declaration)+"<worksheet xmlns=\""+ns+"\"><sheetViews><sheetView workbookViewId=\"0\"><pane ySplit=\"1\" topLeftCell=\"A2\" activePane=\"bottomLeft\" state=\"frozen\"/></sheetView></sheetViews><sheetFormatPr defaultRowHeight=\"15\"/>";
        if(!t.columns.empty()){w+="<cols>";for(std::size_t j=0;j<t.columns.size();++j){std::size_t width=t.columns[j].size();for(auto& row:t.rows){auto it=row.object.find(t.columns[j]);if(it!=row.object.end())width=std::max(width,it->second.scalar.size());}auto k=std::to_string(j+1);w+="<col min=\""+k+"\" max=\""+k+"\" width=\""+std::to_string(std::clamp(width+2,std::size_t(12),std::size_t(42)))+"\" customWidth=\"1\"/>";}w+="</cols>";}
        w+="<sheetData><row r=\"1\">";for(std::size_t j=0;j<t.columns.size();++j)w+=cell(Json::string(t.columns[j]),col(j)+"1",true);w+="</row>";
        z.begin("xl/"+file);z.append(w);w.clear();std::size_t rowNumber=0;
        const auto emit=[&](const Json& row){need(rowNumber<t.size(),"Too many streamed rows");auto n=std::to_string(++rowNumber+1);w+="<row r=\""+n+"\">";for(std::size_t j=0;j<t.columns.size();++j){auto it=row.object.find(t.columns[j]);if(it!=row.object.end())w+=cell(it->second,col(j)+n,false);}w+="</row>";if(w.size()>=65536){z.append(w);w.clear();}};
        if(t.stream)t.stream(emit);else for(const auto& row:t.rows)emit(row);
        need(rowNumber==t.size(),"Workbook streamed row count mismatch");
        w+="</sheetData>";
        if(!t.columns.empty())w+="<autoFilter ref=\"A1:"+col(t.columns.size()-1)+std::to_string(t.size()+1)+"\"/>";
        if(t.size()!=0){unsigned priority=1;for(std::size_t j=0;j<t.columns.size();++j){auto& k=t.columns[j];auto ends=[&](const std::string& suffix){return k.size()>=suffix.size()&&k.substr(k.size()-suffix.size())==suffix;};if(ends("_valid")||ends("_present")||k=="method_identity"||k=="real_measurement"){auto c=col(j);w+="<conditionalFormatting sqref=\""+c+"2:"+c+std::to_string(t.size()+1)+"\"><cfRule type=\"cellIs\" dxfId=\"0\" priority=\""+std::to_string(priority++)+"\" operator=\"equal\"><formula>&quot;PASS&quot;</formula></cfRule><cfRule type=\"cellIs\" dxfId=\"1\" priority=\""+std::to_string(priority++)+"\" operator=\"equal\"><formula>&quot;FAIL&quot;</formula></cfRule></conditionalFormatting>";}}}
        w+="</worksheet>";z.append(w);z.end();
    }
    book+="</sheets></workbook>";rels+="<Relationship Id=\"rIdStyles\" Type=\""+std::string(rel)+"/styles\" Target=\"styles.xml\"/></Relationships>";content+="</Types>";
    z.add("[Content_Types].xml",content);z.add("_rels/.rels",std::string(declaration)+"<Relationships xmlns=\"http://schemas.openxmlformats.org/package/2006/relationships\"><Relationship Id=\"rId1\" Type=\""+rel+"/officeDocument\" Target=\"xl/workbook.xml\"/></Relationships>");
    z.add("xl/workbook.xml",book);z.add("xl/_rels/workbook.xml.rels",rels);
    z.add("xl/styles.xml",std::string(declaration)+R"(<styleSheet xmlns="http://schemas.openxmlformats.org/spreadsheetml/2006/main"><fonts count="2"><font><sz val="11"/><name val="Calibri"/></font><font><b/><color rgb="FFFFFFFF"/><sz val="11"/><name val="Calibri"/></font></fonts><fills count="3"><fill><patternFill patternType="none"/></fill><fill><patternFill patternType="gray125"/></fill><fill><patternFill patternType="solid"><fgColor rgb="FF1F4E78"/><bgColor indexed="64"/></patternFill></fill></fills><borders count="1"><border><left/><right/><top/><bottom/><diagonal/></border></borders><cellStyleXfs count="1"><xf numFmtId="0" fontId="0" fillId="0" borderId="0"/></cellStyleXfs><cellXfs count="2"><xf numFmtId="0" fontId="0" fillId="0" borderId="0" xfId="0"/><xf numFmtId="0" fontId="1" fillId="2" borderId="0" xfId="0" applyFont="1" applyFill="1"/></cellXfs><cellStyles count="1"><cellStyle name="Normal" xfId="0" builtinId="0"/></cellStyles><dxfs count="2"><dxf><fill><patternFill patternType="solid"><fgColor rgb="FFC6EFCE"/></patternFill></fill></dxf><dxf><fill><patternFill patternType="solid"><fgColor rgb="FFFFC7CE"/></patternFill></fill></dxf></dxfs></styleSheet>)");
    z.finish();
}
}
