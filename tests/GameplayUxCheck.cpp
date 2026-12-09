#include "../SimpleGame/GameManager.h"
#include "../SimpleGame/AdventureLife.h"
#include "../SimpleGame/SaveGame.h"
#include <cassert>
#include <iostream>

namespace
{
void Press(GameState &s,GameManager &game,unsigned char key,bool shift=false)
{ game.HandleCommand(GameInput::OnKeyDown(s,key,shift)); GameInput::OnKeyUp(s,key); }
}
int main()
{
    // Merely standing near a worker must not freeze mining or invent a conversation.
    auto workers=CreateInitialGameState(); auto &npc=workers.npcs[5];
    const int ore=static_cast<int>(std::find_if(workers.gatherNodes.begin(),workers.gatherNodes.end(),
        [](const GatherNodeState &n){return HarvestSystem::IsOre(n.kind);})-workers.gatherNodes.begin());
    assert(ore<static_cast<int>(workers.gatherNodes.size()));
    npc.position=npc.home=workers.gatherNodes[ore].position; npc.wanderSeed=1;
    npc.work.target=ore; npc.work.task=0; workers.player=npc.position;
    for (int i=0;i<65;++i) NpcActivities::UpdateOne(workers,5,.05f);
    assert(npc.work.mined==1 && !npc.work.talking);
    NpcSystem::Interact(workers,npc);
    const auto before=npc.position; NpcActivities::UpdateOne(workers,5,.05f);
    assert(npc.work.talking && !npc.moving && Navigation::Distance(before,npc.position)==0);
    for (int i=0;i<65;++i) NpcActivities::UpdateOne(workers,5,.05f);
    assert(!npc.work.talking && npc.work.conversationTime==0);
    NpcSystem::Interact(workers,npc); workers.player={900,0}; NpcActivities::UpdateOne(workers,5,.05f);
    assert(!npc.work.talking && npc.work.conversationTime==0);
    GameState loaded; assert(SaveGame::Decode(SaveGame::Encode(workers),workers,loaded));
    assert(loaded.npcs[5].work.conversationTime==0);

    // Holding E advances only once; another keydown without keyup is ignored.
    auto dialogue=CreateInitialGameState(); assert(StorySystem::DebugEnterStep(dialogue,"second_report"));
    dialogue.player=dialogue.world.elder; GameManager game(dialogue); const int step=dialogue.storyStep;
    game.HandleCommand(GameInput::OnKeyDown(dialogue,'e',false)); assert(dialogue.storyStep==step+1);
    game.HandleCommand(GameInput::OnKeyDown(dialogue,'e',false)); assert(dialogue.storyStep==step+1);
    GameInput::OnKeyUp(dialogue,'e'); Press(dialogue,game,'e'); assert(dialogue.storyStep==step+2);

    auto travel=CreateInitialGameState(); GameManager trips(travel); travel.player=travel.world.elder;
    const auto origin=travel.player; Press(travel,trips,'v'); assert(Navigation::Distance(origin,travel.player)==0);
    const JourneySystem::Site *camp=nullptr;
    for (const auto &site:JourneySystem::Sites()) if (site.kind==5) { camp=&site; break; }
    assert(camp); JourneySystem::Record(travel,camp->id).collected=true;
    Press(travel,trips,'e',true);
    assert(Navigation::Distance(origin,travel.player)==0 && travel.quest==QuestStage::Tracks);
    Press(travel,trips,'v'); assert(Navigation::Distance(travel.player,camp->position)==0);
    Press(travel,trips,'e',true); assert(Navigation::Distance(travel.player,camp->position)==0);
    Press(travel,trips,'v'); assert(Navigation::Distance(travel.player,travel.world.elder)==0);
    travel.inventoryOpen=true;
    assert(GameInput::OnKeyDown(travel,'v',false)==GameCommand::WithdrawItem); GameInput::OnKeyUp(travel,'v');
    trips.HandleCommand(GameCommand::FastTravel); assert(Navigation::Distance(travel.player,origin)==0);
    travel.inventoryOpen=false; travel.adventureOpen=true;
    Press(travel,trips,'v'); assert(Navigation::Distance(travel.player,origin)==0); travel.adventureOpen=false;
    assert(JourneySystem::Hint(travel) && std::wstring(JourneySystem::Hint(travel)).find(L"V")!=std::wstring::npos);

    // NPCs outside a danger circle take a safe detour, and never cross it between samples.
    auto disaster=CreateInitialGameState(); const Vec2 center={200,-200},start={170,-200},goal={230,-200};
    assert(NaturalDisasters::Start(disaster,NaturalDisasters::Earthquake,center));
    auto &worker=disaster.npcs[1]; worker.position=start; worker.target=start; worker.wanderSeed=1;
    bool reached=false;
    for (int i=0;i<2000 && !reached;++i)
    {
        const auto previous=worker.position; reached=NpcActivities::Travel(disaster,worker,goal,.05f);
        assert(!NaturalDisasters::Unsafe(disaster,worker.position));
        assert(!NaturalDisasters::CrossesDanger(disaster,previous,worker.position));
        assert(WorldLayout::CanTravel(disaster.world,previous,worker.position,.12f));
    }
    assert(reached);
    worker.position={220,-200}; worker.target=worker.position; worker.work.route={};
    for (int i=0;i<200;++i) NaturalDisasters::Evacuate(disaster,.05f);
    assert(worker.work.evacuating && worker.work.activity==NpcActivity::Sheltered);
    assert(!NaturalDisasters::Unsafe(disaster,worker.position));
    NaturalDisasters::Finish(disaster); assert(!worker.work.evacuating);

    auto island=CreateInitialGameState(); NaturalDisasters::Start(island,NaturalDisasters::Drought,island.world.elder);
    auto &returning=island.npcs[1]; returning.position={-60,-60}; returning.home=island.world.spawn;
    returning.work.activity=NpcActivity::Returning; returning.work.target=-1;
    const auto outside=returning.position; NaturalDisasters::Evacuate(island,.05f);
    assert(returning.work.evacuating && returning.work.activity==NpcActivity::Sheltered);
    assert(Navigation::Distance(returning.position,outside)==0);
    NaturalDisasters::Record(island,"state").health=NaturalDisasters::Recovery;
    NaturalDisasters::Evacuate(island,.05f); assert(!returning.work.evacuating);
    std::cout << "PASS: explicit timed conversations, held-E gate, sprint-safe dialogue, dedicated travel, inventory controls, disaster detour and safe waiting\n";
}
