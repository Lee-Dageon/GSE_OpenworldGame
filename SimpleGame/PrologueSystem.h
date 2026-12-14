#pragma once
#include "InventoryActions.h"
#include <algorithm>
#include <cmath>

namespace PrologueSystem
{
constexpr float RoadEnd=3.5f, ChargeStart=5.5f, ImpactTime=6.0f;
constexpr float TheftTime=8.0f, EscapeStart=8.5f, EscapeEnd=10.75f;
constexpr float RecoverStart=11.25f, RecoverEnd=12.5f;
constexpr float FadeStart=13.0f, CampTime=13.75f, FadeEnd=14.5f, Duration=20.5f;

inline float Progress(float time,float start,float end)
{
    return std::clamp((time-start)/(end-start),0.0f,1.0f);
}
inline float ExitBlend(float time)
{
    const float weight=Progress(time,Duration-.8f,Duration);
    return weight*weight*(3-2*weight);
}
inline float ViewZoom(const GameState &s)
{
    return s.cameraZoom*(.88f+.12f*ExitBlend(s.prologueTime));
}
inline Vec2 Ambush(const GameState &s)
{
    return {s.world.spawn.x-14,s.world.spawn.z-12};
}
inline Vec2 PlayerPosition(const GameState &s,float time)
{
    const Vec2 ambush=Ambush(s);
    if (time>=CampTime) return s.world.spawn;
    const float walk=Progress(time,0,RoadEnd), recoil=Progress(time,ImpactTime,ImpactTime+.25f);
    return {ambush.x-4*(1-walk)-recoil,ambush.z-3*(1-walk)+recoil*.4f};
}
inline Vec2 PredatorPosition(const GameState &s,float time)
{
    const Vec2 p=Ambush(s);
    const float approach=Progress(time,RoadEnd,ChargeStart), charge=Progress(time,ChargeStart,ImpactTime);
    const float escape=Progress(time,EscapeStart,EscapeEnd);
    return {p.x+7-3*approach-4.5f*charge+24*escape,p.z+1-.6f*charge-4*escape};
}
inline Vec2 PredatorFacing(const GameState &s,float time)
{
    const Vec2 position=PredatorPosition(s,time);
    if (time>=TheftTime+.25f) return {24,-4};
    const Vec2 player=PlayerPosition(s,time);
    return {player.x-position.x,player.z-position.z};
}
inline int PredatorDirection(Vec2 aim)
{
    const float x=aim.x-aim.z,y=aim.x+aim.z;
    return std::abs(x)>std::abs(y) ? (x<0 ? 1 : 2) : (y<0 ? 0 : 3);
}
inline bool KnockedDown(float time)
{
    return time>=ImpactTime && time<RecoverEnd;
}
inline int KnockdownFrame(float time)
{
    return time<ImpactTime+.3f ? 0 : time<RecoverStart ? 1 : time<RecoverStart+.5f ? 2 : 3;
}
inline float SubtitleBar(const GameState &s)
{
    const float scale=std::clamp(std::min(s.width/1280.0f,s.height/720.0f),.5f,1.4f);
    return std::max(112.0f,132*scale);
}
inline float Fade(float time)
{
    const float cut=time<CampTime ? Progress(time,FadeStart,CampTime) : 1-Progress(time,CampTime,FadeEnd);
    return std::max(cut,1-Progress(time,0,.65f));
}
inline int Scene(float time)
{
    return time<RoadEnd ? 0 : time<ImpactTime ? 1 : time<EscapeStart ? 2 : time<CampTime ? 3 : 4;
}

inline void Start(GameState &s)
{
    s.hunterBladeCrafted=s.hunterArmorCrafted=true; s.weaponTier=s.armorTier=1;
    InventoryActions::Equip(s,true,1); InventoryActions::Equip(s,false,1);
    s.prologueTime=0; s.prologueLossApplied=false; s.prologueSeen=false;
    s.player=PlayerPosition(s,0); s.facing={.8f,.6f}; s.moving=true; s.sprint=false;
    s.attack=s.dodge=s.playerHitTime=0; s.attackPending=false;
}
inline void LoseEquipment(GameState &s)
{
    if (s.prologueLossApplied) return;
    s.lostWeaponTier=s.hunterBladeCrafted ? s.weaponTier : -1;
    s.lostArmorTier=s.hunterArmorCrafted ? s.armorTier : -1;
    InventoryActions::Equip(s,true,-1); InventoryActions::Equip(s,false,-1);
    s.hunterBladeCrafted=s.hunterArmorCrafted=s.armorRecipeUnlocked=false;
    s.weaponTier=s.armorTier=0; s.prologueLossApplied=true;
}
inline void Finish(GameState &s)
{
    LoseEquipment(s); s.prologueTime=-1; s.prologueSeen=true; s.player=s.world.spawn; s.moving=s.sprint=false;
    s.playerHitTime=s.attack=s.dodge=0; s.attackPending=false;
    const Vec2 toward={s.world.elder.x-s.player.x,s.world.elder.z-s.player.z};
    const float length=std::hypot(toward.x,toward.z);
    if (length>.001f) s.facing={toward.x/length,toward.z/length};
    s.message=L"야영지에 도착했습니다. 미라 장로에게 다가가 E로 대화하세요."; s.messageTime=7;
}
inline void Update(GameState &s,float dt)
{
    if (s.prologueTime<0 || !std::isfinite(dt) || dt<=0) return;
    s.prologueTime=std::min(Duration,s.prologueTime+dt); s.time+=dt;
    const float t=s.prologueTime;
    if (t>=ImpactTime) LoseEquipment(s);
    s.player=PlayerPosition(s,t);
    s.moving=t<RoadEnd;
    s.sprint=false;
    s.facing=t>=RoadEnd && t<EscapeStart ? Vec2{1,0} : Vec2{.83205f,.55470f};
    s.playerHitTime=std::max(0.0f,.35f-(t-ImpactTime));
    if (t<ImpactTime) s.playerHitTime=0;
    if (t>=CampTime)
    {
        const Vec2 toward={s.world.elder.x-s.player.x,s.world.elder.z-s.player.z};
        const float length=std::hypot(toward.x,toward.z);
        if (length>.001f) s.facing={toward.x/length,toward.z/length};
    }
    if (t>=Duration) Finish(s);
}
inline const wchar_t *Recover(GameState &s)
{
    if (!InventoryActions::AtStorage(s) || !s.storyFinished) return L"이야기 완료 후 장로 옆에서 잃은 장비를 회수하세요.";
    if (s.lostWeaponTier<0 && s.lostArmorTier<0) return L"회수할 분실 장비가 없습니다.";
    if (s.lostWeaponTier>=0)
    { s.hunterBladeCrafted=true; s.weaponTier=std::max(s.weaponTier,s.lostWeaponTier); InventoryActions::Equip(s,true,s.weaponTier); }
    if (s.lostArmorTier>=0)
    { s.hunterArmorCrafted=true; s.armorTier=std::max(s.armorTier,s.lostArmorTier); InventoryActions::Equip(s,false,s.armorTier); }
    s.lostWeaponTier=s.lostArmorTier=-1;
    return L"조사대가 빼앗긴 장비를 회수했습니다. 기존 강화 장비도 보존했습니다.";
}
}
