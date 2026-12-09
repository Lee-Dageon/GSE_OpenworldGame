#pragma once
#include "GameState.h"
#include <algorithm>

namespace WeaponMastery
{
inline const char *Id(int style) { return style==1 ? "mastery_spear" : style==2 ? "mastery_bow" : "mastery_sword"; }
inline const wchar_t *Name(int style) { return style==1 ? L"창" : style==2 ? L"활" : L"검"; }
inline const RegionObjectProgress *Find(const GameState &s,const std::string &id)
{
    const auto p=s.regionProgress.find("village_adventures");
    if (p==s.regionProgress.end()) return nullptr;
    const auto r=p->second.objects.find(id);
    return r==p->second.objects.end() ? nullptr : &r->second;
}
inline int Hits(const GameState &s,int style)
{ const auto *r=Find(s,Id(style)); return r ? std::max(0,r->health) : 0; }
inline int Level(const GameState &s,int style) { return std::min(3,Hits(s,style)/8); }
inline int Selected(const GameState &s)
{
    const auto p=s.regionProgress.find("village_adventures");
    if (p==s.regionProgress.end()) return -1;
    for (int i=0;i<3;++i) if (p->second.stepId==Id(i)) return i;
    return -1;
}
inline std::wstring Choose(GameState &s,int style)
{
    if (style<0 || style>2 || Level(s,style)==0) return L"해당 무기로 적에게 실제 타격 8회를 쌓으면 특성을 선택할 수 있습니다.";
    s.regionProgress["village_adventures"].stepId=Id(style);
    return std::wstring(Name(style))+L" 특성 선택 · 검: 연속 명중, 창: 기술 강화, 활: 정지 사격과 기술 대기 단축";
}
inline void OnHit(GameState &s,int damage)
{
    if (damage<=0) return;
    const int before=Level(s,s.weaponStyle);
    auto &r=s.regionProgress["village_adventures"].objects[Id(s.weaponStyle)];
    r.health=std::min(1000000,std::max(0,r.health)+1);
    if (Level(s,s.weaponStyle)>before)
    {
        s.message=std::wstring(Name(s.weaponStyle))+L" 숙련도 상승! N 모험 수첩의 성장 페이지에서 특성을 선택하세요.";
        s.messageTime=6;
    }
}
inline int Bonus(const GameState &s,bool skill)
{
    if (Selected(s)!=s.weaponStyle) return 0;
    const int level=Level(s,s.weaponStyle);
    if (s.weaponStyle==0) return s.combo>=2 && s.comboTime>0 ? level : 0;
    if (s.weaponStyle==1) return skill ? level*2 : 0;
    return !s.moving ? level : 0;
}
inline float SkillCooldown(const GameState &s)
{
    const float base=s.equippedWeapon==0 ? 4.0f : 8.0f;
    return s.weaponStyle==2 && Selected(s)==2 && Level(s,2)>0 ? std::min(base,6.0f) : base;
}
}
