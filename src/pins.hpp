#pragma once
#include <Geode/Geode.hpp>
#include <set>
#include <sstream>
namespace gdcc {
inline auto& pins() {
    static std::set<int> ids=[] {
        std::set<int> out;
        std::istringstream source(geode::Mod::get()->getSavedValue<std::string>("pinned-level-ids"));
        int id;
        while(source>>id) if(id>0)out.insert(id);
        return out;
    }();
    return ids;
}
inline bool pinned(int id) { return pins().count(id)!=0; }
inline void togglePin(int id) {
    if(id<=0)return;
    if(!pins().erase(id))pins().insert(id);
    std::string saved;
    for(auto value:pins())saved+=std::to_string(value)+" ";
    geode::Mod::get()->setSavedValue<std::string>("pinned-level-ids",saved);
}
}
