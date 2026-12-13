#include "../SimpleGame/AdventureLife.h"
#include "../SimpleGame/GameManager.h"
#include "../SimpleGame/LivingWorld.h"
#include "../SimpleGame/SaveGame.h"
#include "../SimpleGame/WorldMonitor.h"
#include <cassert>
#include <iostream>

namespace ND=NaturalDisasters;
namespace
{
GameState Initial()
{
    auto s=CreateInitialGameState(); s.prologueTime=-1; s.bossIntroTime=-1;
    for (size_t i=0;i<s.npcs.size();++i)
    { s.npcs[i].home=GameContent::Get().map.npcs[i].initial.position; s.npcs[i].wanderSeed=static_cast<unsigned>(i+1); }
    return s;
}
void Tick(GameState &s,int frames)
{
    for (int i=0;i<frames;++i)
    { HarvestSystem::Update(s,.05f); ND::Update(s,.05f); NpcActivities::Update(s,.05f); }
}
}
int main()
{
    auto scheduled=Initial(); ND::Update(scheduled,.05f);
    assert(ND::Phase(scheduled)==ND::Calm && ND::Timer(scheduled,"state")>239);
    ND::Record(scheduled,"state").timer=.01f; ND::Update(scheduled,.05f);
    assert(ND::Kind(scheduled)==ND::Storm && ND::Phase(scheduled)==ND::Warning);
    ND::Finish(scheduled); ND::Record(scheduled,"state").timer=.01f; ND::Update(scheduled,.05f);
    assert(ND::Kind(scheduled)==ND::Flood && ND::Phase(scheduled)==ND::Warning);
    // Every type follows warning -> active -> recovery -> calm; no immediate strike.
    for (int kind=0;kind<5;++kind)
    {
        auto s=Initial(); s.player=s.world.spawn;
        assert(ND::Start(s,kind,{s.world.elder.x+18,s.world.elder.z+10}));
        assert(!ND::Start(s,kind,s.world.elder));
        assert(ND::Phase(s)==ND::Warning);
        Tick(s,401); assert(ND::Phase(s)==ND::Active);
        assert(ND::Timer(s,"state")>ND::Duration(kind)-.2f);
        ND::Record(s,"state").timer=.01f; Tick(s,1);
        assert(ND::Phase(s)==ND::Recovery);
        ND::Record(s,"state").timer=.01f; Tick(s,1);
        assert(ND::Phase(s)==ND::Calm && ND::Value(s,"completed")==1);
        assert(s.health>0);
    }
    auto s=Initial(); const Vec2 center={s.world.elder.x+18,s.world.elder.z+10};
    ND::Start(s,ND::Earthquake,center); s.player=center;
    ND::Record(s,"state").health=ND::Active;
    s.health=100; ND::Hurt(s,center,26,8); assert(s.health==92);
    s.dodge=.1f; ND::Hurt(s,center,26,8); assert(s.health==92); s.dodge=0;
    s.player=s.world.spawn; ND::Hurt(s,s.player,1000,1000); assert(s.health==92);
    s.player=center; s.health=2; ND::Hurt(s,center,26,8); assert(s.health==1);
    s.health=.5f; ND::Hurt(s,center,26,8); assert(s.health==.5f);

    // Resource support is atomic and may be supplied once; assistance halves harm.
    s.player=s.world.spawn; s.inventory=Inventory{{}}; s.inventory.Add(ItemId::Herb,2);
    const auto before=s.inventory.stacks; ND::Supply(s); assert(s.inventory.stacks==before);
    s.inventory.Add(ItemId::PlantFiber,3); ND::Supply(s);
    assert(ND::Find(s,"aid")->collected && s.inventory.Count(ItemId::Herb)==0);
    s.player=center; s.health=100; ND::Hurt(s,center,26,8); assert(s.health==96);
    ND::Supply(s); assert(s.inventory.Count(ItemId::Herb)==0);

    // Evacuation owns NPC movement, including an ongoing expedition. Tasks resume later.
    auto &n=s.npcs[1]; n.position=center; n.work.expedition=true;
    n.work.target=-1; n.work.activity=NpcActivity::Mining;
    const auto start=n.position; ND::Evacuate(s,.05f);
    assert(n.work.evacuating && n.work.activity==NpcActivity::Evacuating);
    const auto moved=n.position; assert(ND::Distance(start,moved)>0);
    NpcActivities::Update(s,.05f); assert(ND::Distance(n.position,moved)==0);
    assert(std::string(NpcActivities::Status(n))=="evacuating");
    n.position=s.world.spawn; ND::Evacuate(s,.05f);
    assert(std::string(NpcActivities::Status(n))=="sheltered");
    ND::Record(s,"state").health=ND::Recovery; ND::Evacuate(s,.05f);
    assert(!n.work.evacuating);

    // Only resources depleted by this event are restored, with one payment/reward.
    auto recovery=Initial(); ND::Start(recovery,ND::Drought,center);
    const size_t index=recovery.gatherNodes.size();
    recovery.gatherNodes.push_back({center,2,0});
    recovery.gatherNodes.push_back({{center.x+1,center.z},2,180});
    recovery.farmTime=120; ND::Resources(recovery);
    assert(recovery.gatherNodes[index].regrowTime==180);
    assert(ND::Value(recovery,"damage")>0 && recovery.farmTime==30);
    assert(ND::FarmFactor(recovery)<1);
    ND::Record(recovery,"state").health=ND::Recovery; recovery.player=recovery.world.spawn;
    recovery.inventory=Inventory{{}}; recovery.inventory.Add(ItemId::Hardwood,4);
    const auto incomplete=recovery.inventory.stacks; ND::Repair(recovery);
    assert(recovery.inventory.stacks==incomplete && recovery.gatherNodes[index].regrowTime>0);
    recovery.inventory.Add(ItemId::IronOre); ND::Repair(recovery);
    assert(recovery.gatherNodes[index].regrowTime==0 && recovery.gatherNodes[index+1].regrowTime==180);
    assert(ND::Value(recovery,"damage")==0 && ND::Phase(recovery)==ND::Calm);
    const int paid=recovery.coins; ND::Repair(recovery); ND::Finish(recovery); assert(recovery.coins==paid);

    // A naturally regenerated and subsequently harvested node must not be restored twice.
    auto expired=Initial(); ND::Start(expired,ND::Wildfire,center);
    expired.gatherNodes.push_back({center,2,0}); const auto last=expired.gatherNodes.size()-1;
    ND::Resources(expired); ND::Record(expired,"res_"+std::to_string(last)).timer=.01f;
    Tick(expired,1); expired.gatherNodes[last].regrowTime=180;
    ND::Record(expired,"state").health=ND::Recovery; expired.player=expired.world.spawn;
    expired.inventory.Add(ItemId::Hardwood,4); expired.inventory.Add(ItemId::IronOre); ND::Repair(expired);
    assert(expired.gatherNodes[last].regrowTime==180);

    // Real manager wiring, menu pause, fourth page navigation and v3 round trip.
    auto saved=Initial(); ND::Start(saved,ND::Flood,center); saved.player=saved.world.spawn;
    ND::Record(saved,"state").timer=.01f; GameManager manager(saved); manager.UpdateGame(.05f);
    assert(ND::Phase(saved)==ND::Active);
    saved.npcs[1].position=center; ND::Evacuate(saved,.05f);
    assert(saved.npcs[1].work.evacuating);
    saved.npcs[1].position=saved.world.spawn; ND::Evacuate(saved,.05f);
    GameState restored; assert(SaveGame::Decode(SaveGame::Encode(saved),saved,restored));
    assert(ND::Phase(restored)==ND::Active && ND::Kind(restored)==ND::Flood);
    const int losses=ND::Value(restored,"resource_losses"); ND::Update(restored,.05f);
    assert(ND::Value(restored,"resource_losses")==losses);
    assert(restored.npcs[1].work.evacuating && restored.npcs[1].work.activity==NpcActivity::Sheltered);
    manager.HandleCommand(GameCommand::AdventureBook); manager.HandleCommand(GameCommand::SelectPrevious);
    assert(saved.adventurePage==4);
    manager.HandleCommand(GameCommand::SelectPrevious);
    assert(saved.adventurePage==3 && !AdventureLife::Lines(saved).empty());
    const auto remaining=ND::Timer(saved,"state"); manager.UpdateElapsed(1);
    assert(ND::Timer(saved,"state")==remaining);
    manager.HandleCommand(GameCommand::SelectNext); assert(saved.adventurePage==4);
    assert(!AdventureLife::Lines(saved).empty());
    manager.HandleCommand(GameCommand::SelectNext); assert(saved.adventurePage==0);
    const auto json=WorldMonitor::Snapshot(saved);
    assert(json.find("\"natural_disaster\":{")!=std::string::npos && json.find("\"evacuating\":")!=std::string::npos);
    std::cout << "PASS: five disasters, lifecycle, harm, shelter, atomic relief, evacuation ownership, selective repair, persistence, monitor and fourth book page\n";
}
