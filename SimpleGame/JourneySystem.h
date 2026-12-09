#pragma once
#include "LivingWorld.h"

namespace JourneySystem
{
struct Site { std::string id; Vec2 position,end; int kind; std::wstring destination; };
inline std::vector<float> Fractions(const std::string &id,int count)
{
    std::uint32_t seed=2166136261u;
    for (const unsigned char c:id) { seed^=c; seed*=16777619u; }
    std::vector<float> result;
    for (int i=0;i<count;++i)
    {
        seed=seed*1664525u+1013904223u;
        const float jitter=(static_cast<float>(seed>>8)/16777215.0f-.5f)*.3f;
        result.push_back((i+.5f+jitter)/count);
    }
    return result;
}
inline bool Safe(const GameState &s,Vec2 p)
{
    return !((p.x>=790 && p.z>=620 || p.x>=940) && s.endingChoice==0) &&
        WorldLayout::CanMove(s.world,p,p,.22f);
}
inline bool Place(const WorldState &world,Vec2 &p)
{
    const Vec2 origin=p;
    for (int ring=0;ring<=12;++ring) for (int i=0;i<16;++i)
    {
        const float a=i*.392699082f;
        p={origin.x+ring*std::cos(a),origin.z+ring*std::sin(a)};
        if (WorldLayout::CanMove(world,p,p,.22f)) return true;
    }
    return false;
}
inline const std::vector<Site> &Sites()
{
    static const std::vector<Site> sites=[] {
        std::vector<Site> result; const auto &content=GameContent::Get();
        Vec2 from=content.map.world.elder;
        for (const auto &step:content.story.steps)
        {
            const std::string routeId=step.id=="border_hunt" ? "border_hunt_equipped" : step.id;
            const Vec2 to=step.position;
            const float length=std::hypot(to.x-from.x,to.z-from.z);
            if (length>=70)
            {
                const int count=std::max(2,static_cast<int>(std::ceil(length/55)));
                const auto fractions=Fractions(step.id,count);
                for (int i=0;i<count;++i)
                {
                    const float t=fractions[i];
                    Vec2 p={from.x+(to.x-from.x)*t,from.z+(to.z-from.z)*t};
                    if (!Place(content.map.world,p)) continue;
                    const int kind=i==0 ? 0 : 1+(i-1)%4;
                    Vec2 end={from.x+(to.x-from.x)*std::min(.95f,t+.18f),from.z+(to.z-from.z)*std::min(.95f,t+.18f)};
                    if (!Place(content.map.world,end)) continue;
                    result.push_back({routeId+"_road_"+std::to_string(i),p,end,kind,step.objective});
                    if (kind==3)
                    {
                        Vec2 traveler={p.x-7,p.z-5};
                        if (Place(content.map.world,traveler)) result.push_back({routeId+"_traveler_"+std::to_string(i),traveler,p,6,step.objective});
                    }
                    if (kind==0)
                    {
                        Vec2 treasure={p.x+7,p.z+5};
                        if (Place(content.map.world,treasure)) result.push_back({routeId+"_cache_"+std::to_string(i),treasure,p,1,step.objective});
                    }
                }
                Vec2 camp={from.x+(to.x-from.x)*.9f,from.z+(to.z-from.z)*.9f};
                if (Place(content.map.world,camp)) result.push_back({routeId+"_camp",camp,to,5,step.objective});
            }
            from=to;
        }
        return result;
    }();
    return sites;
}
inline RegionObjectProgress &Record(GameState &s,const std::string &id)
{ return s.regionProgress["journey_routes"].objects[id]; }
inline const RegionObjectProgress *Find(const GameState &s,const std::string &id)
{
    const auto p=s.regionProgress.find("journey_routes"); if (p==s.regionProgress.end()) return nullptr;
    const auto o=p->second.objects.find(id); return o==p->second.objects.end() ? nullptr : &o->second;
}
inline bool Done(const GameState &s,const std::string &id)
{ const auto *o=Find(s,id); return o && o->collected; }
inline void BeginFight(GameState &s,const Site &site)
{
    auto &record=Record(s,site.id); if (record.rewarded) return;
    record.rewarded=true;
    for (int i=0;i<(site.kind==2 ? 1 : 2);++i)
    {
        auto &o=Record(s,site.id+"_enemy_"+std::to_string(i));
        o.position={site.position.x+2+i*2.0f,site.position.z+2};
        Place(s.world,o.position); o.health=i==0 ? 12 : 24; o.timer=1;
    }
}
inline const Site *TravelCamp(const GameState &s)
{
    const bool village=InventoryActions::AtStorage(s);
    const Vec2 goal=village ? StorySystem::Target(s) : s.player;
    const Site *best=nullptr; float nearest=village ? 1e9f : 2.3f;
    for (const auto &site:Sites()) if (site.kind==5 && Done(s,site.id) && Safe(s,site.position))
    {
        const float d=std::hypot(goal.x-site.position.x,goal.z-site.position.z);
        if (d<nearest && (village || WorldLayout::ClearLine(s.player,site.position))) { nearest=d; best=&site; }
    }
    return best;
}
inline const wchar_t *Travel(GameState &s)
{
    const auto *camp=TravelCamp(s);
    if (!camp) return L"빠른 이동: 야영지에서 E로 먼저 등록한 뒤 V · 마을과 등록 야영지 사이에서 이용하세요.";
    const bool village=InventoryActions::AtStorage(s);
    const Vec2 target=village ? camp->position : s.world.elder;
    if (!Safe(s,target)) return L"이동할 곳이 막혀 있습니다. 현재 위치를 유지합니다.";
    s.player=target; s.moving=false;
    return village ? L"목표 근처의 등록 야영지로 이동했습니다. H 말 호출 · 야영지에서 V 마을 귀환" :
        L"마을로 귀환했습니다. E 의뢰·보고 · V 목표 근처 등록 야영지로 이동";
}
inline const wchar_t *Interact(GameState &s)
{
    const Site *nearest=nullptr; float nearestDistance=2.3f;
    for (const auto &site:Sites())
    {
        const float distance=std::hypot(s.player.x-site.position.x,s.player.z-site.position.z);
        if (distance<nearestDistance && Safe(s,site.position) && WorldLayout::ClearLine(s.player,site.position))
        { nearest=&site; nearestDistance=distance; }
    }
    for (const auto &site:Sites())
    {
        if (&site!=nearest) continue;
        AdventureHistory::Discover(s,site.id,site.position);
        auto &o=Record(s,site.id);
        if (site.kind==0) { o.collected=true; return L"작은 발자국과 끌린 자국 · 반짝이는 수레가 샛길에 보입니다. E로 보물을 조사하세요."; }
        if (site.kind==4) { o.collected=true; s.message=L"거대한 발톱과 고대 신호가 다음 목적지를 가리킵니다: "+site.destination; return s.message.c_str(); }
        if (site.kind==5)
        {
            if (!o.collected) { o.collected=true; s.health=std::min(s.maxHealth,s.health+20); }
            return L"야영지 등록 · V 마을 귀환 / 장로 옆 V 목표 근처 야영지로 이동 · H 말 호출";
        }
        if (site.kind==2 || site.kind==3)
        {
            if (site.kind==2 && s.sprint) return L"안전한 길을 선택했습니다. 표적 방향으로 기존 길을 계속 따라가세요.";
            BeginFight(s,site);
            bool alive=false;
            for (int i=0;i<(site.kind==2 ? 1 : 2);++i) alive=alive || Record(s,site.id+"_enemy_"+std::to_string(i)).health>0;
            if (alive) return site.kind==2 ? L"지름길 경비 짐승을 처치하면 통로 개방 · Shift+E 안전길 선택" : L"포식자가 먹잇감을 쫓습니다. 개입해서 사냥하거나 피해서 지나가세요.";
            if (site.kind==2)
            {
                if (!Safe(s,site.end)) return L"통로 반대편이 막혀 있습니다.";
                o.collected=true; s.player=site.end; return L"위험한 지름길을 확보해 길 건너편으로 이동했습니다.";
            }
        }
        if (o.collected) return L"이미 탐색한 길목입니다. 다음 목적지로 계속 이동하세요.";
        if (site.kind==1)
        {
            if (!s.inventory.Add(ItemId::IronOre,2)) return L"가방의 철광석 공간을 확보하세요. 보물은 남아 있습니다.";
        }
        if (site.kind==3) { if (!s.inventory.Add(ItemId::RawMeat,2)) return L"가방 공간을 비우면 사냥 재료를 수집할 수 있습니다."; }
        // Helping a traveler never requires a follow-up trip to town.
        if (site.kind==6)
        {
            if (s.inventory.Count(ItemId::Herb)<1) return L"여행자에게 약초 1개를 건네면 즉시 도움 보상을 받습니다.";
            s.inventory.Remove(ItemId::Herb);
        }
        o.collected=true; s.coins+=15; QuestSystem::AddExperience(s,8);
        return L"길목 발견 보상 · 주화 15와 경험치 8, 다음 제작에 쓸 재료를 챙겼습니다.";
    }
    return nullptr;
}
inline void Update(GameState &s,float dt)
{
    for (const auto &site:Sites())
    {
        if (!Safe(s,site.position) || std::hypot(s.player.x-site.position.x,s.player.z-site.position.z)>22) continue;
        if (site.kind==3) BeginFight(s,site);
        if (site.kind!=2 && site.kind!=3) continue;
        for (int i=0;i<(site.kind==2 ? 1 : 2);++i)
        {
            auto *existing=Find(s,site.id+"_enemy_"+std::to_string(i)); if (!existing || existing->health<=0) continue;
            auto &o=Record(s,site.id+"_enemy_"+std::to_string(i));
            if (site.kind==3 && i==0)
            {
                const auto &hunter=Record(s,site.id+"_enemy_1");
                if (hunter.health>0 && std::hypot(o.position.x-site.position.x,o.position.z-site.position.z)<12)
                {
                    const float dx=o.position.x-hunter.position.x,dz=o.position.z-hunter.position.z;
                    const float length=std::max(.001f,std::hypot(dx,dz));
                    const Vec2 flee={o.position.x+dx/length*2,o.position.z+dz/length*2};
                    LivingWorld::Approach(s.world,o.position,flee,dt*1.6f); continue;
                }
            }
            auto definition=GameContent::Get().monsters.at("forest_boar"); definition.speed=site.kind==3 ? 2 : 1.5f;
            auto monster=MonsterSystem::Create(definition,o.position); monster.health=o.health; monster.attackCooldown=o.timer;
            MonsterSystem::UpdateTimers(monster,dt);
            auto *prey=site.kind==3 && i==1 ? &Record(s,site.id+"_enemy_0") : nullptr;
            float health=prey && prey->health>0 ? static_cast<float>(prey->health) : s.health;
            const Vec2 target=prey && prey->health>0 ? prey->position : s.player;
            MonsterSystem::UpdateWorldCombat(monster,s.world,target,prey && prey->health>0 ? 0 : s.dodge,dt,health,s.defense);
            if (prey && prey->health>0) prey->health=std::max(0,static_cast<int>(health)); else
            {
                if (health<s.health) { s.playerHitTime=.3f; s.playerSlowTime=.5f; }
                s.health=health;
            }
            o.position=monster.position; o.timer=monster.attackCooldown; o.health=monster.health;
        }
    }
}
inline bool Attack(GameState &s,float range,int power,Vec2 &where,int &damage)
{
    RegionObjectProgress *target=nullptr; float nearest=range;
    for (const auto &site:Sites()) if (site.kind==2 || site.kind==3)
        for (int i=0;i<(site.kind==2 ? 1 : 2);++i)
        {
            const std::string id=site.id+"_enemy_"+std::to_string(i); const auto *o=Find(s,id);
            if (!o || o->health<=0) continue;
            const float d=std::hypot(s.player.x-o->position.x,s.player.z-o->position.z);
            if (d<nearest && WorldLayout::ClearLine(s.player,o->position)) { nearest=d; target=&Record(s,id); }
        }
    if (!target) return false;
    damage=std::min(target->health,power); target->health-=damage; where=target->position;
    if (target->health==0) AdventureHistory::Hunt(s,"journey_wildlife",where);
    return true;
}
inline const wchar_t *Hint(const GameState &s)
{
    if (TravelCamp(s)) return InventoryActions::AtStorage(s) ? L"E 의뢰·보고 · V 목표 근처 등록 야영지로 이동" :
        L"E 야영지 확인 · V 마을 귀환";
    for (const auto &site:Sites()) if (Safe(s,site.position) && std::hypot(s.player.x-site.position.x,s.player.z-site.position.z)<5)
        return site.kind==5 ? L"E 야영지 등록 · 등록 후 V 마을 귀환 · H 말 호출" :
            L"E 길목 조사/보상 · Shift+E 안전길 선택 · V 등록 야영지 이동";
    return nullptr;
}
}
