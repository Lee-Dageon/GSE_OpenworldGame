#include "../SimpleGame/Bestiary.h"
#include "../SimpleGame/AdventureHistory.h"
#include "../SimpleGame/SaveGame.h"
#include <cassert>
#include <iostream>

namespace
{
bool Contains(const std::vector<std::wstring> &lines,const std::wstring &text)
{
    return std::any_of(lines.begin(),lines.end(),[&](const std::wstring &line){return line.find(text)!=std::wstring::npos;});
}
int Index(const std::string &id)
{
    const auto &entries=Bestiary::Entries();
    for (size_t i=0;i<entries.size();++i) if (entries[i].id==id) return static_cast<int>(i);
    assert(false); return -1;
}
}
int main()
{
    const auto &entries=Bestiary::Entries();
    assert(entries.size()==GameContent::Get().monsters.size()+8);
    auto state=CreateInitialGameState();
    const int guardian=Index("ancient_guardian"),deer=Index("animal_0");
    assert(!Bestiary::Known(state,"ancient_guardian"));
    assert(Contains(Bestiary::Lines(state,guardian),L"미발견 생물"));
    assert(!Contains(Bestiary::Lines(state,guardian),L"피해 2배"));
    assert(!Contains(Bestiary::Lines(state,deer),LootTable::Summary(LootTable::Animal(0))));

    state.quest=QuestStage::Hunt;
    state.monster=MonsterSystem::Create(GameContent::Get().monsters.at("ancient_guardian"),state.player);
    Bestiary::Observe(state);
    assert(Bestiary::Known(state,"ancient_guardian") && Bestiary::Count(state,"ancient_guardian")==0);
    assert(!Bestiary::WeaknessKnown(state,"ancient_guardian"));
    assert(!Contains(Bestiary::Lines(state,guardian),L"피해 2배"));
    state.monster.chatWeakTime=1;
    Bestiary::Observe(state);
    assert(Bestiary::WeaknessKnown(state,"ancient_guardian"));
    assert(Contains(Bestiary::Lines(state,guardian),L"피해 2배"));
    state.monster.chatWeakTime=0;
    Bestiary::Observe(state);
    assert(Bestiary::WeaknessKnown(state,"ancient_guardian"));

    auto distant=CreateInitialGameState(); distant.quest=QuestStage::Hunt;
    distant.monster=MonsterSystem::Create(GameContent::Get().monsters.at("ancient_guardian"),{distant.player.x+50,distant.player.z});
    distant.monster.chatWeakTime=1; Bestiary::Observe(distant);
    assert(!Bestiary::Known(distant,"ancient_guardian") && !Bestiary::WeaknessKnown(distant,"ancient_guardian"));

    for (const char *id:{"animal_0","elite_guard","expedition_guard","journey_wildlife"})
    {
        AdventureHistory::Hunt(state,id,state.player);
        assert(Bestiary::Count(state,id)==1 && Bestiary::Known(state,id));
    }
    assert(Contains(Bestiary::Lines(state,deer),LootTable::Summary(LootTable::Animal(0))));
    assert(entries[Index("elite_guard")].drops[static_cast<size_t>(ItemId::AncientCrystal)]==1);
    assert(std::all_of(entries[Index("expedition_guard")].drops.begin(),entries[Index("expedition_guard")].drops.end(),[](int value){return value==0;}));
    for (size_t i=0;i<entries.size();++i)
    {
        const auto lines=Bestiary::Lines(state,static_cast<int>(i));
        assert(lines.size()<=12 && Contains(lines,L"도감 "+std::to_wstring(i+1)+L" / "));
    }
    assert(Contains(Bestiary::Lines(state,-100),L"도감 1 / "));
    assert(Contains(Bestiary::Lines(state,10000),L"도감 "+std::to_wstring(entries.size())+L" / "));
    assert(entries[Index("storm_variant")].habitat.find(L"눈안개")!=std::wstring::npos);

    // Restore a valid noncombat state while keeping learned knowledge and old hunt counts.
    state.quest=QuestStage::Elder;
    state.monster=CreateInitialGameState().monster;
    GameState restored;
    assert(SaveGame::Decode(SaveGame::Encode(state),state,restored));
    assert(Bestiary::WeaknessKnown(restored,"ancient_guardian") && Bestiary::Count(restored,"elite_guard")==1);
    assert(Bestiary::Count(restored,"animal_0")==1 && Bestiary::Known(restored,"animal_0"));
    std::cout<<"PASS: bestiary encounters, hidden knowledge, real rewards, complete selection and persistent history\n";
}
