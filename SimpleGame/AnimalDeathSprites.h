#pragma once
#include "Monster.h"
#include <cmath>

namespace AnimalDeathSprites
{
enum class Model { Boar, Predator, EcologyGuardian, Chatacabra };
inline Model MonsterModel(const MonsterState &monster)
{
    if (monster.definition.id=="ancient_guardian") return Model::Chatacabra;
    if (monster.definition.id=="forest_predator") return Model::Predator;
    if (MonsterSystem::IsEcologyGuardian(monster)) return Model::EcologyGuardian;
    return Model::Boar;
}
inline int Direction(Vec2 facing)
{
    const float x=facing.x-facing.z,y=(facing.x+facing.z)*.5f;
    return std::abs(x)>std::abs(y) ? (x<0 ? 1 : 2) : (y<0 ? 0 : 3);
}
struct Frame { int x,y,width,height; };
constexpr int Width=2172,Height=724;
// Measured alpha >= 128 bounds; the generated row has nonuniform gaps between bodies.
constexpr Frame Monsters[2][4]={
    {{102,184,331,389},{569,286,484,242},{1118,284,485,247},{1754,180,338,391}},
    {{54,251,393,322},{542,293,484,268},{1116,300,477,262},{1707,230,379,347}}
};
constexpr Frame Carcasses[3]={{36,198,630,326},{761,194,651,340},{1501,198,621,332}};
constexpr const wchar_t *Files[2]={
    L"./Assets/PixelArt/Investigation/forest-predator-death-v1.png",
    L"./Assets/PixelArt/Investigation/ecology-guardian-death-v1.png"
};
}
