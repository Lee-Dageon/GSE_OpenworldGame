#pragma once
#include "GameState.h"
#include "BossIntro.h"
#include "WeaponMotion.h"
#include "WeaponMastery.h"
#include <algorithm>

namespace CombatSkills
{
inline float Cooldown(const GameState &s)
{
    const auto p=s.regionProgress.find("journey_routes");
    if (p==s.regionProgress.end()) return 0;
    const auto i=p->second.objects.find("combat_skill");
    return i==p->second.objects.end() ? 0 : i->second.timer;
}
inline const wchar_t *Name(int style)
{
    return style==2 ? L"집중 사격" : style==1 ? L"관통 찌르기" : L"강격";
}
inline bool Ready(const GameState &s)
{
    return s.health>0 && s.prologueTime<0 && !BossIntro::Active(s) && !s.inventoryOpen && !s.journalOpen && !s.adventureOpen &&
        s.lootTime<=0 && s.hitStop<=0 && s.attack<=0 && !s.attackPending && s.dodge<=0 && Cooldown(s)<=0 &&
        (s.weaponStyle!=1 || s.spearCrafted) && (s.weaponStyle!=2 || s.bowCrafted);
}
inline bool Start(GameState &s)
{
    if (!Ready(s)) return false;
    // The original tusk weapon trades raw power for more frequent techniques.
    s.regionProgress["journey_routes"].objects["combat_skill"].timer=WeaponMastery::SkillCooldown(s);
    s.skillAttack=true;
    s.attack=WeaponMotion::Duration(s.weaponStyle);
    s.attackPending=true;
    return true;
}
inline void Update(GameState &s,float dt)
{
    auto p=s.regionProgress.find("journey_routes");
    if (p==s.regionProgress.end()) return;
    auto i=p->second.objects.find("combat_skill");
    if (i!=p->second.objects.end()) i->second.timer=std::max(0.0f,i->second.timer-std::max(0.0f,dt));
}
}
