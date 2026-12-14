#pragma once
#include "JourneySystem.h"
#include "NpcActivities.h"
#include "WeaponMastery.h"
#include "NaturalDisasters.h"
#include "Bestiary.h"

// Optional adventures use the existing ID-based v3 progress store.
namespace AdventureLife
{
inline RegionObjectProgress &Record(GameState &s,const std::string &id)
{ return s.regionProgress["village_adventures"].objects[id]; }
inline const RegionObjectProgress *Find(const GameState &s,const std::string &id)
{ return WeaponMastery::Find(s,id); }
inline int Count(const GameState &s,const std::string &id)
{ const auto *r=Find(s,id); return r ? std::max(0,r->health) : 0; }
inline void Add(GameState &s,const std::string &id,int amount=1)
{ auto &r=Record(s,id); r.health=std::min(1000000,std::max(0,r.health)+amount); }
inline void Notify(GameState &s,const std::wstring &message)
{ s.message=message; s.messageTime=7; }
inline bool AtVillage(const GameState &s) { return Navigation::Distance(s.player,s.world.elder)<8; }
inline int Doran(const GameState &s)
{
    for (size_t i=0;i<s.npcs.size();++i) if (s.npcs[i].identity==1) return static_cast<int>(i);
    return -1;
}
inline int Mode(const GameState &s) { return std::clamp(Count(s,"solution"),1,3); }
inline const wchar_t *ModeName(const GameState &s)
{ return Mode(s)==1 ? L"함께 호위" : Mode(s)==2 ? L"위협을 유인" : L"재료로 지원"; }
inline int Ore(const GameState &s)
{
    const auto *target=Find(s,"ore_site"); if (!target) return -1;
    for (size_t i=0;i<s.gatherNodes.size();++i)
        if (s.gatherNodes[i].kind==target->health && Navigation::Distance(s.gatherNodes[i].position,target->position)<.1f)
            return static_cast<int>(i);
    return -1;
}
inline std::wstring ChangeMode(GameState &s)
{
    if (Count(s,"expedition")>0 && Count(s,"expedition")<5) return L"진행 중에는 해결 방식을 바꾸지 않습니다. 다음 원정에서 다른 방법을 선택하세요.";
    Record(s,"solution").health=Mode(s)%3+1;
    return L"원정 해결 방식: "+std::wstring(ModeName(s))+L" · 1번으로 원정을 수락하세요.";
}
inline std::wstring StartExpedition(GameState &s)
{
    if (!AtVillage(s)) return L"원정은 마을 게시판 근처에서 N을 열고 수락하세요.";
    const int index=Doran(s),stage=Count(s,"expedition");
    if (index<0) return L"이 마을에는 원정을 의뢰할 대장장이 도란이 없습니다.";
    if (stage>=1 && stage<=4) return L"도란의 원정이 진행 중입니다. 완료 후 마을에서 보상을 받으세요.";
    auto &e=Record(s,"expedition");
    if (e.timer>0) return L"원정 준비 중입니다. 소문 탐험이나 다른 일을 하며 잠시 기다려 주세요.";
    auto &n=s.npcs[index]; if (n.health<40) return L"도란이 다쳤습니다. 약초로 먼저 치료해 주세요.";
    int nearest=-1; float distance=100;
    const Vec2 home=GameContent::Get().map.npcs[index].initial.position;
    for (size_t i=0;i<s.gatherNodes.size();++i)
    {
        const auto &node=s.gatherNodes[i];
        const float d=Navigation::Distance(home,node.position);
        if (HarvestSystem::IsOre(node.kind) && node.regrowTime<=0 && d<distance &&
            !NpcActivities::Reserved(s,0,static_cast<int>(i),static_cast<size_t>(index)) &&
            n.work.inventory.Count(HarvestSystem::Item(node))<=Inventory::MaxStack-3)
        { distance=d; nearest=static_cast<int>(i); }
    }
    if (nearest<0) return L"사용할 수 있는 가까운 광맥이나 도란의 가방 공간이 없습니다. 다음 재생을 기다려 주세요.";
    const auto &node=s.gatherNodes[nearest];
    if (Mode(s)==3)
    {
        if (s.inventory.Count(HarvestSystem::Item(node))<3)
            return std::wstring(ItemName(HarvestSystem::Item(node)))+L" 3개가 필요합니다. 2번으로 다른 해결 방식을 선택할 수 있습니다.";
        s.inventory.Remove(HarvestSystem::Item(node),3);
        n.work.inventory.Add(HarvestSystem::Item(node),3);
        e.health=4; e.timer=0;
        NpcActivities::Record(s,n,L"플레이어가 제작 재료 3개를 지원했습니다.");
        return L"마을에 제작 재료를 전달했습니다. 3번으로 지원 보상을 받으세요.";
    }
    Vec2 guard={node.position.x+5,node.position.z+3};
    if (!JourneySystem::Place(s.world,guard)) return L"원정지에 안전한 사건 배치를 찾지 못했습니다. 다시 준비해 주세요.";
    NpcActivities::ReturnHome(s,n,static_cast<size_t>(index));
    n.home=home; n.work.expedition=true; n.work.activity=NpcActivity::ToResource;
    n.work.talking=false; n.work.conversationTime=0;
    if (n.wanderSeed==0) n.wanderSeed=static_cast<std::uint32_t>(index+1)*747796405u;
    n.work.task=0; n.work.target=nearest; n.work.cooldown=0; n.target=n.position;
    auto &site=Record(s,"ore_site"); site.position=node.position; site.health=node.kind;
    e.health=1; e.timer=0; e.position=node.position;
    auto &enemy=Record(s,"expedition_guard"); enemy={guard,48,1,false,true};
    NpcActivities::Record(s,n,L"플레이어와 광맥 원정을 시작했습니다.");
    return L"도란의 채굴 원정 시작 · "+std::wstring(ModeName(s))+L" · N을 닫고 지도 목표를 따라가세요.";
}
inline std::wstring Report(GameState &s)
{
    if (!AtVillage(s)) return L"원정 보상은 마을 게시판 근처에서 받습니다.";
    if (Count(s,"expedition")!=4) return L"도란이 채굴 후 마을로 귀가해야 보상을 받을 수 있습니다.";
    Inventory reward=s.inventory;
    if (!reward.Add(ItemId::IronOre,2) || !reward.Add(ItemId::Potion)) return L"철광석 2개와 물약 1개를 받을 가방 공간이 필요합니다. 보상은 남아 있습니다.";
    s.inventory=reward; s.coins=std::min(10000000,s.coins+(Mode(s)==3 ? 15 : Mode(s)==2 ? 45 : 35));
    QuestSystem::AddExperience(s,20); Add(s,"village_trust"); Add(s,"doran_friendship"); Add(s,"expeditions_completed");
    auto &e=Record(s,"expedition"); e.health=0; e.timer=120;
    auto &guard=Record(s,"expedition_guard"); guard.health=0; guard.collected=true;
    return L"원정 완료! 철광석 2·물약 1·경험치 20과 주화 획득 · 도란 친밀도와 마을 신뢰 상승";
}
inline std::wstring UpgradeMarket(GameState &s)
{
    if (!AtVillage(s)) return L"교역소 지원은 마을에서 진행합니다.";
    const int level=Count(s,"market_level");
    if (level>=3) return L"교역소 지원이 최대 3단계입니다.";
    if (Count(s,"village_trust")<level+1) return L"마을 신뢰가 부족합니다. 원정이나 소문 탐험으로 신뢰를 쌓으세요.";
    const int coins=60+level*40;
    Inventory next=s.inventory;
    if (s.coins<coins || !next.Remove(ItemId::Hardwood,3) || !next.Remove(ItemId::IronOre,2))
        return L"교역소 지원: 주화 "+std::to_wstring(coins)+L"·목재 3·철광석 2가 필요합니다.";
    s.inventory=next; s.coins-=coins; Add(s,"market_level"); s.baseLevels[2]=std::max(s.baseLevels[2],level+1);
    return L"마을 교역소 성장! 주민 재료 구매 가격이 내려갑니다. 건물과 지원 단계가 유지됩니다.";
}
inline int Price(const GameState &s)
{ return std::max(2,6-Count(s,"market_level")-std::min(2,Count(s,"doran_friendship")/2)); }
inline std::wstring Buy(GameState &s)
{
    if (!AtVillage(s) || Count(s,"village_trust")==0) return L"마을에서 신뢰 1 이상이면 귀가한 주민의 광물을 구매할 수 있습니다.";
    const int price=Price(s); if (s.coins<price) return L"재료 구매 주화가 부족합니다.";
    for (auto &n:s.npcs)
    {
        if (n.health<=0 || Navigation::Distance(n.position,n.home)>3) continue;
        for (int i=static_cast<int>(ItemId::CopperOre);i<=static_cast<int>(ItemId::RockSalt);++i)
        {
            const auto item=static_cast<ItemId>(i); if (n.work.inventory.Count(item)<1) continue;
            if (!s.inventory.Add(item)) return L"재료를 받을 가방 공간이 없습니다. 주화는 유지됩니다.";
            n.work.inventory.Remove(item); n.work.coins=std::min(1000000,n.work.coins+price); s.coins-=price;
            NpcActivities::Record(s,n,std::wstring(ItemName(item))+L" 1개를 플레이어에게 판매했습니다.");
            return std::wstring(NpcSystem::Name(n))+L"에게서 "+ItemName(item)+L" 1개 구매 · 주화 "+std::to_wstring(price);
        }
    }
    return L"지금은 귀가한 주민의 광물 재고가 없습니다. 주민이 채굴하고 돌아오면 다시 확인하세요.";
}
struct Request
{
    int identity; ItemId first,second,reward;
    int firstCount,secondCount,rewardCount,coins;
    const wchar_t *title;
};
inline const std::array<Request,3> &Requests()
{
    static const std::array<Request,3> requests={{
        {2,ItemId::Herb,ItemId::WildBerry,ItemId::Potion,2,2,2,12,L"세라의 구급 물자 · 약초 2 + 산딸기 2"},
        {4,ItemId::RawMeat,ItemId::BoarHide,ItemId::BeastBone,3,2,2,18,L"가람의 사냥 보급 · 생고기 3 + 가죽 2"},
        {6,ItemId::PlantFiber,ItemId::WildBerry,ItemId::Hardwood,4,2,3,12,L"보리의 농장 수선 · 식물 섬유 4 + 산딸기 2"}
    }};
    return requests;
}
inline std::wstring Support(GameState &s,int requestIndex)
{
    if (!AtVillage(s) || requestIndex<0 || requestIndex>=3) return L"주민 지원은 마을 게시판 근처에서 접수합니다.";
    const auto &request=Requests()[requestIndex];
    const auto key="aid_"+std::to_string(request.identity);
    const int day=std::min(1000000,LivingWorld::Day(s));
    const auto *old=Find(s,key);
    if (old && old->collected && old->health==day) return L"이 주민의 오늘 요청은 완료했습니다. 다음 날 다른 물자를 지원할 수 있습니다.";
    auto npc=std::find_if(s.npcs.begin(),s.npcs.end(),[&](const NpcState &n){return n.identity==request.identity;});
    if (npc==s.npcs.end() || npc->health<=0) return L"요청한 주민이 없거나 행동 불가입니다. 먼저 주민을 치료해 주세요.";
    Inventory player=s.inventory,resident=npc->work.inventory;
    if (!player.Remove(request.first,request.firstCount) || !player.Remove(request.second,request.secondCount))
        return std::wstring(request.title)+L"가 필요합니다. 가진 물자는 그대로 유지됩니다.";
    if (!resident.Add(request.first,request.firstCount) || !resident.Add(request.second,request.secondCount) || !player.Add(request.reward,request.rewardCount))
        return L"플레이어나 주민의 가방 공간이 부족합니다. 물자와 보상은 모두 유지됩니다.";
    s.inventory=player; npc->work.inventory=resident;
    auto &record=Record(s,key); record.health=day; record.collected=true;
    Add(s,"friendship_"+std::to_string(request.identity)); Add(s,"village_trust");
    s.coins=std::min(10000000,s.coins+request.coins); QuestSystem::AddExperience(s,12);
    NpcActivities::Record(s,*npc,L"플레이어의 일일 물자 지원을 받아 제작 재료를 확보했습니다.");
    return std::wstring(NpcSystem::Name(*npc))+L" 지원 완료 · "+ItemName(request.reward)+L" "+std::to_wstring(request.rewardCount)
        +L"개·주화 "+std::to_wstring(request.coins)+L"·경험치 12 · 주민 친밀도와 마을 신뢰 상승";
}
inline std::wstring Rumor(GameState &s)
{
    if (Count(s,"rumor")==1) return L"이미 소문을 추적하고 있습니다. 목표 표식의 장소를 E로 조사하세요.";
    const JourneySystem::Site *best=nullptr; float distance=1e9f;
    for (const auto &site:JourneySystem::Sites())
    {
        if (site.kind!=1 || JourneySystem::Done(s,site.id) || !JourneySystem::Safe(s,site.position)) continue;
        const float d=Navigation::Distance(s.player,site.position);
        if (d<distance) { distance=d; best=&site; }
    }
    if (!best) return L"아직 조사하지 않은 보물 소문이 없습니다. 본편을 진행하면 새로운 지역을 탐험할 수 있습니다.";
    auto &r=Record(s,"rumor"); r.health=1; r.position=best->position;
    return L"주민의 소문: 버려진 수레에 보물이 남아 있다고 합니다. 지도 표식에서 E로 조사하세요.";
}
inline std::wstring Milestone(GameState &s)
{
    const int level=Count(s,"discovery_rewards"); const int goals[]={3,8,16};
    if (level>=3) return L"발견 보상 3단계를 모두 받았습니다.";
    if (AdventureHistory::Discoveries(s)<static_cast<size_t>(goals[level]))
        return L"서로 다른 장소 발견 "+std::to_wstring(goals[level])+L"곳이 필요합니다. 현재 "+std::to_wstring(AdventureHistory::Discoveries(s))+L"곳";
    if (!s.inventory.Add(ItemId::Herb,2)) return L"약초 2개를 받을 가방 공간이 필요합니다.";
    Add(s,"discovery_rewards"); s.coins=std::min(10000000,s.coins+20); QuestSystem::AddExperience(s,20);
    return L"탐험가 발견 보상! 약초 2·주화 20·경험치 20 획득 · 같은 단계 보상은 한 번만 지급됩니다.";
}
inline MonsterState Enemy(const GameState &s,const std::string &id)
{
    const auto *r=Find(s,id);
    auto definition=GameContent::Get().monsters.at("forest_boar");
    const bool elite=id=="elite_guard";
    definition.name=elite ? L"현상수배 거대 멧돼지" : L"광맥의 경비 짐승";
    definition.health=elite ? 80+std::min(50,Count(s,"elite_level"))*12 : 48;
    definition.damage=elite ? 18+std::min(20,Count(s,"elite_level"))*2.0f : 12;
    definition.speed=elite ? 1.8f : 1.5f; definition.chaseRange=24;
    auto monster=MonsterSystem::Create(definition,r ? r->position : s.player);
    if (r)
    {
        monster.health=std::clamp(r->health,0,monster.maxHealth); monster.attackCooldown=r->timer;
        // These compact records have no animation clock: restore a settled corpse.
        if (monster.health<=0) monster.deathTime=4.0f;
    }
    return monster;
}
inline std::wstring Challenge(GameState &s)
{
    const auto *old=Find(s,"elite_guard");
    if (old && old->rewarded && !old->collected) return L"현상수배 도전이 진행 중입니다. 처치한 뒤 시체에서 E로 보상을 받으세요.";
    if (const auto *cooldown=Find(s,"elite_cooldown"); cooldown && cooldown->timer>0) return L"다음 현상수배 도전은 준비 중입니다.";
    if (s.level<2 && Count(s,"village_trust")==0) return L"레벨 2 또는 마을 신뢰 1이 되면 정예 도전을 선택할 수 있습니다.";
    Vec2 point={s.player.x+12,s.player.z+8};
    if (!JourneySystem::Place(s.world,point) || !JourneySystem::Safe(s,point)) return L"주변에 도전을 배치할 안전한 장소가 없습니다.";
    Record(s,"elite_level").health=std::min(50,s.level);
    Record(s,"elite_guard")={point,80+std::min(50,s.level)*12,1,false,true};
    return L"현상수배 도전 시작! 강한 멧돼지를 처치하고 시체에서 E로 보상을 받으세요. 언제든 우회할 수 있습니다.";
}
inline std::vector<std::pair<std::string,MonsterState>> Enemies(const GameState &s)
{
    std::vector<std::pair<std::string,MonsterState>> result;
    for (const char *id:{"expedition_guard","elite_guard"})
    { const auto *r=Find(s,id); if (r && r->rewarded && !r->collected) result.emplace_back(id,Enemy(s,id)); }
    return result;
}
inline void Fail(GameState &s,NpcState &n,int index,const std::wstring &message)
{
    n.work.expedition=false; NpcActivities::ReturnHome(s,n,static_cast<size_t>(index));
    auto &e=Record(s,"expedition"); e.health=5; e.timer=30;
    auto &g=Record(s,"expedition_guard"); g.health=0; g.collected=true;
    Notify(s,message);
}
inline void Update(GameState &s,float dt)
{
    if (!std::isfinite(dt) || dt<=0) return;
    for (const char *id:{"elite_cooldown"}) if (const auto *r=Find(s,id)) Record(s,id).timer=std::max(0.0f,r->timer-dt);
    auto *existing=Find(s,"expedition");
    if (existing && (existing->health<=0 || existing->health==5)) Record(s,"expedition").timer=std::max(0.0f,existing->timer-dt);
    for (const auto &entry:Enemies(s))
    {
        if (entry.second.health<=0 || Navigation::Distance(s.player,entry.second.position)>35) continue;
        auto monster=entry.second; const float health=s.health;
        MonsterSystem::UpdateWorldCombat(monster,s.world,s.player,s.dodge,dt,s.health,s.defense);
        auto &r=Record(s,entry.first); r.position=monster.position; r.timer=monster.attackCooldown; r.health=monster.health;
        if (s.health<health) { s.playerHitTime=.3f; s.playerSlowTime=.5f; }
    }
    const int stage=Count(s,"expedition"),index=Doran(s);
    if (stage>=1 && stage<=3 && index>=0 && !s.npcs[index].work.evacuating)
    {
        auto &n=s.npcs[index]; n.work.expedition=true; n.work.talking=false; n.moving=false;
        if (n.wanderSeed==0) n.wanderSeed=static_cast<std::uint32_t>(index+1)*747796405u;
        const int ore=Ore(s);
        if (n.health<=0 || ore<0) { Fail(s,n,index,L"도란의 원정이 중단됐습니다. 주민 치료나 광맥 상태를 확인하고 다시 준비하세요."); return; }
        n.home=GameContent::Get().map.npcs[index].initial.position;
        n.work.task=0; n.work.target=stage==3 ? -1 : ore;
        const auto *guard=Find(s,"expedition_guard");
        const bool threatened=guard && guard->health>0 && Navigation::Distance(n.position,guard->position)<8;
        if (threatened) n.health=std::max(0.0f,n.health-dt*2);
        if ((Mode(s)==1 && Navigation::Distance(n.position,s.player)>12) || threatened) return;
        auto &e=Record(s,"expedition");
        if (stage==1)
        {
            n.work.activity=NpcActivity::ToResource;
            if (NpcActivities::Travel(s,n,s.gatherNodes[ore].position,dt)) { e.health=2; e.timer=4; }
        }
        else if (stage==2)
        {
            n.work.activity=NpcActivity::Mining; n.work.remaining=e.timer;
            if (s.gatherNodes[ore].regrowTime>0) { Fail(s,n,index,L"원정 광맥이 고갈됐습니다. 다른 활동 후 새 원정을 준비하세요."); return; }
            e.timer=std::max(0.0f,e.timer-dt);
            if (e.timer<=0)
            {
                if (!n.work.inventory.Add(HarvestSystem::Item(s.gatherNodes[ore]),3)) { Fail(s,n,index,L"도란의 가방이 가득 차 원정을 중단했습니다."); return; }
                s.gatherNodes[ore].regrowTime=180; n.work.mined=std::min(1000000,n.work.mined+1);
                NpcActivities::Record(s,n,L"플레이어의 도움으로 원정 광석 3개를 채굴했습니다.");
                e.health=3; n.work.target=-1; n.work.remaining=0; n.work.route={}; n.target=n.position;
                Notify(s,L"도란이 원정 채굴을 마쳤습니다. 마을로 귀가하면 보상을 받을 수 있습니다.");
            }
        }
        else
        {
            n.work.activity=NpcActivity::Returning;
            if (NpcActivities::Travel(s,n,n.home,dt))
            {
                e.health=4; n.work.expedition=false; n.work.activity=NpcActivity::Resting; n.work.remaining=12;
                Notify(s,L"도란이 마을로 돌아왔습니다! N 모험 수첩에서 원정 보상을 받으세요.");
            }
        }
        if (n.work.stalled>8) Fail(s,n,index,L"원정 경로가 막혀 귀가합니다. 다른 해결 방식을 선택해 다시 준비하세요.");
    }
    const auto *rumor=Find(s,"rumor");
    if (rumor && rumor->health==1)
        for (const auto &site:JourneySystem::Sites())
            if (Navigation::Distance(site.position,rumor->position)<.1f && JourneySystem::Done(s,site.id))
            {
                Record(s,"rumor").health=0; Add(s,"rumors_completed"); Add(s,"village_trust");
                s.coins=std::min(10000000,s.coins+20); QuestSystem::AddExperience(s,12);
                Notify(s,L"소문 확인! 보물 발견에 더해 주화 20·경험치 12와 마을 신뢰를 얻었습니다."); break;
            }
}
inline bool Attack(GameState &s,float reach,int power,Vec2 &where,int &damage)
{
    std::string nearest; float distance=reach;
    for (const auto &entry:Enemies(s))
    {
        const float d=Navigation::Distance(s.player,entry.second.position);
        if (entry.second.health>0 && d<distance && WorldLayout::ClearLine(s.player,entry.second.position)) { nearest=entry.first; distance=d; }
    }
    if (nearest.empty()) return false;
    auto monster=Enemy(s,nearest); monster.definition.hitRange=reach;
    const int before=monster.health; MonsterSystem::Hit(monster,s.player,power);
    Record(s,nearest).health=monster.health; where=monster.position; damage=before-monster.health;
    if (before>0 && monster.health==0)
    {
        AdventureHistory::Hunt(s,nearest,monster.position);
        QuestSystem::AddExperience(s,nearest=="elite_guard" ? 30 : 16);
        Notify(s,L"위협을 쓰러뜨렸습니다. 원정을 계속하거나 시체에서 E로 보상을 받으세요.");
    }
    return true;
}
inline const wchar_t *Interact(GameState &s)
{
    const int index=Doran(s);
    if (Count(s,"expedition")==5 && index>=0 && s.npcs[index].health<=0 &&
        Navigation::Distance(s.player,s.npcs[index].position)<1.8f && WorldLayout::ClearLine(s.player,s.npcs[index].position))
    {
        auto &npc=s.npcs[index]; Notify(s,NpcSystem::Interact(s,npc));
        if (npc.health>0)
        {
            NpcActivities::ReturnHome(s,npc,static_cast<size_t>(index));
            NpcActivities::Record(s,npc,L"플레이어의 약초 치료를 받고 마을로 귀가합니다.");
        }
        return s.message.c_str();
    }
    const auto *elite=Find(s,"elite_guard");
    if (elite && elite->rewarded && !elite->collected && elite->health==0 &&
        Navigation::Distance(s.player,elite->position)<2.3f && WorldLayout::ClearLine(s.player,elite->position))
    {
        if (!s.inventory.Add(ItemId::AncientCrystal)) return L"고대 결정 1개를 받을 가방 공간이 필요합니다. 보상은 남아 있습니다.";
        Record(s,"elite_guard").collected=true; Record(s,"elite_cooldown").timer=180;
        Add(s,"elites_completed"); s.coins=std::min(10000000,s.coins+40); QuestSystem::AddExperience(s,25);
        return L"정예 도전 완료! 고대 결정 1·주화 40·경험치 25 획득 · 다음 도전은 180초 뒤 준비됩니다.";
    }
    if (Count(s,"expedition")==4 && AtVillage(s)) { Notify(s,Report(s)); return s.message.c_str(); }
    return nullptr;
}
inline bool Target(const GameState &s,Vec2 &position,std::wstring &objective)
{
    const int stage=Count(s,"expedition"),index=Doran(s);
    if (stage==5 && index>=0 && s.npcs[index].health<=0)
    { position=s.npcs[index].position; objective=L"원정 구조 · 도란에게 약초 1개로 E 치료 · N 상세"; return true; }
    if (stage>=1 && stage<=4 && index>=0)
    {
        position=stage==4 ? s.world.elder : stage==3 ? s.npcs[index].home : s.npcs[index].position;
        objective=L"도란의 원정 · "+std::wstring(ModeName(s))+L" · "+(stage==4 ? L"마을에서 보상 받기" : stage==3 ? L"귀가 지원" : L"광맥 위협 해결 · N 상세");
        return true;
    }
    const auto *elite=Find(s,"elite_guard");
    if (elite && elite->rewarded && !elite->collected)
    { position=elite->position; objective=elite->health>0 ? L"선택 도전 · 현상수배 정예 사냥" : L"정예 전리품 · E 보상 받기"; return true; }
    const auto *rumor=Find(s,"rumor");
    if (rumor && rumor->health==1) { position=rumor->position; objective=L"주민의 소문 · 지도 표식의 버려진 수레 조사"; return true; }
    return false;
}
inline const wchar_t *Hint(const GameState &s)
{
    if (Count(s,"expedition")==4 && AtVillage(s)) return L"E 원정 보상 받기 · N 모험 수첩";
    const auto *elite=Find(s,"elite_guard");
    if (elite && elite->rewarded && !elite->collected && elite->health==0 && Navigation::Distance(s.player,elite->position)<2.3f) return L"E 정예 도전 보상 받기";
    const int index=Doran(s);
    if (Count(s,"expedition")==5 && index>=0 && s.npcs[index].health<=0 && Navigation::Distance(s.player,s.npcs[index].position)<3)
        return L"E 약초 1개로 도란 치료 · 치료 후 마을로 귀가";
    if (Count(s,"expedition")>=1 && Count(s,"expedition")<=3 && index>=0 && Navigation::Distance(s.player,s.npcs[index].position)<3)
        return L"도란을 호위하거나 광맥의 짐승을 유인하세요 · N 진행 확인";
    return nullptr;
}
inline std::vector<std::pair<Vec2,std::wstring>> Markers(const GameState &s)
{
    std::vector<std::pair<Vec2,std::wstring>> result;
    const auto *ore=Find(s,"ore_site");
    const int index=Doran(s);
    if (Count(s,"expedition")==5 && index>=0 && s.npcs[index].health<=0)
        result.emplace_back(s.npcs[index].position,L"도란 구조 · E 약초 치료");
    if (ore && Count(s,"expedition")>=1 && Count(s,"expedition")<=2) result.emplace_back(ore->position,L"도란의 원정 광맥");
    const auto *rumor=Find(s,"rumor");
    if (rumor && rumor->health==1) result.emplace_back(rumor->position,L"소문의 버려진 수레 · E 조사");
    return result;
}
inline std::wstring Action(GameState &s,int option)
{
    if (s.adventurePage==4)
    {
        if (option==1 || option==2)
        {
            const int count=static_cast<int>(Bestiary::Entries().size());
            if (count) s.bestiaryIndex=(s.bestiaryIndex+(option==1 ? count-1 : 1))%count;
            s.adventureScroll=0;
            return L"사냥 도감 · 가까이서 관찰하면 서식지와 재료가 기록됩니다.";
        }
        return L"1 이전 생물 · 2 다음 생물 · 휠로 상세 내용을 읽습니다.";
    }
    if (s.adventurePage==3) return NaturalDisasters::Action(s,option);
    if (s.adventurePage==0)
    {
        if (option==1) return StartExpedition(s);
        if (option==2) return ChangeMode(s);
        if (option==3) return Report(s);
        if (option==4) return UpgradeMarket(s);
        if (option==5) return Buy(s);
        if (option>=6 && option<=8) return Support(s,option-6);
    }
    else if (s.adventurePage==1)
    {
        if (option==1) return Rumor(s);
        if (option==2) return Challenge(s);
        if (option==3) return Milestone(s);
        if (option==4) { Record(s,"rumor").health=0; return L"소문 추적을 해제했습니다. 본편과 발견 기록은 유지됩니다."; }
    }
    else if (option>=1 && option<=3) return WeaponMastery::Choose(s,option-1);
    return L"이 페이지의 번호 안내를 확인하세요. ← / →로 페이지를 바꿉니다.";
}
inline std::vector<std::wstring> Lines(const GameState &s)
{
    if (s.adventurePage==4) return Bestiary::Lines(s,s.bestiaryIndex);
    if (s.adventurePage==3) return NaturalDisasters::Lines(s);
    const wchar_t *stages[]={L"준비",L"광맥으로 이동",L"채굴 중",L"귀가 중",L"보상 대기",L"중단 · 재준비"};
    if (s.adventurePage==0)
        return {L"마을 신뢰 "+std::to_wstring(Count(s,"village_trust"))+L" · 도란 친밀도 "+std::to_wstring(Count(s,"doran_friendship"))+L" · 교역소 "+std::to_wstring(Count(s,"market_level"))+L"단계",
            L"1  도란의 광맥 원정 수락 · 2  해결 방식: "+std::wstring(ModeName(s)),
            L"원정: "+std::wstring(stages[std::min(5,Count(s,"expedition"))])+L" · 완료 "+std::to_wstring(Count(s,"expeditions_completed")),
            L"호위: 12단위 안에서 동행 · 유인: 짐승을 피해 채굴 지원",
            L"재료 지원: 가까운 원정 광물 3개 전달 · 전투 없이 해결",
            L"3  마을에서 원정 보상 수령 · 재수락 대기 120초",
            L"4  교역소 지원 · 주화 60/100/140 + 목재 3 + 철광석 2",
            L"5  귀가한 주민의 실제 광물 재고 구매 · 개당 주화 "+std::to_wstring(Price(s)),
            L"교역소 성장과 도란 친밀도로 구매 가격이 내려갑니다.",
            L"6  세라 지원: 약초 2 + 산딸기 2 → 물약 2",
            L"7  가람 지원: 생고기 3 + 가죽 2 → 단단한 뼈 2",
            L"8  보리 지원: 식물 섬유 4 + 산딸기 2 → 목재 3",
            L"주민 요청은 하루 한 번 · 주화·경험치·각 주민 친밀도",
            L"장거리 이동: H 말 호출/하차 · 길목 야영지에서 E 등록",
            L"V: 등록 야영지에서 마을 귀환 / 마을에서 목표 근처 야영지로 이동"};
    if (s.adventurePage==1)
        return {L"소문 확인 "+std::to_wstring(Count(s,"rumors_completed"))+L" · 정예 도전 "+std::to_wstring(Count(s,"elites_completed"))+L"회 완료",
            L"1  미발견 보물 소문 추적 · 지도 표식에서 E 조사",
            L"소문 확인 보너스: 주화 20 · 경험치 12 · 마을 신뢰",
            L"2  현상수배 정예 도전 · 레벨 2 또는 신뢰 1부터",
            L"처치 후 시체에서 E · 고대 결정 1 + 주화 40 + 경험치 25",
            L"3  발견 보상 수령 · 3 / 8 / 16곳마다 한 번",
            L"현재 발견 "+std::to_wstring(AdventureHistory::Discoveries(s))+L"곳 · 수령 "+std::to_wstring(Count(s,"discovery_rewards"))+L" / 3",
            L"4  소문 추적 해제 · 모든 활동은 선택형입니다."};
    std::vector<std::wstring> lines={L"실제 피해를 준 타격 8 / 16 / 24회로 숙련도가 오릅니다."};
    for (int i=0;i<3;++i) lines.push_back(std::to_wstring(i+1)+L"  "+WeaponMastery::Name(i)+L" 특성 선택 · 명중 "+std::to_wstring(WeaponMastery::Hits(s,i))+L" · 숙련 "+std::to_wstring(WeaponMastery::Level(s,i))+L" / 3");
    lines.push_back(L"검: 콤보 2 이후 추가 피해 · 창: U 기술 추가 피해");
    lines.push_back(L"활: 멈춰 쏘면 추가 피해 · U 기술 대기 최대 6초");
    lines.push_back(L"활성 특성: "+std::wstring(WeaponMastery::Selected(s)<0 ? L"미선택" : WeaponMastery::Name(WeaponMastery::Selected(s))));
    lines.push_back(L"특성은 하나만 활성화됩니다. 수첩에서 자유롭게 교체하세요.");
    return lines;
}
}
