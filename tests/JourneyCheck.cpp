#include "../SimpleGame/JourneySystem.h"
#include "../SimpleGame/SaveGame.h"
#include <cassert>
#include <iostream>
int main()
{
    const auto fractions=JourneySystem::Fractions("south_travel",8);
    assert(fractions==JourneySystem::Fractions("south_travel",8));
    assert(fractions!=JourneySystem::Fractions("forest_travel",8));
    for (size_t i=1;i<fractions.size();++i)
    {
        const float gap=(fractions[i]-fractions[i-1])*8;
        assert(gap>=.7f && gap<=1.3f);
    }
    auto s=CreateInitialGameState(); s.endingChoice=1; s.storyFinished=true;
    s.storyStep=static_cast<int>(GameContent::Get().story.steps.size()); s.quest=QuestStage::Complete;
    std::set<std::string> ids; std::set<int> kinds;
    for (const auto &site:JourneySystem::Sites())
    {
        assert(ids.insert(site.id).second && site.id.size()<48);
        assert(WorldLayout::CanMove(s.world,site.position,site.position,.22f));
        kinds.insert(site.kind);
        bool isolated=true;
        for (const auto &other:JourneySystem::Sites()) if (other.id!=site.id && std::hypot(other.position.x-site.position.x,other.position.z-site.position.z)<4.6f) isolated=false;
        if (isolated && (site.kind==1 || site.kind==6))
        {
            s.player=site.position; s.inventory.stacks.fill(0); s.inventory.Add(ItemId::Herb,5);
            const int before=s.coins;
            assert(JourneySystem::Interact(s)); assert(JourneySystem::Done(s,site.id));
            const int after=s.coins; assert(after==before+15);
            JourneySystem::Interact(s); assert(s.coins==after);
        }
        if (isolated && site.kind==2)
        {
            s.player=site.position; s.sprint=true; JourneySystem::Interact(s);
            assert(!JourneySystem::Find(s,site.id) || !JourneySystem::Find(s,site.id)->rewarded);
            s.sprint=false; JourneySystem::BeginFight(s,site);
            auto &enemy=JourneySystem::Record(s,site.id+"_enemy_0");
            const int hp=enemy.health; JourneySystem::BeginFight(s,site); assert(enemy.health==hp);
        }
    }
    assert(kinds.size()==7 && !ids.empty());
    GameState loaded; assert(SaveGame::Decode(SaveGame::Encode(s),s,loaded));
    assert(loaded.regionProgress.at("journey_routes").objects.size()==s.regionProgress.at("journey_routes").objects.size());
    std::cout << "PASS: journey placement/types, optional routes, rewards once and v3 persistent records\n";
}
