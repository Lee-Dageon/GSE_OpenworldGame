#pragma once
#include "NpcSystem.h"
#include "Navigation.h"
#include "HarvestSystem.h"
#include "WildlifeSystem.h"
#include "LootTable.h"
#include "NaturalDisasterState.h"

namespace NpcActivities
{
constexpr float WorkRadius=100.0f;
inline int Preference(const NpcState &n)
{
    const int role=NpcSystem::Role(n);
    return role==1 || role==5 ? 0 : role==4 || role==7 ? 2 : 1;
}
inline const wchar_t *PreferenceName(const NpcState &n)
{
    if (NpcSystem::Role(n)==0) return L"마을 관리";
    return Preference(n)==0 ? L"채굴 중심" : Preference(n)==2 ? L"사냥 중심" : L"채집 중심";
}
inline const char *Status(const NpcState &n)
{
    if (n.health<=0) return "incapacitated";
    if (n.work.evacuating) return n.work.activity==NpcActivity::Sheltered ? "sheltered" : "evacuating";
    if (n.work.talking) return "talking";
    switch (n.work.activity)
    {
    case NpcActivity::ToResource: return "to_resource";
    case NpcActivity::Mining: return "mining";
    case NpcActivity::Gathering: return "gathering";
    case NpcActivity::ToAnimal: return "to_animal";
    case NpcActivity::Hunting: return "hunting";
    case NpcActivity::Looting: return "looting";
    case NpcActivity::Returning: return "returning";
    case NpcActivity::Resting: return "resting";
    default: return n.moving ? "walking" : "idle";
    }
}
inline void Record(GameState &s,NpcState &n,const std::wstring &message)
{
    n.work.lastResult=message;
    if (s.npcActivityEvents.size()>=64) s.npcActivityEvents.erase(s.npcActivityEvents.begin());
    s.npcActivityEvents.push_back({++s.npcActivitySequence,s.time,n.identity,message});
}
inline bool CanCarry(const Inventory &inventory,const LootTable::Drops &drops)
{
    Inventory copy=inventory;
    return LootTable::Grant(copy,drops);
}
inline void Trade(GameState &s,NpcState &n)
{
    int sold=0,earned=0;
    for (size_t i=0;i<n.work.inventory.stacks.size();++i)
    {
        auto &amount=n.work.inventory.stacks[i];
        if (amount<12) continue;
        const int price=i>=static_cast<size_t>(ItemId::CopperOre) && i<=static_cast<size_t>(ItemId::RockSalt) ? 3 : 1;
        const int count=std::min(amount-6,(1000000-n.work.coins)/price);
        amount-=count; n.work.coins+=count*price; sold+=count; earned+=count*price;
    }
    if (sold>0) Record(s,n,L"거점 교역 · 재료 "+std::to_wstring(sold)+L"개 판매 · 주화 "+std::to_wstring(earned)+L" 획득");
}
inline void ReturnHome(GameState &s,NpcState &n,size_t index)
{
    auto &w=n.work;
    if (w.task==2 && w.target>=0 && static_cast<size_t>(w.target)<s.animals.size())
    {
        auto &animal=s.animals[w.target];
        if (animal.npcHunter==static_cast<int>(index) && animal.health>0) animal.npcHunter=-1;
    }
    w.target=-1; w.remaining=w.stalled=0; w.route={};
    w.activity=NpcActivity::Returning; n.target=n.position;
}
inline bool Reserved(const GameState &s,int task,int target,size_t self)
{
    if (s.lootTime>0 && (task==2 ? s.lootAnimal==target : s.lootNode==target)) return true;
    for (size_t i=0;i<s.npcs.size();++i)
        if (i!=self && s.npcs[i].health>0 && s.npcs[i].work.target==target && s.npcs[i].work.task==task) return true;
    return false;
}
inline bool Choose(GameState &s,NpcState &n,size_t index)
{
    auto &w=n.work;
    for (int attempt=0;attempt<3;++attempt)
    {
        const int task=(Preference(n)+attempt)%3;
        int best=-1; float distance=WorkRadius*3;
        const size_t count=task==2 ? s.animals.size() : s.gatherNodes.size();
        for (size_t i=0;i<count;++i)
        {
            if (w.unreachable.count({task,static_cast<int>(i)}) || Reserved(s,task,static_cast<int>(i),index)) continue;
            Vec2 p;
            if (task==2)
            {
                const auto &a=s.animals[i];
                if (a.collected || (a.npcHunter>=0 && a.npcHunter!=static_cast<int>(index)) ||
                    (a.npcHunter<0 && a.health!=WildlifeSystem::Health(a.column)) ||
                    !CanCarry(w.inventory,LootTable::Animal(a.column))) continue;
                p=a.position;
            }
            else
            {
                const auto &node=s.gatherNodes[i];
                const auto item=HarvestSystem::Item(node);
                const int amount=HarvestSystem::IsOre(node.kind) ? 3 : 2;
                if (node.regrowTime>0 || HarvestSystem::IsOre(node.kind)!=(task==0) ||
                    w.inventory.Count(item)>Inventory::MaxStack-amount) continue;
                p=node.position;
            }
            if (NaturalDisasters::Unsafe(s,p) || Navigation::Distance(n.home,p)>WorkRadius) continue;
            const float score=Navigation::Distance(n.position,p)+static_cast<float>((i+index*7)%11)*.3f;
            if (score<distance) { best=static_cast<int>(i); distance=score; }
        }
        if (best<0) continue;
        w.task=task; w.target=best; w.route={}; w.stalled=w.remaining=0;
        n.target=n.position;
        w.activity=task==2 ? NpcActivity::ToAnimal : NpcActivity::ToResource;
        if (task==2) s.animals[best].npcHunter=static_cast<int>(index);
        return true;
    }
    w.activity=NpcActivity::Resting; w.remaining=8;
    w.unreachable.clear();
    return false;
}
inline bool Travel(GameState &s,NpcState &n,Vec2 destination,float dt)
{
    float distance=Navigation::Distance(n.position,destination);
    if (distance<=1.5f && WorldLayout::ClearLine(n.position,destination))
    {
        n.work.stalled=0;
        if (distance>.001f) n.facing={(destination.x-n.position.x)/distance,(destination.z-n.position.z)/distance};
        return true;
    }
    const Vec2 original=destination;
    destination=NaturalDisasters::TravelTarget(s,n.position,destination);
    distance=Navigation::Distance(n.position,destination);
    if (distance<.01f) { n.moving=false; n.work.stalled=0; return false; }
    if (Navigation::Distance(original,destination)>.01f) { n.target=destination; }
    else if (distance<=18) n.target=destination;
    else if (Navigation::Distance(n.position,n.target)<.5f)
    {
        // Bounded local navigation is advanced in waypoints for distant work sites.
        for (float angle : {0.0f,.6f,-.6f,1.0f,-1.0f})
        {
            const float dx=(destination.x-n.position.x)/distance,dz=(destination.z-n.position.z)/distance;
            const Vec2 point={n.position.x+16*(dx*std::cos(angle)-dz*std::sin(angle)),
                              n.position.z+16*(dx*std::sin(angle)+dz*std::cos(angle))};
            if (WorldLayout::CanMove(s.world,point,point,.12f)) { n.target=point; break; }
        }
    }
    const Vec2 before=n.position;
    const float speed=n.work.task==2 && n.work.target>=0 ? 4.4f : 2.4f;
    n.moving=Navigation::Move(s.world,n.position,n.target,dt*speed*NaturalDisasters::MovementFactor(s,n.position),dt,n.work.route);
    if (!NaturalDisasters::Unsafe(s,before) && NaturalDisasters::CrossesDanger(s,before,n.position))
    { n.position=before; n.target=before; n.work.route={}; n.moving=false; }
    if (n.moving)
    {
        const float moved=Navigation::Distance(before,n.position);
        if (moved>.0001f) n.facing={(n.position.x-before.x)/moved,(n.position.z-before.z)/moved};
        n.phase+=dt*8; n.work.stalled=0;
    }
    else n.work.stalled+=dt;
    return false;
}
inline void UpdateOne(GameState &s,size_t index,float dt)
{
    auto &n=s.npcs[index]; auto &w=n.work;
    if (w.expedition || w.evacuating) return;
    n.moving=false; w.talking=false; w.cooldown=std::max(0.0f,w.cooldown-dt);
    if (n.wanderSeed==0)
    {
        const auto &definitions=GameContent::Get().map.npcs;
        n.home=index<definitions.size() ? definitions[index].initial.position : n.position;
        n.target=n.position; n.wanderSeed=static_cast<std::uint32_t>(index+1)*747796405u;
        w.cooldown=1+static_cast<float>(index%7);
    }
    if (n.health<=0) { ReturnHome(s,n,index); w.activity=NpcActivity::Incapacitated; return; }
    if (NpcSystem::Role(n)==0) { w.activity=NpcActivity::Idle; return; }
    w.conversationTime=std::max(0.0f,w.conversationTime-dt);
    if (Navigation::Distance(n.position,s.player)>=GameConstants::Npc::InteractRange) w.conversationTime=0;
    if (w.conversationTime>0)
    {
        w.talking=true;
        const float distance=Navigation::Distance(n.position,s.player);
        if (distance>.001f) n.facing={(s.player.x-n.position.x)/distance,(s.player.z-n.position.z)/distance};
        return;
    }
    if (n.health<40 && w.activity!=NpcActivity::Resting && w.activity!=NpcActivity::Returning) ReturnHome(s,n,index);
    if (w.activity==NpcActivity::Returning)
    {
        if (w.cooldown>0) return;
        if (Travel(s,n,n.home,dt))
        { Trade(s,n); w.activity=NpcActivity::Resting; w.remaining=10+static_cast<float>(index%5); }
        else if (w.stalled>8) { w.stalled=0; n.target=n.position; w.route={}; w.cooldown=3; }
        return;
    }
    if (w.activity==NpcActivity::Resting)
    {
        w.remaining=std::max(0.0f,w.remaining-dt);
        if (Navigation::Distance(n.position,n.home)<2) n.health=std::min(100.0f,n.health+dt*2);
        if (w.remaining<=0 && n.health>=40) w.activity=NpcActivity::Idle;
        return;
    }
    if (w.target<0) { if (w.cooldown<=0) Choose(s,n,index); return; }
    if (w.task!=2)
    {
        if (static_cast<size_t>(w.target)>=s.gatherNodes.size()) { ReturnHome(s,n,index); return; }
        auto &node=s.gatherNodes[w.target];
        if (node.regrowTime>0 || (s.lootTime>0 && s.lootNode==w.target)) { ReturnHome(s,n,index); return; }
        if (Travel(s,n,node.position,dt))
        {
            const auto activity=HarvestSystem::IsOre(node.kind) ? NpcActivity::Mining : NpcActivity::Gathering;
            if (w.activity!=activity) { w.activity=activity; w.remaining=activity==NpcActivity::Mining ? 3.0f : 1.5f; }
            w.remaining=std::max(0.0f,w.remaining-dt);
            if (w.remaining<=0)
            {
                const int amount=HarvestSystem::IsOre(node.kind) ? 3 : 2;
                if (w.inventory.Add(HarvestSystem::Item(node),amount))
                {
                    node.regrowTime=HarvestSystem::IsOre(node.kind) ? 180.0f : 90.0f;
                    if (HarvestSystem::IsOre(node.kind)) w.mined=std::min(1000000,w.mined+1);
                    else w.gathered=std::min(1000000,w.gathered+1);
                    Record(s,n,std::wstring(ItemName(HarvestSystem::Item(node)))+L" "+std::to_wstring(amount)+L"개 획득");
                }
                ReturnHome(s,n,index);
            }
        }
        else w.activity=NpcActivity::ToResource;
    }
    else
    {
        if (static_cast<size_t>(w.target)>=s.animals.size()) { ReturnHome(s,n,index); return; }
        auto &animal=s.animals[w.target];
        if (animal.collected || animal.npcHunter!=static_cast<int>(index) ||
            Navigation::Distance(n.home,animal.position)>WorkRadius || (s.lootTime>0 && s.lootAnimal==w.target))
        { ReturnHome(s,n,index); return; }
        if (Travel(s,n,animal.position,dt))
        {
            if (animal.health>0)
            {
                w.activity=NpcActivity::Hunting;
                if (w.cooldown<=0) { WildlifeSystem::Hit(animal,n.position,20,static_cast<int>(index)); w.cooldown=1; }
            }
            else
            {
                if (w.activity!=NpcActivity::Looting) { w.activity=NpcActivity::Looting; w.remaining=1.5f; }
                w.remaining=std::max(0.0f,w.remaining-dt);
                if (w.remaining<=0)
                {
                    const auto drops=LootTable::Animal(animal.column);
                    if (LootTable::Grant(w.inventory,drops))
                    {
                        animal.collected=true; animal.respawnTime=GameConstants::World::AnimalRespawnSeconds;
                        w.hunted=std::min(1000000,w.hunted+1); Record(s,n,L"동물 사냥 · "+LootTable::Summary(drops)+L" 획득");
                    }
                    ReturnHome(s,n,index);
                }
            }
        }
        else w.activity=NpcActivity::ToAnimal;
    }
    if (w.stalled>8)
    {
        w.unreachable.insert({w.task,w.target});
        Record(s,n,L"길이 막혀 다른 작업 대상을 찾습니다.");
        ReturnHome(s,n,index);
    }
}
inline void Update(GameState &s,float dt)
{
    if (!std::isfinite(dt) || dt<=0) return;
    dt=std::min(dt,GameConstants::Timing::MaxDeltaTime);
    for (size_t i=0;i<s.npcs.size();++i) UpdateOne(s,i,dt);
}
}
