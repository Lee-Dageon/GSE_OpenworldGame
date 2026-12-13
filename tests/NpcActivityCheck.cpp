// Run from SimpleGame with Data present. Build/run only on explicit request.
#include "../SimpleGame/NpcActivities.h"
#include "../SimpleGame/SaveGame.h"
#include "../SimpleGame/WorldMonitor.h"
#include <cassert>
#include <iostream>

namespace
{
GameState Fixture(int identity)
{
    auto s=CreateInitialGameState();
    auto n=s.npcs[1]; n.identity=identity; n.home=n.position; n.wanderSeed=1; n.work={};
    s.npcs={n}; s.gatherNodes.clear(); s.animals.clear(); s.player={-500,-500};
    return s;
}
Vec2 Site(const GameState &s)
{
    const auto origin=s.npcs[0].position;
    for (float x : {3.0f,-3.0f,0.0f}) for (float z : {0.0f,3.0f,-3.0f})
    {
        const Vec2 p={origin.x+x,origin.z+z};
        if (Navigation::Distance(origin,p)>2 && WorldLayout::CanTravel(s.world,origin,p,.12f)) return p;
    }
    assert(false && "fixture needs a clear nearby work site"); return origin;
}
void Tick(GameState &s,int frames)
{
    for (int i=0;i<frames;++i)
    {
        s.time+=.05f;
        HarvestSystem::Update(s,.05f);
        NpcActivities::Update(s,.05f);
        for (auto &a:s.animals) WildlifeSystem::Update(a,s,.05f);
    }
}
}
int main()
{
    auto mining=Fixture(1);
    mining.gatherNodes.push_back({Site(mining),4,0});
    auto rival=mining.npcs[0]; rival.identity=8; mining.npcs.push_back(rival);
    const auto playerBag=mining.inventory.stacks;
    Tick(mining,400);
    assert(mining.npcs[0].work.mined+mining.npcs[1].work.mined==1);
    assert(mining.npcs[0].work.inventory.Count(ItemId::CopperOre)+mining.npcs[1].work.inventory.Count(ItemId::CopperOre)==3);
    assert(mining.gatherNodes[0].regrowTime>150);
    assert(mining.inventory.stacks==playerBag);
    assert(mining.npcActivityEvents.size()==1);

    auto full=Fixture(1); full.gatherNodes.push_back({Site(full),4,0});
    full.npcs[0].work.inventory.Add(ItemId::CopperOre,Inventory::MaxStack);
    Tick(full,200);
    assert(full.gatherNodes[0].regrowTime==0 && full.npcs[0].work.mined==0);
    NpcActivities::Trade(full,full.npcs[0]);
    assert(full.npcs[0].work.inventory.Count(ItemId::CopperOre)==6);
    assert(full.npcs[0].work.coins==(Inventory::MaxStack-6)*3);

    auto gathering=Fixture(2); gathering.gatherNodes.push_back({Site(gathering),0,0});
    Tick(gathering,200);
    assert(gathering.npcs[0].work.gathered==1);
    assert(gathering.npcs[0].work.inventory.Count(ItemId::WildBerry)==2);

    auto hunting=Fixture(4);
    AnimalState sheep={}; sheep.column=2; sheep.position=sheep.home=Site(hunting);
    sheep.health=WildlifeSystem::Health(2); sheep.speed=.3f; hunting.animals.push_back(sheep);
    Tick(hunting,400);
    assert(hunting.animals[0].collected && hunting.npcs[0].work.hunted==1);
    assert(hunting.npcs[0].work.inventory.Count(ItemId::Wool)==2);
    const auto wool=hunting.npcs[0].work.inventory.Count(ItemId::Wool);
    Tick(hunting,100);
    assert(hunting.npcs[0].work.inventory.Count(ItemId::Wool)==wool);

    auto playerHunt=Fixture(4); playerHunt.animals.push_back(sheep);
    assert(WildlifeSystem::Hit(playerHunt.animals[0],playerHunt.player,1)==1);
    Tick(playerHunt,200);
    assert(playerHunt.npcs[0].work.hunted==0);
    assert(playerHunt.animals[0].health>0);

    auto interrupted=Fixture(4); interrupted.animals.push_back(sheep);
    assert(NpcActivities::Choose(interrupted,interrupted.npcs[0],0));
    assert(interrupted.animals[0].npcHunter==0);
    WildlifeSystem::Hit(interrupted.animals[0],interrupted.player,20);
    Tick(interrupted,100);
    assert(interrupted.npcs[0].work.hunted==0 && !interrupted.animals[0].collected);

    auto elder=Fixture(0); const auto position=elder.npcs[0].position;
    elder.gatherNodes.push_back({Site(elder),4,0}); Tick(elder,200);
    assert(Navigation::Distance(position,elder.npcs[0].position)==0);

    auto save=CreateInitialGameState(); save.npcs[1].work.inventory.Add(ItemId::CopperOre,9);
    save.npcs[1].work.mined=3; save.npcs[1].work.coins=18; save.animals[0].npcHunter=1;
    const auto encoded=SaveGame::Encode(save); GameState restored;
    assert(SaveGame::Decode(encoded,save,restored));
    assert(restored.npcs[1].work.inventory.Count(ItemId::CopperOre)==9 && restored.npcs[1].work.mined==3);
    assert(restored.animals[0].npcHunter==1);
    assert(restored.npcs[1].work.coins==18);
    const auto section=encoded.rfind("\nnpc_work "); assert(section!=std::string::npos);
    const auto oldSave=encoded.substr(0,section+1)+"end_expansion\n";
    assert(SaveGame::Decode(oldSave,save,restored));
    assert(restored.npcs[1].work.inventory.Count(ItemId::CopperOre)==0);
    auto invalid=encoded; invalid.replace(section+10,encoded.find('\n',section+1)-(section+10),"99999");
    assert(!SaveGame::Decode(invalid,save,restored));

    const auto json=WorldMonitor::Snapshot(mining);
    assert(json.find("\"activity_events\":[{")!=std::string::npos);
    assert(json.find("\"inventory\":[{")!=std::string::npos);
    assert(json.find("\"workers\":")!=std::string::npos);
    auto observed=CreateInitialGameState();
    for (auto &npc:observed.npcs) npc.health=0;
    for (int index:{1,2,4})
    {
        auto &npc=observed.npcs[index]; npc.health=100;
        npc.home=npc.position=observed.world.elder; npc.wanderSeed=1;
    }
    AdventureLife::Record(observed,"rumor")={observed.world.elder,1,0,false,false};
    observed.worldEventStage=1;
    const auto reported=WorldMonitor::Snapshot(observed);
    assert(reported.find(WorldMonitor::Text(L"채굴 1 · 채집 1 · 사냥 1"))!=std::string::npos);
    assert(reported.find(WorldMonitor::Text(L"버려진 수레의 보물 소문"))!=std::string::npos);
    assert(reported.find(WorldMonitor::Text(L"짐승의 마을 습격 경보"))!=std::string::npos);
    AdventureLife::Record(observed,"rumor").health=0; observed.worldEventStage=0;
    const auto cleared=WorldMonitor::Snapshot(observed);
    assert(cleared.find(WorldMonitor::Text(L"버려진 수레의 보물 소문"))==std::string::npos);
    assert(cleared.find(WorldMonitor::Text(L"짐승의 마을 습격 경보"))==std::string::npos);
    for (int i=0;i<70;++i) NpcActivities::Record(mining,mining.npcs[0],L"기록 한도 검사");
    assert(mining.npcActivityEvents.size()==64);
    assert(mining.npcActivityEvents.back().sequence==mining.npcActivitySequence);
    std::cout << "PASS: autonomous mining/gathering/hunting, shared resources, capacity, player priority, persistence and monitor payload\n";
}
