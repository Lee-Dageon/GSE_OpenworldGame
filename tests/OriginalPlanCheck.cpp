#include "../SimpleGame/Actor.h"
#include "../SimpleGame/EcologySystem.h"
#include "../SimpleGame/RegionalEquipment.h"
#include "../SimpleGame/StorySystem.h"
#include "../SimpleGame/SaveGame.h"
#include "../SimpleGame/LootTable.h"
#include <cassert>
#include <memory>
#include <iostream>
int main()
{
    Actor root; root.SetLocalPosition({1,2,3});
    auto child=std::make_unique<Actor>(); child->SetLocalPosition({4,5,6});
    auto *node=root.AddChild(std::move(child));
    assert(node->GetWorldPosition().y==9 && node->GetWorldPosition().z==7);
    auto low=WorldLayout::Project({0,0,0},{0,0,0});
    auto high=WorldLayout::Project({0,0,2},{0,0,0});
    assert(high.x==low.x && high.z>low.z);
    auto s=CreateInitialGameState(); const int defense=s.defense;
    RegionalEquipment::Grant(s); RegionalEquipment::Grant(s);
    assert(s.defense==defense+2 && RegionalEquipment::Equipped(s));
    RegionalEquipment::Toggle(s); assert(s.defense==defense);
    RegionalEquipment::Toggle(s); assert(s.defense==defense+2);
    GameState restored; assert(SaveGame::Decode(SaveGame::Encode(s),s,restored));
    assert(RegionalEquipment::Equipped(restored) && restored.defense==s.defense);
    auto legacy=CreateInitialGameState(); legacy.defense+=2;
    legacy.regionProgress["frost_reach"].stepId="frost_report";
    RegionalEquipment::RestoreLegacy(legacy); assert(legacy.defense==2);
    assert(RegionalEquipment::Equipped(legacy));
    assert(LootTable::Monster(GameContent::Get().monsters.at("forest_predator"))[static_cast<size_t>(ItemId::AncientCrystal)]==1);
    auto hunt=CreateInitialGameState(),evacuate=CreateInitialGameState();
    assert(StorySystem::DebugEnterStep(hunt,"migration_decision"));
    assert(StorySystem::DebugEnterStep(evacuate,"migration_decision"));
    StorySystem::Choose(hunt,1); StorySystem::Choose(evacuate,2);
    assert(hunt.npcs[1].health<evacuate.npcs[1].health);
    auto old=CreateInitialGameState();
    assert(StorySystem::SetProgressById(old,"unfamiliar","first_armor"));
    old.hunterArmorCrafted=true; StorySystem::Update(old,0);
    assert(StorySystem::Current(old)->id=="forest_travel");
    auto fresh=CreateInitialGameState(); assert(StorySystem::DebugEnterStep(fresh,"first_armor"));
    fresh.hunterArmorCrafted=true; StorySystem::Update(fresh,0);
    assert(StorySystem::Current(fresh)->id=="border_hunt");
    auto ecology=CreateInitialGameState(); ecology.player={-800,-800}; ecology.weather=3;
    int migrations=0;
    for (size_t i=0;i<ecology.fieldMonsters.size();++i)
    {
        auto &field=ecology.fieldMonsters[i]; EcologySystem::Habitat(ecology,field,i);
        if (Navigation::Distance(field.home,GameContent::Get().map.encounters[i].position)>.1f)
        {
            ++migrations;
            const auto &record=ecology.regionProgress["journey_routes"].objects["eco_"+GameContent::Get().map.encounters[i].id];
            assert(record.collected && Navigation::Distance(record.position,field.home)==0);
        }
    }
    assert(migrations>0);
    auto rival=CreateInitialGameState(); rival.fieldMonsters.resize(2);
    rival.fieldMonsters[0].monster=MonsterSystem::Create(GameContent::Get().monsters.at("forest_boar"),{100,-100});
    rival.fieldMonsters[1].monster=MonsterSystem::Create(GameContent::Get().monsters.at("forest_predator"),{104,-100});
    assert(EcologySystem::Rival(rival,rival.fieldMonsters[0])==&rival.fieldMonsters[1]);
    std::cout<<"PASS: XYZ hierarchy/projection, regional equipment/save/legacy, fragment, consequences and story order\n";
}
