#pragma once
#include "GameState.h"
#include <algorithm>

namespace AdventureHistory
{
inline void Hunt(GameState &s,const std::string &id,Vec2 position)
{
    auto &record=s.regionProgress["hunt_history"].objects[id];
    record.position=position; record.health=std::min(1000000,std::max(0,record.health)+1);
    record.collected=true;
}
inline void Discover(GameState &s,const std::string &id,Vec2 position)
{
    auto &record=s.regionProgress["discoveries"].objects[id];
    record.position=position; record.collected=true;
}
inline int TotalHunts(const GameState &s)
{
    const auto history=s.regionProgress.find("hunt_history");
    if (history==s.regionProgress.end()) return 0;
    int result=0;
    for (const auto &entry:history->second.objects) result+=std::max(0,entry.second.health);
    return result;
}
inline size_t Discoveries(const GameState &s)
{
    const auto history=s.regionProgress.find("discoveries");
    return history==s.regionProgress.end() ? 0 : history->second.objects.size();
}
}
