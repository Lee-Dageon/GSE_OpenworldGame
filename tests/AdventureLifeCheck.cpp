// Run from SimpleGame after building current game objects.
#include "../SimpleGame/AdventureLife.h"
#include "../SimpleGame/GameManager.h"
#include "../SimpleGame/SaveGame.h"
#include "../SimpleGame/WorldMonitor.h"
#include "../SimpleGame/BoarDeathFrames.h"
#include <cassert>
#include <iostream>

namespace
{
GameState Initial()
{
    auto s=CreateInitialGameState(); s.player=s.world.elder;
    for (size_t i=0;i<s.npcs.size();++i)
    { s.npcs[i].home=GameContent::Get().map.npcs[i].initial.position; s.npcs[i].wanderSeed=static_cast<std::uint32_t>(i+1); }
    return s;
}
int FirstOre(const GameState &s)
{
    const auto home=s.npcs[AdventureLife::Doran(s)].home;
    int index=-1; float nearest=100;
    for (size_t i=0;i<s.gatherNodes.size();++i)
        if (HarvestSystem::IsOre(s.gatherNodes[i].kind) && s.gatherNodes[i].regrowTime<=0 && Navigation::Distance(home,s.gatherNodes[i].position)<nearest)
        { index=static_cast<int>(i); nearest=Navigation::Distance(home,s.gatherNodes[i].position); }
    assert(index>=0); return index;
}
void FinishTrip(GameState &s,bool follow)
{
    const int n=AdventureLife::Doran(s);
    for (int i=0;i<4000 && AdventureLife::Count(s,"expedition")!=4;++i)
    {
        if (follow) s.player=s.npcs[n].position;
        s.time+=.05f; HarvestSystem::Update(s,.05f); AdventureLife::Update(s,.05f); NpcActivities::Update(s,.05f);
    }
    assert(AdventureLife::Count(s,"expedition")==4);
    assert(!s.npcs[n].work.expedition);
}
}
int main()
{
    auto donation=Initial(); AdventureLife::Record(donation,"solution").health=3;
    const auto item=HarvestSystem::Item(donation.gatherNodes[FirstOre(donation)]);
    AdventureLife::StartExpedition(donation);
    assert(AdventureLife::Count(donation,"expedition")==0);
    donation.inventory.Add(item,3); AdventureLife::StartExpedition(donation);
    assert(donation.inventory.Count(item)==0 && AdventureLife::Count(donation,"expedition")==4);
    donation.inventory.Add(ItemId::Potion,Inventory::MaxStack-donation.inventory.Count(ItemId::Potion));
    const auto before=donation.inventory.stacks;
    AdventureLife::Report(donation);
    assert(donation.inventory.stacks==before && AdventureLife::Count(donation,"expedition")==4 && donation.coins==0);
    donation.inventory.Remove(ItemId::Potion); AdventureLife::Report(donation);
    assert(AdventureLife::Count(donation,"village_trust")==1 && AdventureLife::Count(donation,"doran_friendship")==1);
    const int paid=donation.coins; AdventureLife::Report(donation); assert(donation.coins==paid);
    auto support=Initial(); support.inventory.Add(ItemId::Herb,4); support.inventory.Add(ItemId::WildBerry,4);
    AdventureLife::Support(support,0);
    assert(AdventureLife::Count(support,"friendship_2")==1 && support.inventory.Count(ItemId::Herb)==2);
    const int supported=support.coins; AdventureLife::Support(support,0); assert(support.coins==supported);
    support.worldTime=601; AdventureLife::Support(support,0);
    assert(AdventureLife::Count(support,"friendship_2")==2 && support.coins==supported+12);
    const auto unchanged=support.inventory.stacks; AdventureLife::Support(support,1); assert(support.inventory.stacks==unchanged);
    AdventureLife::StartExpedition(donation); assert(AdventureLife::Count(donation,"expedition")==0);
    donation.coins=60; donation.inventory.Add(ItemId::Hardwood,3); donation.inventory.Add(ItemId::IronOre,2);
    AdventureLife::UpgradeMarket(donation);
    assert(AdventureLife::Count(donation,"market_level")==1 && donation.baseLevels[2]>=1);
    assert(AdventureLife::Price(donation)==5);
    auto &smith=donation.npcs[AdventureLife::Doran(donation)]; smith.work.inventory.Add(ItemId::CopperOre,2);
    donation.coins=20; const int copper=donation.inventory.Count(ItemId::CopperOre);
    AdventureLife::Buy(donation);
    assert(donation.coins==15 && donation.inventory.Count(ItemId::CopperOre)==copper+1 && smith.work.inventory.Count(ItemId::CopperOre)==1);

    auto escort=Initial(); escort.npcs[AdventureLife::Doran(escort)].work.talking=true; AdventureLife::StartExpedition(escort);
    assert(!escort.npcs[AdventureLife::Doran(escort)].work.talking);
    const int smithIndex=AdventureLife::Doran(escort); const auto start=escort.npcs[smithIndex].position;
    const int ore=AdventureLife::Ore(escort); assert(ore>=0);
    AdventureLife::Record(escort,"expedition_guard").health=0;
    escort.player={400,400}; AdventureLife::Update(escort,.05f);
    assert(Navigation::Distance(start,escort.npcs[smithIndex].position)==0);
    FinishTrip(escort,true);
    assert(escort.npcs[smithIndex].work.mined==1 && escort.gatherNodes[ore].regrowTime>0);
    auto lure=Initial(); AdventureLife::Record(lure,"solution").health=2; AdventureLife::StartExpedition(lure);
    AdventureLife::Record(lure,"expedition_guard").health=0; lure.player={400,400};
    const auto lureStart=lure.npcs[smithIndex].position; AdventureLife::Update(lure,.05f);
    assert(Navigation::Distance(lureStart,lure.npcs[smithIndex].position)>0);
    FinishTrip(lure,false);
    auto failed=Initial(); AdventureLife::StartExpedition(failed); failed.gatherNodes.clear(); AdventureLife::Update(failed,.05f);
    assert(AdventureLife::Count(failed,"expedition")==5 && !failed.npcs[smithIndex].work.expedition);
    auto recovery=Initial(); AdventureLife::Record(recovery,"expedition").health=5;
    recovery.npcs[smithIndex].health=0; recovery.player=recovery.npcs[smithIndex].position;
    recovery.gatherNodes.push_back({recovery.player,4,0}); recovery.inventory.Add(ItemId::Herb);
    Vec2 rescueTarget={}; std::wstring rescueObjective;
    assert(AdventureLife::Target(recovery,rescueTarget,rescueObjective));
    GameManager rescueManager(recovery); rescueManager.HandleCommand(GameCommand::Interact);
    assert(recovery.npcs[smithIndex].health==50 && recovery.inventory.Count(ItemId::Herb)==0 && recovery.lootTime==0);
    assert(recovery.npcs[smithIndex].work.activity==NpcActivity::Returning);

    auto rumor=Initial(); AdventureLife::Rumor(rumor);
    assert(AdventureLife::Count(rumor,"rumor")==1);
    rumor.player=AdventureLife::Find(rumor,"rumor")->position;
    assert(JourneySystem::Interact(rumor));
    AdventureLife::Update(rumor,.05f);
    assert(AdventureLife::Count(rumor,"rumors_completed")==1 && AdventureLife::Count(rumor,"village_trust")==1);
    const int rumorCoins=rumor.coins; AdventureLife::Update(rumor,.05f); assert(rumor.coins==rumorCoins);
    for (int i=0;i<3;++i) AdventureHistory::Discover(rumor,"test_discovery_"+std::to_string(i),rumor.player);
    AdventureLife::Milestone(rumor); assert(AdventureLife::Count(rumor,"discovery_rewards")==1);
    const int discoveryCoins=rumor.coins; AdventureLife::Milestone(rumor); assert(rumor.coins==discoveryCoins);

    auto elite=Initial(); elite.level=2; AdventureLife::Challenge(elite);
    const auto *enemy=AdventureLife::Find(elite,"elite_guard"); assert(enemy && enemy->health>0);
    elite.player=enemy->position; Vec2 where={}; int damage=0;
    assert(AdventureLife::Attack(elite,3,10000,where,damage) && damage>0);
    for (const char *id:{"elite_guard","expedition_guard"})
    {
        auto scenario=Initial();
        AdventureLife::Record(scenario,id)={scenario.player,1,1,false,true};
        assert(AdventureLife::Attack(scenario,3,10000,where,damage));
        assert(!AdventureLife::Find(scenario,id)->collected && AdventureLife::Enemies(scenario).size()==1);
        assert(AdventureHistory::TotalHunts(scenario)==1);
        assert(!AdventureLife::Attack(scenario,3,10000,where,damage));
        assert(AdventureHistory::TotalHunts(scenario)==1);
        GameState savedHistory;
        assert(SaveGame::Decode(SaveGame::Encode(scenario),scenario,savedHistory));
        assert(AdventureHistory::TotalHunts(savedHistory)==1);
        const auto corpse=AdventureLife::Enemy(scenario,id);
        assert(corpse.health==0 && BoarDeathFrames::Pose(corpse.deathTime)==3);
        assert(BoarDeathFrames::Pose(AdventureLife::Enemy(scenario,id).deathTime)==3);
    }
    elite.inventory.Add(ItemId::AncientCrystal,Inventory::MaxStack);
    const int noSpaceCoins=elite.coins; assert(AdventureLife::Interact(elite));
    assert(!AdventureLife::Find(elite,"elite_guard")->collected && elite.coins==noSpaceCoins);
    elite.inventory.Remove(ItemId::AncientCrystal); assert(AdventureLife::Interact(elite));
    assert(AdventureLife::Count(elite,"elites_completed")==1 && AdventureLife::Find(elite,"elite_guard")->collected);
    const int eliteCoins=elite.coins; AdventureLife::Interact(elite); assert(elite.coins==eliteCoins);

    auto battle=Initial(); battle.player=battle.fieldMonsters[0].home; battle.fieldMonsters.resize(1); battle.animals.clear();
    battle.fieldMonsters[0].monster.attackCooldown=99;
    GameManager manager(battle);
    for (int hit=0;hit<8;++hit)
    { manager.HandleCommand(GameCommand::Attack); for (int frame=0;frame<20;++frame) manager.UpdateGame(.05f); }
    assert(WeaponMastery::Hits(battle,0)==8 && WeaponMastery::Level(battle,0)==1);
    WeaponMastery::Choose(battle,0); battle.combo=2; battle.comboTime=1;
    assert(WeaponMastery::Bonus(battle,false)==1);
    battle.combo=0; assert(WeaponMastery::Bonus(battle,false)==0);
    auto growth=Initial(); growth.weaponStyle=2; growth.bowCrafted=true;
    for (int hit=0;hit<8;++hit) WeaponMastery::OnHit(growth,1);
    WeaponMastery::Choose(growth,2); growth.moving=false;
    assert(WeaponMastery::Bonus(growth,false)==1 && WeaponMastery::SkillCooldown(growth)==6);
    growth.moving=true; assert(WeaponMastery::Bonus(growth,false)==0);
    manager.HandleCommand(GameCommand::AdventureBook); const auto paused=battle.time; manager.UpdateElapsed(1);
    assert(battle.time==paused && battle.adventureOpen);
    assert(GameInput::OnKeyDown(battle,'[',false)==GameCommand::None); GameInput::OnKeyUp(battle,'[');
    assert(GameInput::OnKeyDown(battle,']',false)==GameCommand::None); GameInput::OnKeyUp(battle,']');
    assert(GameInput::OnKeyDown(battle,27,false)==GameCommand::AdventureBook); GameInput::OnKeyUp(battle,27);
    const auto zoom=battle.cameraZoom; GameInput::OnScroll(battle,-1);
    assert(battle.cameraZoom==zoom && battle.adventureScroll==1);
    manager.HandleCommand(GameCommand::SelectNext); assert(battle.adventurePage==1);
    manager.HandleCommand(GameCommand::AdventureBook); assert(!battle.adventureOpen);
    battle.inventoryOpen=true;
    assert(GameInput::OnKeyDown(battle,']',false)==GameCommand::SelectNext); GameInput::OnKeyUp(battle,']');
    battle.inventoryOpen=false;

    GameState restored; const auto encoded=SaveGame::Encode(donation);
    assert(SaveGame::Decode(encoded,donation,restored));
    assert(AdventureLife::Count(restored,"market_level")==1 && AdventureLife::Count(restored,"doran_friendship")==1);
    const auto growthSave=SaveGame::Encode(growth); assert(SaveGame::Decode(growthSave,growth,restored));
    assert(WeaponMastery::Selected(restored)==2 && WeaponMastery::Hits(restored,2)==8);
    const auto supportSave=SaveGame::Encode(support); assert(SaveGame::Decode(supportSave,support,restored));
    assert(AdventureLife::Count(restored,"friendship_2")==2);
    const int savedCoins=restored.coins; AdventureLife::Support(restored,0); assert(restored.coins==savedCoins);
    auto wealthy=Initial(); wealthy.coins=5000000; AdventureLife::Record(wealthy,"expedition").health=4;
    AdventureLife::Report(wealthy); assert(wealthy.coins==5000035);
    assert(WorldMonitor::Snapshot(donation).find("\"adventure\":{")!=std::string::npos);
    std::cout << "PASS: three expedition solutions, NPC autonomy, atomic rewards, market supply, rumors, elite challenge, discovery rewards, real-hit mastery, menu pause and persistent progress\n";
}
