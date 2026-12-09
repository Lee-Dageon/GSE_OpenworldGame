#pragma once
#include "NaturalDisasterState.h"
#include "NpcActivities.h"
#include "QuestSystem.h"

namespace NaturalDisasters
{
inline RegionObjectProgress &Record(GameState &s,const std::string &id)
{ return s.regionProgress["natural_disasters"].objects[id]; }
inline void Add(GameState &s,const std::string &id,int count=1)
{ auto &r=Record(s,id); r.health=std::min(1000000,std::max(0,r.health)+count); }
inline void Notify(GameState &s,const std::wstring &text) { s.message=text; s.messageTime=7; }
inline float Duration(int kind)
{ static const float durations[]={60,75,90,45,120}; return durations[std::clamp(kind,0,4)]; }
inline Vec2 Location(const GameState &s,int kind)
{
    if (kind==Flood) return s.world.lake;
    if (kind==Drought) return s.world.elder;
    if (kind==Wildfire)
    {
        const GatherNodeState *best=nullptr; float nearest=100;
        for (const auto &n:s.gatherNodes) if (n.kind==2 && Distance(n.position,s.player)<nearest)
        { nearest=Distance(n.position,s.player); best=&n; }
        if (best) return best->position;
    }
    return {std::clamp(s.world.elder.x+18,s.world.minimumCoordinate,s.world.maximumCoordinate),
            std::clamp(s.world.elder.z+10,s.world.minimumCoordinate,s.world.maximumCoordinate)};
}
inline bool Start(GameState &s,int kind,Vec2 center)
{
    if (Phase(s)!=Calm || kind<0 || kind>4 || !std::isfinite(center.x) || !std::isfinite(center.z) ||
        center.x<s.world.minimumCoordinate || center.x>s.world.maximumCoordinate ||
        center.z<s.world.minimumCoordinate || center.z>s.world.maximumCoordinate) return false;
    auto &objects=s.regionProgress["natural_disasters"].objects;
    for (auto it=objects.begin();it!=objects.end();)
        if (it->first.rfind("res_",0)==0 || it->first.rfind("injured_",0)==0 || it->first.rfind("evac_",0)==0) it=objects.erase(it); else ++it;
    Record(s,"state")={center,Warning,20,false,false};
    Record(s,"kind").health=kind; Record(s,"shelter").position=s.world.spawn;
    Record(s,"radius").timer=kind==Flood ? 34.0f : kind==Wildfire ? 18.0f : 26.0f;
    for (const char *key:{"aid","repair_reward","player_damage","npc_injured","animal_losses","resource_losses","crop_lost","pulse","impact","flash"}) Record(s,key)={};
    Notify(s,std::wstring(Name(s))+L" 경보! 20초 뒤 위험 구역이 활성화됩니다. 대피처로 이동하거나 N 재난 페이지에서 구호를 준비하세요.");
    return true;
}
inline void Resources(GameState &s,bool villageImpact=true)
{
    const int kind=Kind(s); if (kind==Storm) return;
    for (size_t i=0;i<s.gatherNodes.size();++i)
    {
        auto &node=s.gatherNodes[i];
        if (!Inside(s,node.position) || Sheltered(s,node.position) || node.regrowTime>0 ||
            ((kind==Wildfire || kind==Drought) && HarvestSystem::IsOre(node.kind))) continue;
        node.regrowTime=kind==Earthquake ? 120.0f : 180.0f;
        Record(s,"res_"+std::to_string(i))={node.position,node.kind,node.regrowTime,false,false};
        Add(s,"resource_losses");
    }
    if (villageImpact && (Inside(s,s.world.elder) || kind==Drought))
    {
        auto &damage=Record(s,"damage"); damage.health=std::min(100,std::max(0,damage.health)+(kind==Earthquake ? 25 : 15));
        const float before=s.farmTime; s.farmTime=std::max(0.0f,s.farmTime-(kind==Drought ? 90.0f : 30.0f));
        Record(s,"crop_lost").timer=before-s.farmTime;
    }
}
inline void Hurt(GameState &s,Vec2 center,float radius,float amount)
{
    const float mitigation=Find(s,"aid") && Find(s,"aid")->collected ? .5f : 1.0f;
    if (s.health>1 && s.dodge<=0 && Unsafe(s,s.player) && Distance(s.player,center)<=radius)
    {
        const float before=s.health; s.health=std::max(1.0f,s.health-amount*mitigation);
        Record(s,"player_damage").timer=std::min(1000000.0f,Timer(s,"player_damage")+before-s.health);
        s.playerHitTime=.3f; s.playerSlowTime=.5f;
    }
    for (size_t i=0;i<s.npcs.size();++i)
    {
        auto &n=s.npcs[i];
        if (n.health<=20 || !Unsafe(s,n.position) || Distance(n.position,center)>radius) continue;
        n.health=std::max(20.0f,n.health-amount*mitigation);
        auto &injury=Record(s,"injured_"+std::to_string(i));
        if (!injury.collected)
        {
            injury.collected=true; Add(s,"npc_injured");
            NpcActivities::Record(s,n,std::wstring(Name(s))+L" 피해를 입어 대피합니다.");
        }
    }
    for (auto &animal:s.animals)
    {
        if (animal.health<=0 || animal.collected || !Unsafe(s,animal.position) || Distance(animal.position,center)>radius) continue;
        animal.health=std::max(0,animal.health-static_cast<int>(amount*2)); animal.hitFlash=.25f; animal.fleeTime=6;
        if (animal.health==0) { animal.deathTime=0; animal.npcHunter=-1; Add(s,"animal_losses"); }
    }
}
inline void Evacuate(GameState &s,float dt)
{
    for (size_t i=0;i<s.npcs.size();++i)
    {
        auto &n=s.npcs[i]; auto &w=n.work;
        auto &evac=Record(s,"evac_"+std::to_string(n.identity));
        if (n.health<=0) { w.evacuating=evac.collected=false; continue; }
        if (Threat(s) && evac.collected) w.evacuating=true;
        if (!Threat(s))
        {
            if (w.evacuating) { w.evacuating=false; w.activity=NpcActivity::Returning; w.remaining=w.stalled=0; w.route={}; n.target=n.position; }
            evac.collected=false;
            continue;
        }
        bool targetUnsafe=false;
        if (w.activity==NpcActivity::Returning && Sheltered(s,n.home) && CrossesDanger(s,n.position,n.home)) targetUnsafe=true;
        if (w.target>=0)
        {
            if (w.task==2 && static_cast<size_t>(w.target)<s.animals.size()) targetUnsafe=targetUnsafe || Unsafe(s,s.animals[w.target].position);
            else if (w.task!=2 && static_cast<size_t>(w.target)<s.gatherNodes.size()) targetUnsafe=targetUnsafe || Unsafe(s,s.gatherNodes[w.target].position);
        }
        if (!w.evacuating && !Unsafe(s,n.position) && !targetUnsafe) continue;
        if (!w.evacuating)
        {
            NpcActivities::ReturnHome(s,n,i); w.evacuating=evac.collected=true; w.talking=false; w.conversationTime=0;
            NpcActivities::Record(s,n,std::wstring(Name(s))+L" 경보로 작업을 중단하고 안전 지점으로 대피합니다.");
        }
        n.moving=false;
        if (!Unsafe(s,n.position)) { w.activity=NpcActivity::Sheltered; w.remaining=Timer(s,"state"); continue; }
        const Vec2 base=Shelter(s);
        Vec2 target={base.x+(static_cast<int>(i%3)-1)*1.2f,base.z+(static_cast<int>(i%2)*2-1)*1.2f};
        if (!WorldLayout::CanMove(s.world,target,target,.12f)) target=base;
        const Vec2 center=Center(s);
        const float angle=std::atan2(n.position.z-center.z,n.position.x-center.x);
        const float radius=(Kind(s)==Wildfire ? 32.0f : Radius(s))+3;
        for (float offset:{0.0f,.5f,-.5f,1.0f,-1.0f})
        {
            const Vec2 exit={center.x+std::cos(angle+offset)*radius,center.z+std::sin(angle+offset)*radius};
            if (Distance(n.position,exit)<Distance(n.position,target) && WorldLayout::CanMove(s.world,exit,exit,.12f)) target=exit;
        }
        w.activity=NpcActivity::Evacuating;
        NpcActivities::Travel(s,n,target,dt);
        if (w.stalled>8) { n.target=n.position; w.route={}; w.stalled=0; }
    }
}
inline void Finish(GameState &s)
{
    auto &aid=Record(s,"aid");
    if (aid.collected && !aid.rewarded)
    { aid.rewarded=true; s.coins=std::min(10000000,s.coins+10); QuestSystem::AddExperience(s,8); }
    if (Phase(s)!=Calm) Add(s,"completed");
    auto &state=Record(s,"state"); state.health=Calm; state.timer=600;
    Record(s,"impact").timer=0; Record(s,"track").collected=false;
    Evacuate(s,0);
    Notify(s,L"재해가 지나갔습니다. 남은 마을 피해는 N 재난 페이지에서 복구할 수 있습니다. 구호 보상은 한 번만 지급됩니다.");
}
inline bool AtShelter(const GameState &s)
{ return Sheltered(s,s.player) || Distance(s.player,s.world.elder)<8; }
inline std::wstring Supply(GameState &s)
{
    if (!Threat(s)) return L"재난 경보나 발생 중에 구호 물자를 전달할 수 있습니다.";
    if (!AtShelter(s)) return L"마을이나 표시된 대피처에서 구호 물자를 전달하세요.";
    if (Find(s,"aid") && Find(s,"aid")->collected) return L"이번 재해의 구호 물자는 이미 전달했습니다.";
    Inventory next=s.inventory;
    if (!next.Remove(ItemId::Herb,2) || !next.Remove(ItemId::PlantFiber,3)) return L"구호 물자: 약초 2·식물 섬유 3이 필요합니다. 보유품은 유지됩니다.";
    s.inventory=next; Record(s,"aid").collected=true;
    return L"구호 물자 전달! 이번 재해의 플레이어·주민 피해가 절반으로 줄어듭니다. 종료 시 주화 10·경험치 8을 한 번 받습니다.";
}
inline std::wstring Repair(GameState &s)
{
    if (Threat(s)) return L"재난이 진정된 뒤 피해를 복구할 수 있습니다. 지금은 대피와 구호를 먼저 진행하세요.";
    if (Phase(s)!=Recovery && Value(s,"damage")==0) return L"현재 복구할 재난 피해가 없습니다.";
    if (!AtShelter(s)) return L"마을이나 대피처에서 복구 물자를 전달하세요.";
    Inventory next=s.inventory;
    if (!next.Remove(ItemId::Hardwood,4) || !next.Remove(ItemId::IronOre)) return L"복구 물자: 목재 4·철광석 1이 필요합니다. 보유품은 유지됩니다.";
    s.inventory=next; Record(s,"damage").health=0;
    for (auto &entry:s.regionProgress["natural_disasters"].objects)
    {
        auto &r=entry.second;
        if (entry.first.rfind("res_",0)!=0 || r.collected || r.timer<=0) continue;
        for (auto &node:s.gatherNodes)
            if (node.kind==r.health && Distance(node.position,r.position)<.1f && node.regrowTime>0 && node.regrowTime<=r.timer+.1f)
                node.regrowTime=0;
        r.collected=true;
    }
    auto &reward=Record(s,"repair_reward");
    if (!reward.collected)
    { reward.collected=true; Add(s,"repairs"); s.coins=std::min(10000000,s.coins+25); QuestSystem::AddExperience(s,15); }
    Finish(s);
    return L"마을과 이번 재해의 자원을 복구했습니다! 주화 25·경험치 15 · 같은 재해의 복구 보상은 한 번만 지급됩니다.";
}
inline void Update(GameState &s,float dt)
{
    if (!std::isfinite(dt) || dt<=0) return;
    dt=std::min(dt,GameConstants::Timing::MaxDeltaTime);
    if (!Find(s,"state")) { auto &state=Record(s,"state"); state.health=Calm; state.timer=240; }
    for (auto &entry:s.regionProgress["natural_disasters"].objects)
        if (entry.first.rfind("res_",0)==0 && !entry.second.collected)
        { entry.second.timer=std::max(0.0f,entry.second.timer-dt); if (entry.second.timer<=0) entry.second.collected=true; }
    auto &state=Record(s,"state"); state.timer=std::max(0.0f,state.timer-dt);
    Record(s,"flash").timer=std::max(0.0f,Timer(s,"flash")-dt);
    if (Phase(s)==Calm)
    {
        if (state.timer<=0) { const int kind=Value(s,"completed")%5; Start(s,kind,Location(s,kind)); }
        Evacuate(s,dt); return;
    }
    if (Phase(s)==Warning && state.timer<=0)
    {
        state.health=Active; state.timer=Duration(Kind(s)); Record(s,"pulse").timer=3;
        Resources(s); Notify(s,std::wstring(Name(s))+L" 발생! 위험 표시를 피하고 대피처를 이용하세요. N 재난 페이지에서 구호를 지원할 수 있습니다.");
    }
    else if (Phase(s)==Active && state.timer<=0)
    {
        state.health=Recovery; state.timer=120; Record(s,"impact").timer=0;
        Notify(s,L"재해가 진정됐습니다. NPC가 작업에 복귀합니다. N 재난 페이지에서 복구하면 마을 피해와 자원을 회복합니다.");
    }
    else if (Phase(s)==Recovery && state.timer<=0) { Finish(s); return; }
    if (Phase(s)==Active)
    {
        if (Kind(s)==Wildfire) Record(s,"radius").timer=std::min(32.0f,Radius(s)+dt*.15f);
        const int weather=Weather(s); if (weather>=0) s.weather=weather;
        auto &pulse=Record(s,"pulse"); pulse.timer=std::max(0.0f,pulse.timer-dt);
        auto &impact=Record(s,"impact");
        if (impact.timer>0)
        {
            impact.timer=std::max(0.0f,impact.timer-dt);
            if (impact.timer<=0) { Hurt(s,impact.position,Kind(s)==Earthquake ? Radius(s) : 3.5f,Kind(s)==Earthquake ? 8.0f : 6.0f); Record(s,"flash").timer=.2f; }
        }
        if (pulse.timer<=0)
        {
            if (Kind(s)==Storm || Kind(s)==Earthquake)
            { impact.position=Kind(s)==Earthquake || !Unsafe(s,s.player) ? Center(s) : s.player; impact.timer=1.5f; pulse.timer=8; }
            else
            {
                if (Kind(s)==Wildfire) Resources(s,false);
                Hurt(s,Center(s),Radius(s),Kind(s)==Wildfire ? 3.0f : Kind(s)==Flood ? 2.0f : 1.0f); pulse.timer=3;
            }
        }
    }
    Evacuate(s,dt);
}
inline bool Target(const GameState &s,Vec2 &position,std::wstring &objective)
{
    const bool tracked=Find(s,"track") && Find(s,"track")->collected;
    if (!(Unsafe(s,s.player) || (tracked && (Phase(s)!=Calm || Value(s,"damage")>0)))) return false;
    position=Shelter(s); objective=std::wstring(Name(s))+L" · "+PhaseName(s)+L" · 대피처로 이동 · N 재난"; return true;
}
inline std::wstring Action(GameState &s,int option)
{
    if (option==1) return Supply(s);
    if (option==2) return Repair(s);
    if (option==3) { Record(s,"track").collected=true; return L"대피처를 지도 목표로 표시합니다. 대피처 안에서는 재난 피해를 받지 않습니다."; }
    if (option==4) { Record(s,"track").collected=false; return L"재난 목표 추적을 해제했습니다. 위험 구역 안에서는 대피 안내가 우선됩니다."; }
    return L"1 구호 물자 · 2 피해 복구 · 3 대피처 안내 · 4 추적 해제";
}
inline std::vector<std::wstring> Lines(const GameState &s)
{
    return {std::wstring(Name(s))+L" · "+PhaseName(s)+L" · 남은 시간 "+std::to_wstring(static_cast<int>(Timer(s,"state")))+L"초",
        L"20초 경보 뒤 발생 · 대피처는 재난 피해를 막습니다.",
        L"1  구호 지원: 약초 2 + 식물 섬유 3 · 이번 피해 절반",
        L"2  복구 지원: 목재 4 + 철광석 1 · 발생 종료 후 가능",
        L"3  대피처 목표 표시 · 4  추적 해제",
        L"마을 피해 "+std::to_wstring(Value(s,"damage"))+L" / 100 · 피해 자원 "+std::to_wstring(Value(s,"resource_losses"))+L"곳",
        L"재난 부상 주민 "+std::to_wstring(Value(s,"npc_injured"))+L"명 · 동물 피해 "+std::to_wstring(Value(s,"animal_losses"))+L"마리",
        L"재해 종료 "+std::to_wstring(Value(s,"completed"))+L"회 · 플레이어 복구 "+std::to_wstring(Value(s,"repairs"))+L"회",
        L"마을 피해가 남으면 농장 성장이 느려집니다.",
        L"경보·발생 중 NPC는 대피하고 위험한 자원을 피합니다."};
}
}
