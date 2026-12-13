// Run from SimpleGame; optionally pass a directory for actual renderer captures.
#include "stdafx.h"
#include "GlfwTestContext.h"
#include "GameManager.h"
#include "GameContent.h"
#include "WorldRenderer.h"
#include "Renderer.h"
#include "WeaponMotion.h"
#include <cmath>
#include <filesystem>
#include <iostream>
#include <stdexcept>

void Require(bool value, const char *message)
{
    if (!value) throw std::runtime_error(message);
}

int main(int argc, char **argv)
{
    const std::filesystem::path output = argc > 1 ? argv[1] : "";
    GlfwTestContext context(1280, 720, "Hero attack verification");
    if (!context.IsReady()) return 1;
    try
    {
        Renderer renderer(1280, 720);
        Require(renderer.IsInitialized(), "renderer initialization");
        WorldRenderer world(renderer);
        GameState state = CreateInitialGameState();
        GameManager game(state);
        const auto render = [&](int capture) {
            world.BeginFrame(state.time);
            world.RenderWorld(state);
            world.EndFrame(state.time);
            Require(glGetError() == GL_NO_ERROR, "OpenGL error");
            if (!output.empty() && capture >= 0)
                Require(renderer.SaveScreenshot((output / ("attack_"+std::to_string(capture)+".png")).wstring().c_str()), "capture failed");
        };
        for (int direction = 0; direction < 8; ++direction)
        {
            const float angle = direction * 3.14159265f / 4;
            state.facing = {-std::cos(angle), -std::sin(angle)};
            game.HandleCommand(GameCommand::Attack);
            Require(std::abs(state.attack-.32f) < .00001f, "attack did not start");
            game.BeginFrame(.02f);
            for (int frame = 0; frame < 8; ++frame)
            {
                Require(state.attack > 0, "attack ended early");
                const float remaining = state.attack;
                game.HandleCommand(GameCommand::Attack);
                Require(state.attack == remaining, "repeated input restarted attack");
                render(direction == 0 ? frame : -1);
                game.BeginFrame(.04f);
            }
            Require(state.attack == 0, "attack timer did not end");
            render(direction == 0 ? 8 : -1);
        }
        for (int style=1;style<=2;++style)
            for (int direction=0;direction<8;++direction)
                for (int phase=0;phase<6;++phase)
                {
                    const float angle=direction*3.14159265f/4;
                    state.weaponStyle=style; state.spearCrafted=state.bowCrafted=true;
                    state.facing={std::cos(angle),std::sin(angle)};
                    const float windup=WeaponMotion::Windup(style),duration=WeaponMotion::Duration(style);
                    state.attack=duration-(phase<3 ? windup*(phase+.1f)/3 : windup+(duration-windup)*(phase-3+.1f)/3);
                    render(-1);
                }
        state.attack=0; state.weaponStyle=0;
        state.facing = {-1, 0};
        state.moving = true;
        state.time = .125f;
        render(9);
        for (auto &animal:state.animals)
        {
            animal.position={state.player.x+(animal.column-2)*1.5f,state.player.z+3};
            animal.health=0; animal.deathTime=1; animal.collected=false;
        }
        state.quest=QuestStage::Trophy;
        for (const auto &definition:GameContent::Get().monsters)
            for (int direction=0;direction<8;++direction)
            {
                state.monster=MonsterSystem::Create(definition.second,{state.player.x+2,state.player.z});
                state.monster.health=0; state.monster.deathTime=1;
                const float angle=direction*3.14159265f/4;
                state.monster.animationFacing={std::cos(angle),std::sin(angle)};
                render(-1);
            }
        std::cout << "PASS: 96 spear/bow poses, five wildlife corpses and all monster deaths in eight directions\n";
        std::cout << "PASS: attack command, repeat guard, eight directions, timer completion, idle/walk recovery and OpenGL rendering\n";
    }
    catch (const std::exception &error)
    {
        std::cerr << error.what() << '\n';
        return 2;
    }
}
