#include "../src/data.hpp"
#include <iostream>
#include <stdexcept>
using namespace gdcc;
static void check(bool ok) { if(!ok)throw std::runtime_error("GDCC data test failed"); }
int main() {
    auto doc=matjson::parse(R"({"page":1,"limit":2,"items":[{"id":12,"position":2,"points":"42.00","name":"Air","creator":"Rio"},{"id":15,"position":1,"points":365,"name":"Sea"}]})").unwrap();
    Snapshot levels;
    using Step=Snapshot::Step;
    check(levels.append(doc,1,false)==Step::More);
    check(levels.append(matjson::parse(R"({"page":2,"limit":2,"items":[]})").unwrap(),2,false)==Step::Complete);
    check(levels.rows.size()==2 && levels.rows[0].id==15 && levels.rows[0].points=="365");
    auto r=levels.rows[1];
    check(filter(r,6,"#2") && !filter(r,6,"#1") && filter(r,0," rIo ") && filter(r,6,"12"));
    for(int i=1;i<=150;i++) {
        r.rank=i;
        for(int t=0;t<3;t++) check(filter(r,t,"")==(t==(i<=20?0:i<=100?1:2)));
    }
    check(levels.append(doc,1,false)==Step::Failed);
    check(levels.append(doc,3,false)==Step::Failed);
    check(Snapshot{}.append(matjson::parse("{}").unwrap(),1,false)==Step::Failed);
    auto users=matjson::parse(R"({"page":1,"limit":10,"items":[{"id":4,"name":"zulu","rank":1,"representation":{"code":"GB"},"best":4,"wins":1},{"id":2,"name":"ace","display_name":"\u2603","rank":2,"wins":8,"best":2},{"id":1,"name":"skip","rank":3,"banned":true}]})").unwrap();
    Snapshot board;
    check(board.append(users,1,true)==Step::Complete);
    auto& rows=board.rows;
    check(rows.size()==2 && rows[1].name=="ace" && filter(rows[0],3,"gb"));
    for(auto mode:{Order::Name,Order::Best,Order::Wins}) {
        sortRows(rows,mode);check(rows[0].id==2);
        sortRows(rows,Order::Rank);check(rows[0].id==4);
    }
    check(flagIndex("uk")==flagIndex("gb") && flagIndex("")==-1);
    check(history("unavailable").empty());
    auto ids=history("Completion history</h2><a href=\"/levels/27\"><a href=\"/levels/27\"><a href=\"/levels/1x\"></main><a href=\"/levels/9\">");
    check(ids==std::vector<int>{27});
    std::cout<<"GDCC data checks passed\n";
}
