#pragma once
#include <matjson.hpp>
#include <algorithm>
#include <charconv>
#include <string>
#include <vector>
#include <set>
#include <cctype>
#include <limits>
#include <string_view>
#include <utility>
namespace gdcc {
struct Row {
    int id=0, rank=0, wins=0, best=0;
    std::string name, detail, points, country, difficulty;
    int national=0;
};
inline std::string lower(std::string s) {
    for (auto& c:s) if (c>='A' && c<='Z') c=char(c+32);
    return s;
}
inline std::string clean(std::string s) {
    if (s.size()>100) s.resize(100);
    for (char& c:s) if (static_cast<unsigned char>(c)<32) c=' ';
    return s;
}
inline int integer(matjson::Value const& v) {
    auto n=v.asInt().unwrapOr(0);
    if (v.isString()) {
        auto s=v.asString().unwrapOrDefault();
        auto end=s.data()+s.size();
        auto r=std::from_chars(s.data(),end,n);
        if(r.ec!=std::errc{} || r.ptr!=end) return 0;
    }
    return n>0 && n<=std::numeric_limits<int>::max()?int(n):0;
}
inline std::string field(matjson::Value const& v) {return clean(v.asString().unwrapOrDefault());}
inline bool printable(std::string const& s) {
    return !s.empty() && std::all_of(s.begin(),s.end(),[](unsigned char c){return c>=32 && c<127;});
}
inline std::string shortName(std::string s,size_t limit=26) {
    if(s.size()>limit) s=s.substr(0,limit-3)+"...";
    return s;
}
inline Row parseRow(matjson::Value const& v,bool player) {
    Row a;
    a.id=integer(v["id"]);
    a.rank=integer(v[player?"rank":"position"]);
    a.name=field(v["name"]);
    a.points=v["points"].isNumber()?v["points"].dump():field(v["points"]);
    if (a.points.empty() || a.points.size()>14 || a.points.find_first_not_of("0123456789.")!=std::string::npos) a.points="-";
    if (player) {
        auto display=field(v["display_name"]);
        if (printable(display)) {a.detail=a.name; a.name=display;}
        a.national=integer(v["national_rank"]);
        a.wins=integer(v["wins"]);
        a.best=integer(v["best"]);
        a.country=lower(field(v["representation"]));
        if (a.country.empty()) a.country=lower(field(v["representation"]["code"]));
    } else {
        a.detail=field(v["creator"]);
        a.difficulty=field(v["difficulty"]);
    }
    if(!printable(a.name) && !a.name.empty()) a.name=(player?"Player ":"Level ")+std::to_string(a.id);
    if(!printable(a.detail)) a.detail.clear();
    if(!printable(a.country) || a.country.size()>10) a.country.clear();
    return a;
}
inline std::string normalized(std::string q) {
    auto start=q.find_first_not_of(" ");
    if(start==std::string::npos)return {};
    return lower(q.substr(start,q.find_last_not_of(" ")-start+1));
}
inline bool filter(Row const& r,int tab,std::string const& q) {
    if (tab==0 && r.rank>20) return false;
    if (tab==1 && (r.rank<21 || r.rank>100)) return false;
    if (tab==2 && r.rank<=100) return false;
    auto term=normalized(q);
    if(term.empty()) return true;
    if(term[0]=='#') return term.substr(1)==std::to_string(r.rank);
    return lower(r.name+" "+r.detail+" "+std::to_string(r.id)+" "+r.country+" "+r.difficulty).find(term)!=std::string::npos;
}
inline std::vector<int> history(std::string const& html) {
    std::vector<int> ids;
    auto pos=html.find("Completion history");
    if(pos==std::string::npos)return ids;
    auto end=std::min(html.find("</main>",pos),html.find("<h2",pos));
    std::set<int> seen;
    constexpr std::string_view marker="href=\"/levels/";
    while ((pos=html.find(marker,pos))!=std::string::npos && pos<end) {
        pos+=marker.size();
        int id=0;
        auto n=std::from_chars(html.data()+pos,html.data()+html.size(),id);
        if(n.ec==std::errc{} && n.ptr<html.data()+html.size() && *n.ptr=='"' && id>0 && seen.insert(id).second)
            ids.push_back(id);
    }
    return ids;
}
enum class Order { Rank, Name, Wins, Best };
inline void sortRows(std::vector<Row>& rows,Order mode) {
    std::stable_sort(rows.begin(),rows.end(),[mode](Row const& a,Row const& b){
        if(mode==Order::Wins && a.wins!=b.wins)return a.wins>b.wins;
        if(mode==Order::Best && a.best!=b.best)return a.best && (!b.best || a.best<b.best);
        if(mode==Order::Name && lower(a.name)!=lower(b.name))return lower(a.name)<lower(b.name);
        return a.rank<b.rank;
    });
}
// Build each snapshot off-screen. Never publish half of a failed request.
struct Snapshot {
    std::vector<Row> rows;
    std::set<int> seen;
    enum class Step { Failed, More, Complete };
    Step append(matjson::Value const& obj,int number,bool players) {
        if(!obj.isObject() || !obj["items"].isArray() || integer(obj["page"])!=number)return Step::Failed;
        auto const& items=obj["items"].asArray().unwrap();
        auto limit=integer(obj["limit"]);
        if(!limit || items.size()>static_cast<size_t>(limit)) return Step::Failed;
        for(auto const& v:items) {
            if(!v.isObject())return Step::Failed;
            if(v["archived"].asBool().unwrapOr(false) || v["banned"].asBool().unwrapOr(false))continue;
            auto row=parseRow(v,players);
            if(!row.rank)continue;
            if(!row.id || row.name.empty() || !seen.insert(row.id).second)return Step::Failed;
            rows.push_back(std::move(row));
        }
        if(items.size()==static_cast<size_t>(limit))return number<200?Step::More:Step::Failed;
        sortRows(rows,Order::Rank);
        return Step::Complete;
    }
};
inline int flagIndex(std::string code) {
    static const char* codes[]={
"ad","ae","af","afu","ag","ai","al","am","ao","aq","ar","arab","as","asean","at","au","aw","ax","az","ba","bb","bd","be","bf","bg","bh","bi","bj","bl","bm","bn","bo","bq-bo","bq-se","bq","br","bs","bt","bv","bw","by","bz","ca","cc","cd","cefta","cf","cg","ch","ci","ck","cl","cm","cn","co","cp","cr","cu","cv","cw","cx","cy","cz","de","dg","dj","dk","dm","do","dz","eac","ec","ee","eg","eh","er","es-ct","es-ga","es-pv","es","et","eu","fi","fj","fk","fm","fo","fr","ga","gb-eng","gb-nir","gb-sct","gb-wls","gb","gd","ge","gf","gg","gh","gi","gl","gm","gn","gp","gq","gr","gs","gt","gu","gw","gy","hk","hm","hn","hr","ht","hu","ic","id","ie","il","im","in","io","iq-kr","iq","ir","is","it","je","jm","jo","jp","ke","kg","kh","ki","km","kn","kp","kr","kw","ky","kz","la","lb","lc","li","lk","lr","ls","lt","lu","lv","ly","ma","mc","md","me","mf","mg","mh","mk","ml","mm","mn","mo","mp","mq","mr","ms","mt","mu","mv","mw","mx","my","mz","na","nato","nc","ne","nf","ng","ni","nl","no","np","nr","nu","nz","om","pa","pc","pe","pf","pg","ph","pk","pl","pm","pn","pr","ps","pt-20","pt-30","pt","pw","py","qa","re","ro","rs","ru","rw","sa","sb","sc","sd","se","sg","sh-ac","sh-hl","sh-ta","sh","si","sj","sk","sl","sm","sn","so","sr","ss","st","sv","sx","sy","sz","tc","td","tf","tg","th","tj","tk","tl","tm","tn","to","tr","tt","tv","tw","tz","ua","ug","um","un","us","uy","uz","va","vc","ve","vg","vi","vn","vu","wf","ws","xk","xx","ye","yt","za","zm","zw",    };
    if(code=="uk")code="gb";
    if(code=="eng")code="gb-eng";
    if(code=="sct")code="gb-sct";
    if(code=="wls")code="gb-wls";
    for(int i=0;i<int(sizeof(codes)/sizeof(*codes));++i)if(code==codes[i])return i;
    return -1;
}
}
