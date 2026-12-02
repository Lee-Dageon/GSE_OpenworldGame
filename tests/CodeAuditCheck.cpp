// Source only. Build/run only when explicitly authorized.
#include "../SimpleGame/GameManager.h"
#include "../SimpleGame/WorldStreaming.h"
#include "../SimpleGame/EcologySystem.h"
#include "../SimpleGame/AdventureHistory.h"
#include "../SimpleGame/NpcSystem.h"
#include "../SimpleGame/QuestSystem.h"
#include "../SimpleGame/AdventureEvents.h"
#include "../SimpleGame/SaveGame.h"
#include <algorithm>
#include <cassert>
#include <cmath>
#include <iostream>
#include <limits>
#include <type_traits>

int main()
{
    static_assert(std::is_same<decltype(GameState{}.lastTime),std::uint64_t>::value,"64-bit frame clock");
    auto one=CreateInitialGameState(); one.fieldMonsters.clear(); one.animals.clear();
    one.player={100,-100}; one.keys['w']=true;
    auto many=one;
    GameManager slow(one),fast(many);
    slow.UpdateElapsed(1);
    for (int i=0;i<20;++i) fast.UpdateElapsed(.05f);
    assert(std::abs(one.time-many.time)<.001f);
    assert(std::hypot(one.player.x-many.player.x,one.player.z-many.player.z)<.001f);
    const float before=one.time;
    slow.UpdateElapsed(3); slow.UpdateElapsed(0);
    assert(std::abs(one.time-before-3)<.001f);
    const float valid=one.time;
    slow.UpdateElapsed(-1); slow.UpdateElapsed(std::numeric_limits<float>::quiet_NaN());
    assert(one.time==valid);
    one.inventoryOpen=true; const float paused=one.time;
    slow.UpdateElapsed(2); one.inventoryOpen=false; slow.UpdateElapsed(0);
    assert(one.time==paused);
    slow.UpdateElapsed(3); const float menuTime=one.time;
    slow.HandleCommand(GameCommand::ToggleInventory);
    slow.HandleCommand(GameCommand::ToggleInventory);
    slow.UpdateElapsed(0); assert(one.time==menuTime);

    auto stream=CreateInitialGameState(); stream.player={0,0};
    WorldStreaming::Update(stream); const int loads=stream.chunkLoads;
    stream.npcs[0].position={65,0}; WorldStreaming::Update(stream);
    const auto active=WorldStreaming::Indices(stream,0);
    assert(std::count(active.begin(),active.end(),0)==1 && stream.chunkLoads==loads);
    assert(std::any_of(stream.loadedChunks.at({1,0}).objects.begin(),stream.loadedChunks.at({1,0}).objects.end(),
        [](const ChunkObject &o){return o.kind==0 && o.index==0;}));
    stream.fieldMonsters[0].home={500,500};
    stream.fieldMonsters[0].monster.position={65,0}; WorldStreaming::Update(stream);
    const auto movingFields=WorldStreaming::Indices(stream,3);
    assert(std::count(movingFields.begin(),movingFields.end(),0)==1);
    stream.loadedChunks.clear(); WorldStreaming::Update(stream);
    assert(stream.loadedChunks.size()==9); // Reconstruct even when the center key is unchanged.
    stream.player={500,500}; WorldStreaming::Update(stream);
    assert(stream.loadedChunks.size()==9 && !stream.loadedChunks.count({0,0}));
    const auto away=WorldStreaming::Indices(stream,0);
    assert(std::find(away.begin(),away.end(),0)==away.end() && stream.npcs[0].position.x==65);

    auto saved=CreateInitialGameState();
    auto &winner=saved.fieldMonsters[0]; auto &loser=saved.fieldMonsters[4];
    winner.monster.position={100,-100}; loser.home=loser.monster.position={104,-100}; loser.monster.health=0;
    assert(EcologySystem::Claim(saved,winner,loser)); assert(winner.home.x==104);
    AdventureHistory::Hunt(saved,"forest_boar",winner.monster.position);
    AdventureHistory::Hunt(saved,"forest_boar",winner.monster.position);
    AdventureHistory::Discover(saved,"forest_tracks",{110,220});
    AdventureHistory::Discover(saved,"forest_tracks",{110,220});
    GameState loaded;
    assert(SaveGame::Decode(SaveGame::Encode(saved),saved,loaded));
    assert(AdventureHistory::TotalHunts(loaded)==2 && AdventureHistory::Discoveries(loaded)==1);
    loaded.player=loaded.fieldMonsters[0].monster.position;
    EcologySystem::Habitat(loaded,loaded.fieldMonsters[0],0,1);
    assert(loaded.fieldMonsters[0].home.x==104);
    assert(loaded.regionProgress.at("journey_routes").objects.at("eco_village_watch_01").timer==179);

    auto scout=CreateInitialGameState(); assert(StorySystem::DebugEnterStep(scout,"rescue_scout"));
    scout.inventory.stacks[static_cast<size_t>(ItemId::Herb)]=0;
    scout.inventory.stacks[static_cast<size_t>(ItemId::Potion)]=0;
    StorySystem::Interact(scout); assert(!scout.escorts[1].following);
    scout.inventory.Add(ItemId::Herb);
    StorySystem::Interact(scout); assert(scout.escorts[1].following && scout.inventory.Count(ItemId::Herb)==0);
    StorySystem::Interact(scout); assert(scout.inventory.Count(ItemId::Herb)==0);
    assert(scout.regionProgress.at("discoveries").objects.count("treated_scout"));
    assert(SaveGame::Decode(SaveGame::Encode(scout),scout,loaded));
    loaded.inventory.Add(ItemId::Herb); StorySystem::Interact(loaded);
    assert(loaded.escorts[1].following && loaded.inventory.Count(ItemId::Herb)==1);
    auto potion=CreateInitialGameState(); assert(StorySystem::DebugEnterStep(potion,"rescue_scout"));
    potion.inventory.stacks[static_cast<size_t>(ItemId::Herb)]=0;
    potion.inventory.stacks[static_cast<size_t>(ItemId::Potion)]=1;
    StorySystem::Interact(potion); assert(potion.escorts[1].following && potion.inventory.Count(ItemId::Potion)==0);

    auto village=CreateInitialGameState();
    for (bool unlocked:{false,true}) for (bool disabled:{false,true})
    {
        village.armorRecipeUnlocked=unlocked; village.ruinDeviceDisabled=disabled;
        for (int index:{4,5,20})
        {
            auto &npc=village.npcs[index]; npc.conversations=0;
            const auto first=NpcSystem::Interact(village,npc),second=NpcSystem::Interact(village,npc);
            assert(first!=second && NpcSystem::Interact(village,npc)==first);
        }
    }
    auto discovery=CreateInitialGameState(); discovery.quest=QuestStage::Tracks; discovery.player=discovery.world.tracks;
    assert(QuestSystem::TryInteract(discovery,discovery.world.elder,discovery.world.tracks,discovery.world.herb)==
        QuestSystem::InteractionResult::TracksInvestigated);
    assert(discovery.regionProgress.at("discoveries").objects.count("tutorial_tracks"));
    AdventureEvents::StartTracking(discovery);
    for (int i=0;i<3;++i)
    {
        discovery.player=AdventureEvents::TrackSites[i]; assert(AdventureEvents::Interact(discovery));
        assert(discovery.regionProgress.at("discoveries").objects.count("tracking_"+std::to_string(i)));
    }
    std::cout<<"PASS: elapsed time, chunks, territory/history save, treatment and alternating dialogue\n";
}
