#pragma once
#include "GameState.h"
#include "WorldLayout.h"
#include "Navigation.h"

namespace EcologySystem
{
inline void Habitat(GameState &s,FieldMonster &field,size_t index,float dt=0)
{
    const auto &definitions=GameContent::Get().map.encounters;
    if (index>=definitions.size()) return;
    const auto &definition=definitions[index];
    const std::string key="eco_"+definition.id;
    if (key.size()>64) return;
    auto &record=s.regionProgress["journey_routes"].objects[key];
    if (record.collected) field.home=record.position;
    if (record.rewarded)
    {
        record.timer=std::max(0.0f,record.timer-std::max(0.0f,dt));
        if (record.timer>0) return;
        record.rewarded=false;
    }
    if (Navigation::Distance(s.player,field.monster.position)<24) return;
    const Vec2 origin=definition.position;
    const int season=static_cast<int>(s.worldTime/4200)%4;
    // Weather drives migration; seasons change the preferred side of the original habitat.
    const float dx=s.migrationChoice==2 ? 6.0f : season==1 ? 4.0f : season==3 ? -4.0f : 0;
    const float dz=s.weather==3 ? -6.0f : s.weather==2 || s.weather==4 ? 6.0f : 0;
    const Vec2 target={origin.x+dx,origin.z+dz};
    if (WorldLayout::CanMove(s.world,target,target,.22f) && WorldLayout::CanTravel(s.world,origin,target,.12f))
    { field.home=target; record.position=target; record.collected=true; }
}
inline bool Claim(GameState &s,FieldMonster &winner,const FieldMonster &loser)
{
    if (winner.monster.health<=0 || loser.monster.health>0 ||
        !WorldLayout::CanTravel(s.world,winner.monster.position,loser.home,.12f)) return false;
    const auto &definitions=GameContent::Get().map.encounters;
    for (size_t i=0;i<s.fieldMonsters.size() && i<definitions.size();++i)
        if (&s.fieldMonsters[i]==&winner)
        {
            const std::string key="eco_"+definitions[i].id;
            if (key.size()>64) return false;
            auto &record=s.regionProgress["journey_routes"].objects[key];
            record.position=winner.home=loser.home;
            record.collected=record.rewarded=true; record.timer=180;
            return true;
        }
    return false;
}
inline const FieldMonster *Rival(const GameState &s,const FieldMonster &field)
{
    const FieldMonster *nearest=nullptr; float distance=8;
    for (const auto &other:s.fieldMonsters)
    {
        if (&other==&field || other.collected || other.monster.health<=0 ||
            other.monster.definition.id==field.monster.definition.id) continue;
        const float d=Navigation::Distance(field.monster.position,other.monster.position);
        if (d<distance && WorldLayout::ClearLine(field.monster.position,other.monster.position))
        { nearest=&other; distance=d; }
    }
    return nearest;
}
}
