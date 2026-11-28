#include "../SimpleGame/CombatSkills.h"
#include "../SimpleGame/RepeatRescueSystem.h"
#include "../SimpleGame/GameManager.h"
#include "../SimpleGame/PlayerController.h"
#include "../SimpleGame/SaveGame.h"
#include "../SimpleGame/LivingWorld.h"
#include "../SimpleGame/AdventureEvents.h"
#include <cassert>
#include <iostream>

int main()
{
    for (int style=0;style<3;++style)
    {
        auto s=CreateInitialGameState(); s.fieldMonsters.clear(); s.animals.clear();
        s.player={100,-100}; s.quest=QuestStage::Hunt;
        s.attackPower=20; s.weaponStyle=style; s.spearCrafted=s.bowCrafted=true;
        s.monster=MonsterSystem::Create(GameContent::Get().monsters.at("forest_predator"),{101,-100});
        GameManager game(s); const int health=s.monster.health;
        game.HandleCommand(GameCommand::UseSkill);
        assert(CombatSkills::Cooldown(s)==8);
        if (style)
        {
            assert(s.attackPending && s.monster.health==health);
            s.inventoryOpen=true; game.UpdateGame(1); s.inventoryOpen=false;
            assert(CombatSkills::Cooldown(s)==8 && s.monster.health==health);
            game.UpdateGame(WeaponMotion::Windup(style)+.01f);
        }
        assert(!s.skillAttack && !s.attackPending && s.monster.health==health-20);
        const int after=s.monster.health;
        game.HandleCommand(GameCommand::UseSkill);
        assert(s.monster.health==after); // No duplicate release during cooldown.
    }
    auto s=CreateInitialGameState();
    s.hunterBladeCrafted=true; InventoryActions::Equip(s,true,0);
    assert(CombatSkills::Start(s) && CombatSkills::Cooldown(s)==4);
    s.keys['w']=true;
    s.attack=0; s.attackPending=false;
    assert(PlayerController::StartDodge(s) && !s.skillAttack); // Cancelling never leaks skill power.
    s.keys.fill(false); s.dodge=0;
    CombatSkills::Update(s,1);
    GameState restored;
    assert(SaveGame::Decode(SaveGame::Encode(s),s,restored));
    assert(CombatSkills::Cooldown(restored)==3 && !restored.skillAttack);
    restored.inventoryOpen=true;
    assert(!CombatSkills::Start(restored));
    assert(GameInput::OnKeyDown(restored,'u',false)==GameCommand::UseSkill);
    assert(GameInput::OnKeyDown(restored,'u',false)==GameCommand::None);

    auto normal=CreateInitialGameState(); normal.player={100,-100}; normal.keys['w']=true;
    auto light=normal; light.equippedArmor=0;
    PlayerController::UpdateMovement(normal,.1f); PlayerController::UpdateMovement(light,.1f);
    assert(std::abs(Navigation::Distance(light.player,{100,-100})/
        Navigation::Distance(normal.player,{100,-100})-1.12f)<.001f);
    normal.player=light.player={100,-100}; normal.sprint=light.sprint=true;
    PlayerController::UpdateMovement(normal,.1f); PlayerController::UpdateMovement(light,.1f);
    assert(Navigation::Distance(normal.player,light.player)<.001f); // Sprint remains unchanged.
    normal.player=light.player={100,-100}; normal.horse.mounted=light.horse.mounted=true;
    PlayerController::UpdateMovement(normal,.1f); PlayerController::UpdateMovement(light,.1f);
    assert(Navigation::Distance(normal.player,light.player)<.001f); // Riding remains unchanged.

    auto rescue=CreateInitialGameState();
    LivingWorld::Accept(rescue);
    assert(RepeatRescueSystem::Active(rescue));
    rescue.player=RepeatRescueSystem::Find(rescue)->position;
    assert(RepeatRescueSystem::Interact(rescue));
    assert(RepeatRescueSystem::Find(rescue)->health==2);
    assert(SaveGame::Decode(SaveGame::Encode(rescue),rescue,restored));
    assert(RepeatRescueSystem::Find(restored)->health==2 && restored.repeatRescueRoute.points.empty());
    const auto before=RepeatRescueSystem::Find(rescue)->position;
    rescue.player.x-=2;
    RepeatRescueSystem::Update(rescue,1); // Existing nearby beasts stop the escort.
    assert(Navigation::Distance(before,RepeatRescueSystem::Find(rescue)->position)==0);
    for (auto &enemy:rescue.fieldMonsters) enemy.monster.health=0;
    RepeatRescueSystem::Update(rescue,.25f);
    assert(Navigation::Distance(before,RepeatRescueSystem::Find(rescue)->position)>0);
    assert(Navigation::Distance(before,RepeatRescueSystem::Find(rescue)->position)<=.801f);
    rescue.regionProgress["journey_routes"].objects["repeat_rescue"].position=rescue.world.elder;
    rescue.player=rescue.world.elder;
    RepeatRescueSystem::Update(rescue,.1f);
    assert(rescue.contracts[3].progress==1 && !RepeatRescueSystem::Active(rescue));
    assert(rescue.rescuedSurvivors==0); // Does not change main-story rescue prerequisites.
    LivingWorld::Report(rescue); const int coins=rescue.coins;
    LivingWorld::Report(rescue); assert(rescue.coins==coins);
    LivingWorld::Accept(rescue);
    assert(RepeatRescueSystem::Active(rescue) && rescue.contracts[3].progress==0);
    assert(RepeatRescueSystem::Find(rescue)->health==1);
    auto aftermath=CreateInitialGameState(); aftermath.player=aftermath.world.elder;
    aftermath.regionProgress["frost_reach"].finished=true;
    AdventureEvents::Update(aftermath,0);
    assert(aftermath.worldEventStage==1);
    assert(aftermath.regionProgress["journey_routes"].objects["frost_return"].collected);
    aftermath.worldEventStage=0;
    AdventureEvents::Update(aftermath,0);
    assert(aftermath.worldEventStage==0); // The region-return event cannot be replayed by walking in again.
    std::cout << "PASS: three weapon skills, cooldown save, cancellation, light armor, repeat rescue and reward replay\n";
}
