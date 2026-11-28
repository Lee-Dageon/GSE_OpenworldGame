#pragma once
#include "GameState.h"
#include "Navigation.h"
#include "InventoryActions.h"

namespace RepeatRescueSystem
{
// Keep this repeatable contract separate from the two main-story survivors.
inline const RegionObjectProgress *Find(const GameState &s)
{
    const auto p=s.regionProgress.find("journey_routes");
    if (p==s.regionProgress.end()) return nullptr;
    const auto i=p->second.objects.find("repeat_rescue");
    return i==p->second.objects.end() ? nullptr : &i->second;
}
inline bool Active(const GameState &s)
{
    const auto *r=Find(s);
    return r && (r->health==1 || r->health==2);
}
inline void Accept(GameState &s)
{
    if (!s.contracts[3].active || s.contracts[3].progress>=1 || Active(s)) return;
    Vec2 point={76,-58};
    if (!WorldLayout::CanMove(s.world,point,point)) return;
    auto &r=s.regionProgress["journey_routes"].objects["repeat_rescue"];
    r={}; r.position=point; r.health=1; s.repeatRescueRoute={};
}
inline bool Threatened(const GameState &s,Vec2 point)
{
    for (const auto &f:s.fieldMonsters)
        if (f.monster.health>0 && !f.collected &&
            ((Navigation::Distance(f.monster.position,point)<8 && WorldLayout::ClearLine(f.monster.position,point)) ||
             (Navigation::Distance(f.monster.position,s.player)<8 && WorldLayout::ClearLine(f.monster.position,s.player)))) return true;
    return false;
}
inline const wchar_t *Interact(GameState &s)
{
    const auto *r=Find(s);
    if (!Active(s) || Navigation::Distance(s.player,r->position)>=2 || !WorldLayout::ClearLine(s.player,r->position)) return nullptr;
    if (r->health==2) return L"길목의 짐승을 경계하며 장로 옆 안전 지점까지 안내해 주세요.";
    s.regionProgress["journey_routes"].objects["repeat_rescue"].health=2;
    return L"조난자가 따라옵니다. 마을 장로에게 호송하세요. 짐승이 가까우면 멈추고, 멀어지면 기다립니다.";
}
inline const wchar_t *Hint(const GameState &s)
{
    const auto *r=Find(s);
    if (!Active(s)) return nullptr;
    return r->health==1 ? L"반복 구조: 남쪽 길목 (76,-58)의 조난자에게 E" :
        Threatened(s,r->position) ? L"구조 동행인이 멈췄습니다. 짐승을 처치하거나 유인하세요." :
        L"반복 구조: 동행인과 함께 장로에게 돌아가세요. 완료 후 J/2 보고";
}
inline void Update(GameState &s,float dt)
{
    const auto *r=Find(s);
    if (!Active(s) || r->health!=2 || dt<=0 || Threatened(s,r->position)) return;
    auto &progress=s.regionProgress["journey_routes"].objects["repeat_rescue"];
    const float distance=Navigation::Distance(s.player,progress.position);
    if (distance>1 && distance<15)
    {
        Navigation::Move(s.world,progress.position,s.player,std::min(dt,1.0f)*3.2f,dt,s.repeatRescueRoute);
    }
    if (Navigation::Distance(progress.position,s.world.elder)<3 && InventoryActions::AtStorage(s))
    {
        progress.health=3; progress.collected=true;
        if (s.contracts[3].active) s.contracts[3].progress=1;
        s.message=L"조난자를 구조했습니다. 장로 옆 J/2로 보고하고 J/1로 다시 수락할 수 있습니다.";
        s.messageTime=7;
    }
}
}
