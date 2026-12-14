#include "stdafx.h"
#include "GameConstants.h"
#include "RollAnimation.h"
#include "JourneySystem.h"
#include "WeaponMotion.h"
#include "NpcSystem.h"
#include "AdventureLife.h"
#include "WorldRenderer.h"

#include <GL/glew.h>
#include "Renderer.h"
#include "WorldLayout.h"
#include "StorySystem.h"
#include "PixelNpcFrames.h"
#include "NpcRosterFrames.h"
#include "PixelAnimalFrames.h"
#include "Chapter1BoarAnimation.h"
#include "DamageFeedback.h"
#include "SearchSpriteFrames.h"
#include "PixelPropFrames.h"
#include "ChatacabraFrames.h"
#include "PixelGeneralFrames.h"
#include "HorseSpriteFrames.h"
#include "InvestigationSprites.h"
#include "WorldStreaming.h"
#include "RegionSystem.h"
#include "BoarDeathFrames.h"
#include "AnimalDeathSprites.h"
#include "WeaponSpriteFrames.h"
#include "ChatacabraHDFrames.h"
#include "AnimalHitFrames.h"
#include "BossIntro.h"
#include "HarvestSystem.h"
#include "WorldBiomes.h"
#include "DesertPropFrames.h"
#include "TerrainPropFrames.h"
#include "DesertAnimalFrames.h"
#include "WildlifeSystem.h"
#include "RepeatRescueSystem.h"
#include "PrologueSystem.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>

namespace
{
constexpr float Pi = 3.14159265f;
constexpr float TileWidth = 64.0f;
constexpr float TileHeight = 32.0f;
constexpr float WorldScale = GameConstants::World::Scale;
constexpr float GroundDotSize = 2.0f;
constexpr int GroundChunkDots = 48;
constexpr float GroundChunkSize = GroundDotSize * GroundChunkDots;
constexpr float HumanPivotY = .19070485f;
constexpr float AnimalPivotY = .2720983f;
const GameContent::MapDefinition &Map() { return GameContent::Get().map; }

void ApplyLocalLight(Renderer &renderer, Vec2 position, float time)
{
    float strength = 0;
    for (size_t index = 0; index < Map().campfires.size(); ++index)
    {
        const float x = position.x - Map().campfires[index].position.x, z = position.z - Map().campfires[index].position.z;
        const float falloff = std::max(0.0f, 1.0f - std::sqrt(x*x + z*z) / 4.5f);
        strength += falloff * falloff * (.94f + .06f * std::sin(time * 6 + static_cast<float>(index)));
    }
    renderer.SetLocalLight(strength * .90f, strength * .28f, strength * .055f);
}

unsigned int LoadFantasyTexture(Renderer &renderer, const wchar_t *name)
{
    const std::wstring fantasyPath = std::wstring(L"./Assets/Textures/Fantasy/") + name;
    const unsigned int texture = renderer.LoadTexture(fantasyPath.c_str());
    return texture != 0 ? texture : renderer.LoadTexture((std::wstring(L"./Assets/Textures/") + name).c_str());
}

// Local screen geometry keeps the existing quarter-view world projection.
void DrawBlock(Renderer &renderer, float x, float y, float width, float height,
               float red, float green, float blue)
{
    renderer.DrawEffectRect(x, y, width, height, 0, red, green, blue, 1, 4);
}

void DrawCanopy(Renderer &renderer, float x, float y, float width, float height,
                float red, float green, float blue)
{
    renderer.DrawEffectRect(x, y, width, height, 0, red, green, blue, 1, 5);
}

float Distance(Vec2 first, Vec2 second)
{
    const float x = first.x - second.x;
    const float z = first.z - second.z;
    return std::sqrt(x * x + z * z);
}

float DistanceToSegment(Vec2 position, Vec2 start, Vec2 end)
{
    const float dx = end.x - start.x;
    const float dz = end.z - start.z;
    const float lengthSquared = std::max(.0001f, dx * dx + dz * dz);
    const float progress = std::max(0.0f, std::min(1.0f, ((position.x - start.x) * dx + (position.z - start.z) * dz) /
                                                        lengthSquared));
    return Distance(position, {start.x + dx * progress, start.z + dz * progress});
}

float RoadDistance(Vec2 position)
{
    const auto mainRoadX = [](float z) { return 3.5f * std::sin(z * .065f); };
    const float roadZ = std::max(-55.0f, std::min(65.0f, position.z));
    const float mainWidth = 1.55f + .22f * std::cos(roadZ * .11f);
    float distance = Distance(position, {mainRoadX(roadZ), roadZ}) - mainWidth;

    // Each lane leaves the main road at a different point and narrows toward its front door.
    for (const auto &house : Map().houses)
    {
        const Vec2 start = {mainRoadX(house.junction), house.junction};
        const Vec2 door = {house.position.x + .78f, house.position.z - .28f};
        const float taper = std::max(0.0f, std::min(1.0f, Distance(position, door) / std::max(.01f, Distance(start, door))));
        const float width = .48f + .44f * taper;
        distance = std::min(distance, DistanceToSegment(position, start, house.roadBend) - width);
        distance = std::min(distance, DistanceToSegment(position, house.roadBend, door) - width);
    }

    const float plazaX = (position.x - Map().noticeBoard.x) / 3.4f;
    const float plazaZ = (position.z - (Map().noticeBoard.z - 2.0f)) / 2.6f;
    const float plaza = (std::sqrt(plazaX * plazaX + plazaZ * plazaZ) - 1.0f) * 2.6f;
    return std::min(distance, plaza);
}
}

WorldRenderer::WorldRenderer(Renderer &renderer) : m_Renderer(renderer)
{
    m_TreeTexture = m_Renderer.LoadTexture(L"./Assets/PixelArt/World/tree-v1.png");
    m_PixelTree = m_TreeTexture != 0;
    if (m_PixelTree)
        m_TreePivotY = .09344f;
    else
    {
        m_TreeTexture = m_Renderer.LoadTexture(L"./Assets/Textures/Fantasy/tree.png");
        if (m_TreeTexture != 0)
            m_TreePivotY = .18508148f;
        else
            m_TreeTexture = m_Renderer.LoadTexture(L"./Assets/Textures/tree.png");
    }
    m_TerrainTexture = m_Renderer.LoadTexture(L"./Assets/PixelArt/World/terrain-v1.png");
    m_PixelTerrain = m_TerrainTexture != 0;
    if (!m_PixelTerrain)
        m_TerrainTexture = LoadFantasyTexture(m_Renderer, L"terrain_atlas.png");
    m_HumanTexture = m_Renderer.LoadTexture(L"./Assets/Frontier/Textures/human_atlas.png");
    if (m_HumanTexture == 0)
        m_HumanTexture = LoadFantasyTexture(m_Renderer, L"human_atlas.png");
    m_BoarTexture = LoadFantasyTexture(m_Renderer, L"boar_atlas.png");
    m_DeerTexture = LoadFantasyTexture(m_Renderer, L"deer_atlas.png");
    m_SheepTexture = LoadFantasyTexture(m_Renderer, L"sheep_atlas.png");
    m_PixelAnimalTextures[0] = m_Renderer.LoadTexture(L"./Assets/PixelArt/Animals/deer-walk-v1.png");
    m_PixelAnimalTextures[1] = m_Renderer.LoadTexture(L"./Assets/PixelArt/Animals/boar-walk-v1.png");
    m_PixelAnimalTextures[2] = m_Renderer.LoadTexture(L"./Assets/PixelArt/Animals/sheep-walk-v1.png");
    m_HouseTexture = m_Renderer.LoadTexture(L"./Assets/PixelArt/World/house-v1.png");
    const bool pixelHouse = m_HouseTexture != 0;
    if (pixelHouse)
        m_HousePivotY = .10f;
    else
        m_HouseTexture = m_Renderer.LoadTexture(L"./Assets/Textures/Fantasy/house.png");
    m_PropsTexture = m_Renderer.LoadTexture(L"./Assets/Frontier/Textures/props_atlas.png");
    m_SceneryTexture = m_Renderer.LoadTexture(L"./Assets/Frontier/Textures/scenery_atlas.png");
    m_PlayerTexture = m_Renderer.LoadTexture(L"./Assets/PixelArt/Characters/hero-walk-v1.png");
    m_PrologueKnockdownTexture = m_Renderer.LoadTexture(L"./Assets/PixelArt/Characters/hero-knockdown-v1.png");
    m_PrologueEquipmentTexture = m_Renderer.LoadTexture(L"./Assets/PixelArt/Props/expedition-steel-kit-v1.png");
    m_GeneralWalkTexture = m_Renderer.LoadTexture(L"./Assets/PixelArt/Characters/hero-general-walk-v2.png");
    m_GeneralRunTexture = m_Renderer.LoadTexture(L"./Assets/PixelArt/Characters/hero-general-v3.png");
    m_GeneralAttackTexture = m_Renderer.LoadTexture(L"./Assets/PixelArt/Characters/hero-general-attack-v1.png");
    m_WeaponAttackTextures[0]=m_Renderer.LoadTexture(L"./Assets/PixelArt/Characters/hero-general-spear-v1.png");
    m_WeaponAttackTextures[1]=m_Renderer.LoadTexture(L"./Assets/PixelArt/Characters/hero-general-bow-v1.png");
    m_GeneralRollTexture = m_Renderer.LoadTexture(L"./Assets/PixelArt/Characters/hero-general-roll-v1.png");
    m_HorseTexture = m_Renderer.LoadTexture(L"./Assets/PixelArt/Mounts/horse-gallop-v1.png");
    m_MountedTexture = m_Renderer.LoadTexture(L"./Assets/PixelArt/Mounts/hero-mounted-v1.png");
    m_HorseIdleTexture = m_Renderer.LoadTexture(L"./Assets/PixelArt/Mounts/horse-idle-v1.png");
    m_MountedIdleTexture = m_Renderer.LoadTexture(L"./Assets/PixelArt/Mounts/hero-mounted-idle-v1.png");
    for (auto texture : {m_HorseTexture, m_MountedTexture, m_HorseIdleTexture, m_MountedIdleTexture})
        if (texture)
        {
            glBindTexture(GL_TEXTURE_2D, texture);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        }
    m_JourneyTexture=m_Renderer.LoadTexture(L"./Assets/PixelArt/Journey/journey-sites-v1.png");
    m_PixelPlayer = m_PlayerTexture != 0;
    if (!m_PixelPlayer)
    {
        m_PlayerTexture = m_Renderer.LoadTexture(L"./Assets/Hero/Textures/human_atlas.png");
        m_PlayerAttackTexture = m_Renderer.LoadTexture(L"./Assets/Hero/Textures/human_attack_atlas.png");
    }
    m_SwordSlashTexture = m_Renderer.LoadTexture(L"./Assets/PixelArt/Effects/sword-slash.png");
    m_ElderTexture = m_Renderer.LoadTexture(L"./Assets/PixelArt/Characters/elder-v1.png");
    m_NoticeBoardTexture = m_Renderer.LoadTexture(L"./Assets/PixelArt/World/notice-board-v1.png");
    m_RockTexture = m_Renderer.LoadTexture(L"./Assets/PixelArt/World/rock-v1.png");
    m_PineTexture = m_Renderer.LoadTexture(L"./Assets/PixelArt/World/pine-v1.png");
    m_NpcTextures[0] = m_Renderer.LoadTexture(L"./Assets/PixelArt/Characters/npc-farmer-v1.png");
    m_NpcTextures[1] = m_Renderer.LoadTexture(L"./Assets/PixelArt/Characters/npc-merchant-v1.png");
    for (int i=0;i<20;++i)
    {
        const auto path=std::wstring(L"./Assets/PixelArt/NPCs/npc-")+(i<10 ? L"0" : L"")+std::to_wstring(i)+L"-v1.png";
        auto &texture=m_RosterNpcTextures[i];
        texture=m_Renderer.LoadTexture(path.c_str());
        if (texture)
        {
            glBindTexture(GL_TEXTURE_2D,texture);
            glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_NEAREST);
            glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_NEAREST);
        }
    }
    m_HouseVariants[0] = m_Renderer.LoadTexture(L"./Assets/PixelArt/World/house-stone-v1.png");
    m_HouseVariants[1] = m_Renderer.LoadTexture(L"./Assets/PixelArt/World/house-shop-v1.png");
    m_CampfireTexture = m_Renderer.LoadTexture(L"./Assets/PixelArt/Effects/campfire.png");
    m_PlayerHitTexture = m_Renderer.LoadTexture(L"./Assets/PixelArt/Effects/boar-player-hit.png");
    m_BoarLootTexture = m_Renderer.LoadTexture(L"./Assets/PixelArt/Items/boar-loot-v1.png");
    m_AnimalCarcassTexture = m_Renderer.LoadTexture(L"./Assets/PixelArt/Animals/carcasses-v1.png");
    m_BoarDeathTexture = m_Renderer.LoadTexture(L"./Assets/PixelArt/Animals/boar-death-v1.png");
    for (int i=0;i<2;++i) m_MonsterDeathTextures[i]=m_Renderer.LoadTexture(AnimalDeathSprites::Files[i]);
    m_QuestGlimmerTexture = m_Renderer.LoadTexture(L"./Assets/PixelArt/Effects/quest-glimmer.png");
    m_DesertPropsTexture = m_Renderer.LoadTexture(L"./Assets/PixelArt/World/desert-props-v1.png");
    m_DesertSandTexture = m_Renderer.LoadTexture(L"./Assets/PixelArt/World/desert-sand-v1.png");
    m_MiningTexture = m_Renderer.LoadTexture(L"./Assets/PixelArt/Effects/frontier-mining.png");
    m_TerrainPropsTexture = m_Renderer.LoadTexture(L"./Assets/PixelArt/World/frontier-terrain-v1.png");
    m_DesertAnimalTextures[0] = m_Renderer.LoadTexture(L"./Assets/PixelArt/Animals/Desert/lizard-v1.png");
    m_DesertAnimalTextures[1] = m_Renderer.LoadTexture(L"./Assets/PixelArt/Animals/Desert/camel-v1.png");
    for (auto texture : {m_TerrainPropsTexture,m_DesertAnimalTextures[0],m_DesertAnimalTextures[1]})
        if (texture)
        {
            glBindTexture(GL_TEXTURE_2D,texture);
            glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_NEAREST);
            glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_NEAREST);
        }
    for (auto texture : {m_DesertPropsTexture, m_DesertSandTexture, m_MiningTexture})
        if (texture)
        {
            glBindTexture(GL_TEXTURE_2D, texture);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        }
    for (int species = 0; species < 3; ++species)
        m_AnimalHitTextures[species] = m_Renderer.LoadTexture(AnimalHitFrames::Files[species]);
    for (auto texture : {m_QuestGlimmerTexture, m_AnimalHitTextures[0], m_AnimalHitTextures[1], m_AnimalHitTextures[2]})
        if (texture != 0)
        {
            glBindTexture(GL_TEXTURE_2D, texture);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        }
    for (size_t action = 0; action < m_ChatHdTextures.size(); ++action)
        for (size_t half = 0; half < m_ChatHdTextures[action].size(); ++half)
        {
            const auto path = std::wstring(L"./Assets/PixelArt/Monsters/Chapter3/") + ChatacabraHDFrames::Files[action][half];
            auto &texture = m_ChatHdTextures[action][half];
            texture = m_Renderer.LoadTexture(path.c_str());
            if (texture != 0)
            {
                glBindTexture(GL_TEXTURE_2D, texture);
                glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
                glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
            }
        }
    m_AncientGuardianTexture = m_Renderer.LoadTexture(L"./Assets/PixelArt/Monsters/Chapter3/chatacabra-walk-8dir-v2.png");
    m_EcologyGuardianTexture = m_Renderer.LoadTexture(L"./Assets/PixelArt/Investigation/ecology-guardian-v1.png");
    m_PredatorTexture = m_Renderer.LoadTexture(L"./Assets/PixelArt/Investigation/forest-predator-v1.png");
    if (m_PredatorTexture)
    {
        glBindTexture(GL_TEXTURE_2D,m_PredatorTexture);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_NEAREST);
    }
    if (m_EcologyGuardianTexture)
    {
        glBindTexture(GL_TEXTURE_2D,m_EcologyGuardianTexture);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_NEAREST);
    }
    m_ChatDeathTexture = m_Renderer.LoadTexture(L"./Assets/PixelArt/Monsters/Chapter3/chatacabra-death-8dir-v1.png");
    m_ChatAttackTextures[0] = m_Renderer.LoadTexture(L"./Assets/PixelArt/Monsters/Chapter3/chatacabra-tongue-8dir-v2.png");
    m_ChatAttackTextures[1] = m_Renderer.LoadTexture(L"./Assets/PixelArt/Monsters/Chapter3/chatacabra-slam-8dir-v2.png");
    m_ChatAttackTextures[2] = m_Renderer.LoadTexture(L"./Assets/PixelArt/Monsters/Chapter3/chatacabra-coat-8dir-v2.png");
    m_ChatImpactTextures[0] = m_Renderer.LoadTexture(L"./Assets/PixelArt/Effects/chatacabra-saliva.png");
    m_ChatImpactTextures[1] = m_Renderer.LoadTexture(L"./Assets/PixelArt/Effects/chatacabra-slam.png");
    const wchar_t *hardEffects[] = {L"chatacabra-rage-emblem-v1.png", L"chatacabra-roar.png",
        L"chatacabra-armor-break.png", L"player-hit-slow.png"};
    for (size_t index = 0; index < m_ChatHardTextures.size(); ++index)
    {
        const auto path = std::wstring(L"./Assets/PixelArt/Effects/") + hardEffects[index];
        auto &texture = m_ChatHardTextures[index];
        texture = m_Renderer.LoadTexture(path.c_str());
        if (texture)
        {
            glBindTexture(GL_TEXTURE_2D, texture);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        }
    }
    m_PixelSceneryTexture = m_Renderer.LoadTexture(L"./Assets/PixelArt/World/frontier-props-v1.png");
    for (size_t index = 0; index < m_InvestigationTextures.size(); ++index)
    {
        const auto path = std::wstring(L"./Assets/PixelArt/Investigation/") + InvestigationSprites::Assets[index].file;
        auto &texture = m_InvestigationTextures[index];
        texture = m_Renderer.LoadTexture(path.c_str());
        if (texture != 0)
        {
            glBindTexture(GL_TEXTURE_2D, texture);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        }
    }
    m_SearchTexture = m_Renderer.LoadTexture(L"./Assets/PixelArt/Characters/hero-search-v1.png");
    m_AttackHitTextures[0] = m_Renderer.LoadTexture(L"./Assets/PixelArt/Effects/attack-hit-spark.png");
    m_AttackHitTextures[1] = m_Renderer.LoadTexture(L"./Assets/PixelArt/Effects/attack-hit-heavy.png");
    m_AttackHitTextures[2] = m_Renderer.LoadTexture(L"./Assets/PixelArt/Effects/attack-hit-gold.png");
    m_Chapter1BoarTextures[0] = m_Renderer.LoadTexture(L"./Assets/PixelArt/Monsters/Chapter1/great-boar-attack-v1.png");
    m_Chapter1BoarTextures[1] = m_Renderer.LoadTexture(L"./Assets/PixelArt/Monsters/Chapter1/great-boar-hit-v1.png");
    m_Chapter1BoarTextures[2] = m_Renderer.LoadTexture(L"./Assets/PixelArt/Monsters/Chapter1/great-boar-death-v1.png");
    if (m_SwordSlashTexture != 0)
    {
        glBindTexture(GL_TEXTURE_2D, m_SwordSlashTexture);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    }
    // Atlas cells share a texture: avoid mipmaps blending neighboring directions/tiles.
    for (unsigned int texture : {m_SceneryTexture, m_PropsTexture, m_TerrainTexture, m_HumanTexture, m_PlayerTexture, m_PlayerAttackTexture, m_BoarTexture, m_DeerTexture, m_SheepTexture})
        if (texture != 0)
        {
            glBindTexture(GL_TEXTURE_2D, texture);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        }
    // New pixel assets keep their hard edges at both magnification and minification.
    for (unsigned int texture : {m_PixelTree ? m_TreeTexture : 0u, pixelHouse ? m_HouseTexture : 0u,
                                 m_PixelTerrain ? m_TerrainTexture : 0u, m_PixelPlayer ? m_PlayerTexture : 0u,
                                 m_ElderTexture, m_NoticeBoardTexture, m_RockTexture, m_PineTexture,
                                 m_NpcTextures[0], m_NpcTextures[1], m_HouseVariants[0], m_HouseVariants[1],
                                 m_CampfireTexture, m_GeneralWalkTexture, m_GeneralRunTexture, m_GeneralAttackTexture, m_GeneralRollTexture, m_JourneyTexture,
                                 m_WeaponAttackTextures[0],m_WeaponAttackTextures[1],
                                 m_PrologueKnockdownTexture,m_PrologueEquipmentTexture,
                                 m_PixelAnimalTextures[0], m_PixelAnimalTextures[1], m_PixelAnimalTextures[2], m_MonsterDeathTextures[0], m_MonsterDeathTextures[1],
                                 m_Chapter1BoarTextures[0], m_Chapter1BoarTextures[1], m_Chapter1BoarTextures[2], m_PlayerHitTexture,
                                 m_AttackHitTextures[0], m_AttackHitTextures[1], m_AttackHitTextures[2], m_BoarLootTexture, m_SearchTexture, m_AnimalCarcassTexture, m_AncientGuardianTexture, m_PixelSceneryTexture,
                                 m_ChatAttackTextures[0], m_ChatAttackTextures[1], m_ChatAttackTextures[2], m_ChatImpactTextures[0], m_ChatImpactTextures[1], m_ChatDeathTexture, m_BoarDeathTexture})
        if (texture != 0)
        {
            glBindTexture(GL_TEXTURE_2D, texture);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        }
    glBindTexture(GL_TEXTURE_2D, 0);
}

WorldRenderer::~WorldRenderer()
{
    for (auto texture:m_WeaponAttackTextures) if (texture) glDeleteTextures(1,&texture);
    for (auto texture:m_MonsterDeathTextures) if (texture) glDeleteTextures(1,&texture);
    for (auto texture : {m_HorseTexture, m_MountedTexture, m_HorseIdleTexture, m_MountedIdleTexture})
        if (texture) glDeleteTextures(1, &texture);
    for (auto texture : m_AnimalHitTextures)
        if (texture != 0) glDeleteTextures(1, &texture);
    if (m_QuestGlimmerTexture != 0) glDeleteTextures(1, &m_QuestGlimmerTexture);
    for (auto texture : {m_DesertPropsTexture, m_DesertSandTexture, m_MiningTexture})
        if (texture) glDeleteTextures(1, &texture);
    for (auto texture : {m_TerrainPropsTexture,m_DesertAnimalTextures[0],m_DesertAnimalTextures[1]})
        if (texture) glDeleteTextures(1,&texture);
    if (m_BoarDeathTexture != 0) glDeleteTextures(1, &m_BoarDeathTexture);
    for (const auto &action : m_ChatHdTextures)
        for (auto texture : action)
            if (texture != 0) glDeleteTextures(1, &texture);
    for (auto texture : m_InvestigationTextures)
        if (texture != 0) glDeleteTextures(1, &texture);
    if (m_EcologyGuardianTexture) glDeleteTextures(1,&m_EcologyGuardianTexture);
    if (m_PredatorTexture) glDeleteTextures(1,&m_PredatorTexture);
    if (m_PrologueKnockdownTexture) glDeleteTextures(1,&m_PrologueKnockdownTexture);
    if (m_PrologueEquipmentTexture) glDeleteTextures(1,&m_PrologueEquipmentTexture);
    for (auto texture:m_RosterNpcTextures)
        if (texture) glDeleteTextures(1,&texture);
    if (m_ChatDeathTexture) glDeleteTextures(1, &m_ChatDeathTexture);
    for (auto texture : m_ChatAttackTextures)
        if (texture) glDeleteTextures(1, &texture);
    for (auto texture : m_ChatImpactTextures)
        if (texture) glDeleteTextures(1, &texture);
    for (auto texture : m_ChatHardTextures)
        if (texture) glDeleteTextures(1, &texture);
    if (m_PlayerHitTexture != 0) glDeleteTextures(1, &m_PlayerHitTexture);
    if (m_AnimalCarcassTexture != 0) glDeleteTextures(1, &m_AnimalCarcassTexture);
    if (m_AncientGuardianTexture != 0) glDeleteTextures(1, &m_AncientGuardianTexture);
    if (m_PixelSceneryTexture != 0) glDeleteTextures(1, &m_PixelSceneryTexture);
    for (unsigned int texture : {m_BoarLootTexture, m_SearchTexture})
        if (texture != 0) glDeleteTextures(1, &texture);
    for (unsigned int texture : m_AttackHitTextures)
        if (texture != 0) glDeleteTextures(1, &texture);
    for (unsigned int texture : m_Chapter1BoarTextures)
        if (texture != 0)
            glDeleteTextures(1, &texture);
    for (unsigned int texture : m_PixelAnimalTextures)
        if (texture != 0)
            glDeleteTextures(1, &texture);
    for (unsigned int texture : {m_GeneralWalkTexture, m_GeneralRunTexture, m_GeneralAttackTexture, m_GeneralRollTexture, m_JourneyTexture})
        if (texture != 0)
            glDeleteTextures(1, &texture);
    for (unsigned int texture : {m_NpcTextures[0], m_NpcTextures[1], m_HouseVariants[0], m_HouseVariants[1],
                                 m_CampfireTexture})
        if (texture != 0)
            glDeleteTextures(1, &texture);
    for (unsigned int texture : {m_ElderTexture, m_NoticeBoardTexture, m_RockTexture, m_PineTexture})
        if (texture != 0)
            glDeleteTextures(1, &texture);
    if (m_SwordSlashTexture != 0)
        glDeleteTextures(1, &m_SwordSlashTexture);
    for (unsigned int texture : {m_SceneryTexture, m_PropsTexture, m_TreeTexture, m_HouseTexture, m_PlayerTexture, m_PlayerAttackTexture, m_TerrainTexture, m_HumanTexture, m_BoarTexture, m_DeerTexture, m_SheepTexture})
        if (texture != 0)
            glDeleteTextures(1, &texture);
    if (m_GroundCache.buffer != 0)
        glDeleteBuffers(1, &m_GroundCache.buffer);
}

void WorldRenderer::BeginFrame(float time)
{
    m_Renderer.BeginFrame(time);
    m_Renderer.SetWorldScale(WorldScale);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glDisable(GL_DEPTH_TEST);
}

void WorldRenderer::EndFrame(float time)
{
    m_Renderer.EndFrame(time);
    m_Renderer.SetWorldScale(1.0f);
}

Vec2 WorldRenderer::ToScreen(Vec2 position) const
{
    Vec2 focus = BossIntro::Focus(*m_State);
    if (m_State->prologueTime>=0)
    {
        const float t=m_State->prologueTime;
        const float weight=.3f*PrologueSystem::Progress(t,PrologueSystem::RoadEnd,PrologueSystem::ChargeStart)*
            (1-PrologueSystem::Progress(t,PrologueSystem::ImpactTime,PrologueSystem::EscapeStart));
        const Vec2 predator=PrologueSystem::PredatorPosition(*m_State,t);
        focus={focus.x+(predator.x-focus.x)*weight,focus.z+(predator.z-focus.z)*weight};
    }
    Vec2 screen=WorldLayout::Project(WorldLayout::WorldPosition(position),WorldLayout::WorldPosition(focus),TileWidth,TileHeight);
    if (m_State->prologueTime>=0)
    {
        const float viewScale=WorldScale*m_State->height/720.0f*PrologueSystem::ViewZoom(*m_State);
        const float cutsceneFootY=PrologueSystem::SubtitleBar(*m_State)+m_State->height*.05f;
        const float normalFootY=m_State->height*.5f-BossIntro::FootOffset(*m_State)*WorldScale*m_State->height/720.0f;
        const float footY=cutsceneFootY+(normalFootY-cutsceneFootY)*PrologueSystem::ExitBlend(m_State->prologueTime);
        screen.z-=(m_State->height*.5f-footY)/viewScale;
    }
    else screen.z-=BossIntro::FootOffset(*m_State)/BossIntro::Zoom(*m_State);
    return screen;
}

void WorldRenderer::DrawRect(Vec2 position, float width, float height, float rotation, float red, float green,
                             float blue, float alpha) const
{
    const Vec2 screen = ToScreen(position);
    m_Renderer.DrawSolidRect(screen.x, screen.z, width, height, rotation, red, green, blue, alpha);
}

void WorldRenderer::DrawShadow(Vec2 position, float width, float height, float castHeight) const
{
    const Vec2 screen = ToScreen(position);
    // Shared cast direction, with a darker contact patch at the object's ground anchor.
    m_Renderer.DrawEffectRect(screen.x + width * .22f + castHeight * .18f, screen.z - height * .45f - castHeight * .06f,
                              width * 1.45f + castHeight * .42f, height * 2.2f + castHeight * .18f,
                              -.35f, .025f, .035f, .045f, .22f, 3);
    m_Renderer.DrawEffectRect(screen.x, screen.z, width * .72f, height * .75f,
                              0, .02f, .025f, .03f, .38f, 3);
}

bool WorldRenderer::DrawAtlasSprite(Vec2 position, unsigned int texture, Vec2 facing, int frame,
                                   float height, float pivotY, bool fallen) const
{
    if (texture == 0)
        return false;
    // Blender (X,Y) maps to game (x,z)=(Y,-X); rotated front -Y becomes (-cos(a),-sin(a)).
    const int direction = (static_cast<int>(std::lround(std::atan2(-facing.z, -facing.x) / (Pi * .25f))) + 8) % 8;
    const Vec2 screen = ToScreen(position);
    const float width = height * (128.0f / 192.0f);
    const float displayHeight = fallen ? height * .45f : height;
    DrawShadow(position, width * .6f, fallen ? 12.0f : 9.0f);
    const float tint = fallen ? .6f : 1.0f;
    m_Renderer.DrawSprite(texture, screen.x, screen.z + (.5f - pivotY) * displayHeight,
                          width, displayHeight, direction, fallen ? 0 : frame % 4, 8, 4, 1, tint, tint, tint);
    return true;
}

void WorldRenderer::DrawSprite(Vec2 position, int column, int row, float width, float height, bool shadow) const
{
    const Vec2 screen = ToScreen(position);
    const bool animal = row >= 2;
    const float scale = animal ? std::max(.8f, std::min(1.3f, width / 105.0f))
                               : std::max(1.0f, std::min(1.25f, height / 72.0f));
    if (shadow)
        DrawShadow(position, (animal ? 58.0f : 34.0f) * scale, 12.0f * scale);
    const auto block = [&](float x, float y, float w, float h, float r, float g, float b)
    {
        DrawBlock(m_Renderer, screen.x + x * scale, screen.z + y * scale, w * scale, h * scale, r, g, b);
    };
    if (animal)
    {
        const float red = column == 0 ? .55f : (column == 1 ? .27f : .64f);
        const float green = column == 0 ? .34f : (column == 1 ? .16f : .42f);
        const float blue = column == 2 ? .22f : .09f;
        block(-13, 5, 7, 17, .17f, .10f, .05f);
        block(12, 6, 7, 17, .17f, .10f, .05f);
        block(0, 20, 46, 32, red, green, blue);
        block(-13, 1, 7, 18, .22f, .13f, .06f);
        block(12, 2, 7, 18, .22f, .13f, .06f);
        block(23, 22, 21, 24, red * .9f, green * .9f, blue * .9f);
        block(33, 16, 14, 11, red * .7f, green * .7f, blue * .7f);
        block(18, 35, 6, 12, red * .7f, green * .7f, blue * .7f);
        block(29, 35, 6, 12, red * .7f, green * .7f, blue * .7f);
        block(32, 26, 3, 4, .025f, .02f, .015f);
        return;
    }
    const float colors[4][3] = {{.12f, .28f, .16f}, {.48f, .16f, .08f}, {.10f, .24f, .42f}, {.36f, .12f, .30f}};
    const float *cloth = colors[column % 4];
    const bool player = position.x == m_State->player.x && position.z == m_State->player.z;
    const float stride = player && m_State->moving ? std::sin(m_State->time * (m_State->sprint ? 9.0f : 6.5f)) : 0;
    const float bob = player ? std::abs(stride) * 1.1f : std::sin(m_State->time * 2.0f + column) * .4f;
    block(-6, 7 + stride * 2, 9, 19, .12f, .08f, .05f);
    block(6, 7 - stride * 2, 9, 19, .12f, .08f, .05f);
    block(-13, 22 + bob - stride, 7, 20, cloth[0] * .8f, cloth[1] * .8f, cloth[2] * .8f);
    block(0, 25 + bob, 23, 30, cloth[0], cloth[1], cloth[2]);
    block(0, 15 + bob, 24, 7, .27f, .16f, .07f);
    block(13, 22 + bob + stride, 7, 20, cloth[0], cloth[1], cloth[2]);
    block(0, 47 + bob, 17, 19, .74f, .52f, .32f);
    block(0, 55 + bob, 20, 11, .17f, .10f, .05f);
    const float look = player && m_State->facing.x < m_State->facing.z ? -1.0f : 1.0f;
    block(look * 4, 47 + bob, 3, 3, .025f, .02f, .015f);
    block(look * 8, 43 + bob, 4, 4, .62f, .39f, .23f);
}

void WorldRenderer::DrawPixelSprite(Vec2 position, unsigned int texture, float width, float height,
                                    float pivotY, float sway) const
{
    const Vec2 screen = ToScreen(position);
    m_Renderer.DrawSprite(texture, screen.x, screen.z + (.5f - pivotY) * height,
                          width, height, 0, 0, 1, 1, 1, 1, 1, 1, sway, pivotY, 0, 1, 1, .5f);
}

void WorldRenderer::DrawInvestigation(Vec2 position, int asset, bool disabled) const
{
    const auto &sprite = InvestigationSprites::Assets[asset];
    const Vec2 screen = ToScreen(position);
    if (m_InvestigationTextures[asset] != 0)
    {
        const float tint = disabled ? .48f : 1.0f;
        m_Renderer.DrawSprite(m_InvestigationTextures[asset],
            screen.x + (.5f - sprite.pivotX) * sprite.size,
            screen.z + (sprite.pivotY - .5f) * sprite.size,
            sprite.size, sprite.size, 0, 0, 1, 1,
            1, tint, tint, tint, 0, 0, 0, 1, 1, .5f);
        return;
    }
    // Keep missing textures readable as physical clues, without a yellow placeholder.
    for (int index = 0; index < 3; ++index)
    {
        const float x = screen.x + (index - 1) * 12;
        const float y = screen.z + (index - 1) * 5;
        m_Renderer.DrawEffectRect(x - 3, y, 5, 9, 0, .20f, .13f, .07f, 1, 3);
        m_Renderer.DrawEffectRect(x + 3, y, 5, 9, 0, .20f, .13f, .07f, 1, 3);
    }
}

bool WorldRenderer::DrawHorse(const GameState &state, bool mounted) const
{
    using namespace HorseSpriteFrames;
    const Vec2 position = mounted ? state.player : state.horse.position;
    const Vec2 facing = mounted ? state.facing : state.horse.facing;
    const bool moving = mounted ? state.moving : state.horse.moving;
    const bool mountedIdle = mounted && !moving && m_MountedIdleTexture != 0;
    const bool idle = !mounted && !moving && m_HorseIdleTexture != 0;
    const auto texture = mountedIdle ? m_MountedIdleTexture : mounted ? m_MountedTexture : idle ? m_HorseIdleTexture : m_HorseTexture;
    if (!texture) return false;
    const int row = Direction(facing.x, facing.z);
    const int frame = (idle || mountedIdle) ? static_cast<int>(state.time * IdleFps) % Columns :
        moving ? static_cast<int>(state.time * GameConstants::Horse::GallopFps) % Columns : 0;
    const int x = frame * Width / Columns, right = (frame + 1) * Width / Columns;
    const int rowY = row * Height / Rows;
    const int ground = rowY + (mountedIdle ? MountedIdleGround[row] : idle ? IdleGround[row] : Ground[row]);
    const int y = rowY + (mountedIdle ? MountedIdleTop[row] : mounted ? RiderTop[row] : idle ? IdleTop[row] : HorseTop[row]);
    const int bottom = ground + 2;
    const float scale = Scale * (mountedIdle ? MountedIdleSizeRatio[row] : 1.0f);
    const float width = (right-x)*scale, height = (bottom-y)*scale;
    const Vec2 foot = ToScreen(position);
    DrawShadow(position, 78, 16);
    m_Renderer.DrawSprite(texture, foot.x, foot.z + (ground - (y+bottom)*.5f)*scale,
        width, height, x, y, Width, Height, 1, 1, 1, 1, 0, 0, 0,
        static_cast<float>(right-x), static_cast<float>(bottom-y), .5f);
    return true;
}

bool WorldRenderer::DrawWeaponAttack(const GameState &state) const
{
    if (state.horse.mounted || state.attack<=0 || state.weaponStyle<1 || state.weaponStyle>2) return false;
    const int kind=state.weaponStyle-1;
    const auto texture=m_WeaponAttackTextures[kind];
    if (!texture) return false;
    const int direction=WeaponSpriteFrames::Direction(state.facing);
    const auto &f=WeaponSpriteFrames::Frames[kind][direction*6+WeaponSpriteFrames::Pose(state.weaponStyle,state.attack)];
    const float scale=WeaponSpriteFrames::Scales[kind][direction];
    const auto foot=ToScreen(state.player);
    DrawShadow(state.player,35,9);
    m_Renderer.SetSpriteFlash(DamageFeedback::Fade(state.playerHitTime,DamageFeedback::FlashDuration));
    m_Renderer.DrawSprite(texture,foot.x+(f.x+f.width*.5f-f.footX)*scale,
        foot.z+(f.footY-f.y-f.height*.5f)*scale,f.width*scale,f.height*scale,
        f.x,f.y,WeaponSpriteFrames::Width,WeaponSpriteFrames::Height,1,
        state.equippedArmor==2 ? .75f : 1,state.equippedArmor==1 ? .82f : 1,
        state.equippedWeapon==2 ? .72f : 1,0,0,0,static_cast<float>(f.width),static_cast<float>(f.height),.5f);
    m_Renderer.SetSpriteFlash(0);
    return true;
}

void WorldRenderer::DrawGeneralPlayer(const GameState &state) const
{
    const bool running = state.moving && state.sprint && state.attack <= 0.0f && m_GeneralRunTexture != 0;
    const int mode = running ? 1 : 0;
    const int worldDirection = (static_cast<int>(std::lround(std::atan2(-state.facing.z, -state.facing.x) /
                                                                        (Pi * .25f))) + 8) % 8;
    const int direction = (10 - worldDirection) % 8;
    const float progress = WeaponMotion::Progress(state.weaponStyle,state.attack);
    const int frame = state.attack > 0 ? std::min(3, static_cast<int>(progress * 4)) :
                      (state.moving ? static_cast<int>(state.time * (state.sprint ? 8 : 6)) % 4 : 0);
    const bool newSheet = m_GeneralRunTexture != 0 && state.attack <= 0.0f && (running || !state.moving);
    // Atlas row order from general-v3/manifest.json: down,side,up,se,sw,ne,nw,left.
    constexpr int directionRows[8] = {9, 0, 12, 21, 18, 6, 15, 3};
    const int atlasFrame = running ? frame : static_cast<int>(state.time * 4) % 4;
    const int atlasRow = directionRows[direction] + (running ? 2 : 0);
    const bool attacking = state.attack > 0.0f && state.weaponStyle==0 && m_GeneralAttackTexture != 0;
    const int attackX = frame * 887 / 4, attackY = direction * 1774 / 8;
    const PixelGeneralFrames::Frame region = attacking ?
        PixelGeneralFrames::Frame{attackX, attackY, (frame + 1) * 887 / 4 - attackX,
                                 (direction + 1) * 1774 / 8 - attackY,
                                 (frame + .5f) * 887 / 4, attackY + 215.0f} : newSheet ?
        PixelGeneralFrames::Frame{atlasFrame * 192, atlasRow * 256, 192, 256,
                                 atlasFrame * 192 + 96.0f, atlasRow * 256 + 236.0f} :
        PixelGeneralFrames::Frames[mode][frame][direction];
    // Measured v3 crown hair area (top 45px, alpha >= .5), median of four poses per direction.
    // Scale = idle scale * sqrt(idle area / run area); fixed across phases to preserve bent-knee motion.
    constexpr float runScale[8] = {
        .293683f, .302495f, .358914f, .338193f,
        .351701f, .333751f, .369871f, .331619f
    };
    const float scale = attacking ? 74.0f / 177.0f : running ? runScale[direction] * (direction % 2 == 0 ? 1.15f : 1.0f) :
                        newSheet ? 74.0f / 216.0f : PixelGeneralFrames::Scale[mode];
    const Vec2 foot = ToScreen(state.player);
    const float pulse = state.attack > 0 ? std::sin(progress * Pi) : 0;
    const float dx = state.facing.x - state.facing.z, dy = (state.facing.x + state.facing.z) * .5f;
    const float length = std::max(.001f, std::sqrt(dx * dx + dy * dy));
    const float pivotY = (region.y + region.height - region.footY) / region.height;
    DrawShadow(state.player, 35, 9);
    m_Renderer.DrawSprite(attacking ? m_GeneralAttackTexture : newSheet ? m_GeneralRunTexture : m_GeneralWalkTexture,
                          foot.x + (region.x + region.width * .5f - region.footX) * scale + dx / length * pulse * 3,
                          foot.z + (region.footY - region.y - region.height * .5f) * scale + dy / length * pulse * 3,
                          region.width * scale, region.height * scale, region.x, region.y,
                          attacking ? 887 : newSheet ? 768 : PixelGeneralFrames::Width[mode],
                          attacking ? 1774 : newSheet ? 6144 : PixelGeneralFrames::Height[mode],
                          1, state.equippedArmor==2 ? .75f : 1, state.equippedArmor==1 ? .82f : 1,
                          state.equippedWeapon==2 ? .72f : 1, pulse * .025f, pivotY, 0,
                          static_cast<float>(region.width), static_cast<float>(region.height), .5f);
}

void WorldRenderer::DrawPixelPlayer(const GameState &state) const
{
    const int worldDirection = (static_cast<int>(std::lround(std::atan2(-state.facing.z, -state.facing.x) /
                                                                        (Pi * .25f))) + 8) % 8;
    // Pixel sheet runs SE,S,SW,W,NW,N,NE,E; reflect the Blender ordering horizontally.
    const int direction = (10 - worldDirection) % 8;
    const float progress = WeaponMotion::Progress(state.weaponStyle,state.attack);
    const int frame = state.attack > 0 ? std::min(3, static_cast<int>(progress * 4)) :
                      (state.moving ? static_cast<int>(state.time * (state.sprint ? 8 : 6)) % 4 : 0);
    // Alpha-measured foot anchors for the generated 8x4 sheet (top-to-bottom rows).
    static constexpr Vec2 pivots[4][8] = {
        {{.5994f,.0664f},{.5000f,.0664f},{.5994f,.0664f},{.5221f,.0664f},
         {.4641f,.0664f},{.4448f,.0664f},{.4088f,.0664f},{.3729f,.0775f}},
        {{.5110f,.0809f},{.4945f,.0882f},{.6188f,.0809f},{.5359f,.0809f},
         {.4890f,.0809f},{.4503f,.0882f},{.3950f,.0882f},{.3674f,.0846f}},
        {{.5497f,.0664f},{.4530f,.0664f},{.6133f,.0664f},{.5608f,.0664f},
         {.5276f,.0664f},{.4475f,.0664f},{.3398f,.0664f},{.4061f,.0849f}},
        {{.4945f,.0956f},{.4890f,.1250f},{.4917f,.0956f},{.5221f,.0956f},
         {.4724f,.0956f},{.4088f,.1140f},{.3646f,.0956f},{.4448f,.1103f}}
    };
    // Individual opaque bounds avoid cape pixels spilling into neighboring directions.
    static constexpr int regions[4][8][4] = {
        {{43,28,130,225},{223,26,124,227},{396,29,139,224},{571,29,132,224},
         {745,27,134,226},{929,26,119,227},{1088,27,146,226},{1267,28,131,222}},
        {{41,300,126,221},{226,298,121,221},{407,301,132,220},{577,300,123,221},
         {752,298,125,223},{930,298,112,221},{1088,299,144,220},{1263,300,135,220}},
        {{41,571,132,225},{222,569,124,227},{397,571,141,225},{578,570,127,226},
         {750,569,129,227},{929,569,117,227},{1087,570,147,226},{1269,570,129,221}},
        {{36,843,131,217},{228,841,119,211},{410,843,129,217},{581,843,119,217},
         {753,841,127,219},{929,841,117,214},{1088,842,145,218},{1263,843,135,213}}
    };
    const Vec2 pivot = pivots[frame][direction], foot = ToScreen(state.player);
    const int *region = regions[frame][direction];
    constexpr float scale = 88.0f / 271.5f;
    const float width = region[2] * scale, height = region[3] * scale;
    const float anchorX = (direction + pivot.x) * 181.0f;
    const float anchorY = (frame + 1 - pivot.z) * 271.5f;
    const float pivotFromBottom = (region[1] + region[3] - anchorY) / region[3];
    const float pulse = state.attack > 0 ? std::sin(progress * Pi) : 0;
    const float dx = state.facing.x - state.facing.z, dy = (state.facing.x + state.facing.z) * .5f;
    const float length = std::max(.001f, std::sqrt(dx * dx + dy * dy));
    DrawShadow(state.player, 35, 9);
    m_Renderer.DrawSprite(m_PlayerTexture,
                          foot.x + (region[0] + region[2] * .5f - anchorX) * scale + dx / length * pulse * 3,
                          foot.z + (anchorY - region[1] - region[3] * .5f) * scale + dy / length * pulse * 3,
                          width, height, region[0], region[1], 1448, 1086, 1, 1, 1, 1,
                          pulse * .025f, pivotFromBottom, 0, static_cast<float>(region[2]),
                          static_cast<float>(region[3]));
}

bool WorldRenderer::DrawPixelAnimal(Vec2 position, int species, Vec2 facing, int frame,
                                    float height, bool fallen) const
{
    if (fallen) return DrawAnimalDeath(position,species,facing,height);
    const unsigned int texture = m_PixelAnimalTextures[species];
    if (texture == 0)
        return false;
    const float dx = facing.x - facing.z, dy = (facing.x + facing.z) * .5f;
    const int direction = std::abs(dx) > std::abs(dy) ? (dx < 0 ? 1 : 2) : (dy < 0 ? 0 : 3);
    const Vec2 screen = ToScreen(position);
    const float displayHeight = height;
    const float tint = 1.0f;
    DrawShadow(position, height * .55f, 9.0f);
    const int pose = frame % 4;
    const auto pivot = PixelAnimalFrames::Pivots[species][pose][direction];
    m_Renderer.DrawSprite(texture, screen.x + (.5f - pivot.x) * height,
                          screen.z + (pivot.y - .5f) * displayHeight,
                          height, displayHeight, direction, pose, 4, 4,
                          1, tint, tint, tint, 0, 0, 0, 1, 1, .5f);
    return true;
}

void WorldRenderer::DrawQuestGlimmer(Vec2 position, float height, float phase) const
{
    const Vec2 screen = ToScreen(position);
    const float scale = height / 112;
    const float alpha = Distance(position, m_State->player) < 4 ? 1.0f : .9f;
    const int frame = static_cast<int>((m_State->time + phase) * 30) % 72;
    if (m_QuestGlimmerTexture != 0)
    {
        m_Renderer.SetSpriteEmission(1.2f);
        m_Renderer.DrawSprite(m_QuestGlimmerTexture, screen.x, screen.z + 44 * scale,
            96 * scale, height, frame % 10, frame / 10, 10, 8, alpha);
        m_Renderer.SetSpriteEmission(0);
    }
}

void WorldRenderer::DrawItemSparkle(Vec2 position, float height, float phase) const
{
    const auto screen = ToScreen(position);
    m_Renderer.DrawEffectRect(screen.x,screen.z+16,100,48,0,1,.76f,.25f,.25f,3);
    DrawQuestGlimmer(position,height*1.35f,phase);
    for (int index=0; index<3; ++index)
    {
        const float time=m_State->time*4.5f+phase+index*2.094f;
        const float pulse=.35f+.65f*std::pow(.5f+.5f*std::sin(time),3.0f);
        const float x=std::sin(time*.45f+index)*28;
        const float y=25+index*17+std::cos(time*.7f)*7;
        m_Renderer.DrawEffectRect(screen.x+x,screen.z+y,28*pulse,28*pulse,time*.12f,
            2.4f,1.9f,.85f,.8f*pulse,22);
    }
}

void WorldRenderer::DrawDesertProp(Vec2 position, int sprite, float height, bool disabled) const
{
    if (!m_DesertPropsTexture || sprite < 0 || sprite >= 16) return;
    const auto &frame = DesertPropFrames::Frames[sprite];
    const auto screen = ToScreen(position);
    const float sizeY = height * frame.scale, sizeX = sizeY * frame.sourceW / frame.sourceH;
    m_Renderer.DrawSprite(m_DesertPropsTexture, screen.x + (.5f-frame.x)*sizeX,
        screen.z + (frame.y-.5f)*sizeY, sizeX, sizeY, frame.sourceX, frame.sourceY,
        DesertPropFrames::TextureWidth, DesertPropFrames::TextureHeight,
        1, disabled ? .55f : 1, disabled ? .5f : 1, disabled ? .4f : 1, 0,0,0,
        static_cast<float>(frame.sourceW),static_cast<float>(frame.sourceH),.5f);
}

void WorldRenderer::DrawLoot(Vec2 position, const LootTable::Drops &drops) const
{
    const Vec2 screen = ToScreen(position);
    int count = 0;
    for (int quantity : drops) if (quantity > 0) ++count;
    int slot = 0;
    for (size_t index = 0; index < drops.size(); ++index)
    {
        if (drops[index] <= 0) continue;
        const auto item = static_cast<ItemId>(index);
        const auto path = ItemTexture(item);
        const auto texture = path ? m_Renderer.UiTexture(path) : m_BoarLootTexture;
        const bool animated = index>=static_cast<size_t>(ItemId::WildBerry);
        const int frame = static_cast<int>(m_State->time*15)%24;
        const float x = screen.x + (slot - (count - 1) * .5f) * 34;
        const float y = screen.z + 35 + std::sin(m_State->time * 3 + slot * 1.7f) * 3;
        if (texture != 0)
            m_Renderer.DrawSprite(texture, x, y, 36, 36, animated ? frame%5 : path ? 0 : (item == ItemId::BoarHide ? 1 : 0),
                animated ? frame/5 : 0, animated ? 5 : path ? 1 : 2, animated ? 5 : 1, 1, 1, 1, 1, 0, 0, 0, 1, 1, .5f);
        ++slot;
    }
    DrawItemSparkle(position, 100, position.x * .01f + 1);
    if (Distance(position, m_State->player) < 3)
    {
        const auto label = LootTable::Summary(drops);
        m_Renderer.DrawLabel(m_State->width * .5f + screen.x, m_State->height * .5f + screen.z + 85,
            label.c_str(), 1, .9f, .6f, .45f, 1, true);
    }
}

bool WorldRenderer::DrawAnimalHit(Vec2 position, int species, Vec2 facing, float height, float remaining) const
{
    if (species < 0 || species >= 3 || remaining <= 0 || m_AnimalHitTextures[species] == 0) return false;
    const float dx = facing.x - facing.z, dy = (facing.x + facing.z) * .5f;
    const int direction = std::abs(dx) > std::abs(dy) ? (dx < 0 ? 1 : 2) : (dy < 0 ? 0 : 3);
    const int pose = AnimalHitFrames::Pose(remaining);
    const auto frame = AnimalHitFrames::Frames[species][pose * 4 + direction];
    const float size = height * frame.scale;
    const Vec2 screen = ToScreen(position);
    DrawShadow(position, height * .55f, 9);
    m_Renderer.DrawSprite(m_AnimalHitTextures[species], screen.x + (.5f - frame.x) * size,
        screen.z + (frame.y - .5f) * size, size, size, direction, pose, 4, 4,
        1, 1, 1, 1, 0, 0, 0, 1, 1, .5f);
    return true;
}

bool WorldRenderer::DrawBoarDeath(Vec2 position, Vec2 facing, float height, float elapsed) const
{
    if (m_BoarDeathTexture == 0) return false;
    const float dx = facing.x - facing.z, dy = (facing.x + facing.z) * .5f;
    const int direction = std::abs(dx) > std::abs(dy) ? (dx < 0 ? 1 : 2) : (dy < 0 ? 0 : 3);
    const int pose = BoarDeathFrames::Pose(elapsed);
    const auto frame = BoarDeathFrames::Frames[pose * 4 + direction];
    const float size = height * frame.scale;
    const Vec2 screen = ToScreen(position);
    DrawShadow(position, height * .55f, 12);
    m_Renderer.DrawSprite(m_BoarDeathTexture, screen.x + (.5f - frame.x) * size,
        screen.z + (frame.y - .5f) * size, size, size, direction, pose, 4, 4,
        1, 1, 1, 1, 0, 0, 0, 1, 1, .5f);
    return true;
}

bool WorldRenderer::DrawChapter1Boar(const MonsterState &monster) const
{
    if (monster.definition.id != "rampaging_boar") return false;
    using namespace Chapter1BoarAnimation;
    Action action = Attack;
    float elapsed = 0.0f;
    if (monster.health <= 0)
    {
        action = Death;
        elapsed = monster.deathTime > 0 ? monster.deathTime : Duration(Death);
    }
    else if (monster.hitAnimation > 0)
    {
        action = Hit;
        elapsed = Duration(Hit) - monster.hitAnimation;
    }
    else if (monster.attackAnimation > 0)
        elapsed = Duration(Attack) - monster.attackAnimation;
    const unsigned int texture = m_Chapter1BoarTextures[action];
    if (texture == 0) return false;
    const Vec2 facing = monster.animationFacing;
    const float dx = facing.x - facing.z, dy = (facing.x + facing.z) * .5f;
    const int direction = std::abs(dx) > std::abs(dy) ? (dx < 0 ? 0 : 1) : (dy < 0 ? 2 : 3);
    constexpr float anchorX[] = {131.5f, 137.0f, 126.0f, 128.5f};
    constexpr float anchorY[] = {225, 224, 224, 233};
    const float height = monster.definition.spriteHeight;
    const Vec2 screen = ToScreen(monster.position);
    DrawShadow(monster.position, height * .55f, 12);
    m_Renderer.DrawSprite(texture, screen.x + (.5f - anchorX[direction] / 256) * height,
                          screen.z + (anchorY[direction] / 256 - .5f) * height,
                          height, height, Frame(action, elapsed), direction, 6, 4,
                          1, 1, 1, 1, 0, 0, 0, 1, 1, .5f);
    return true;
}

void WorldRenderer::DrawCorpseFrame(Vec2 position,unsigned int texture,int x,int y,int width,int height,
                                    int textureWidth,int textureHeight,float size,float red,float green) const
{
    const auto p=ToScreen(position);
    const float scale=size*.85f/std::max(width,height);
    DrawShadow(position,size*.5f,8);
    m_Renderer.SetSpriteFlash(0);
    m_Renderer.DrawSprite(texture,p.x,p.z+height*scale*.45f,width*scale,height*scale,
        x,y,textureWidth,textureHeight,1,red,green,1,0,0,0,static_cast<float>(width),static_cast<float>(height),.5f);
}
bool WorldRenderer::DrawAnimalDeath(Vec2 position,int species,Vec2 facing,float height,float elapsed) const
{
    if (species<0 || species>4) return false;
    m_Renderer.SetSpriteFlash(0);
    if (species>=3)
    {
        AnimalState corpse={}; corpse.position=position; corpse.column=species; corpse.facing=facing; corpse.health=0;
        if (DrawDesertAnimal(corpse)) return true;
    }
    else
    {
        if (species==1 && DrawBoarDeath(position,facing,height,elapsed)) return true;
        if (m_AnimalCarcassTexture)
        {
            const auto &f=AnimalDeathSprites::Carcasses[species];
            DrawCorpseFrame(position,m_AnimalCarcassTexture,f.x,f.y,f.width,f.height,
                AnimalDeathSprites::Width,AnimalDeathSprites::Height,height);
            return true;
        }
    }
    // Missing textures must never turn a corpse back into a walking animal.
    const auto p=ToScreen(position);
    m_Renderer.DrawEffectRect(p.x,p.z+5,height*.7f,height*.18f,0,.25f,.2f,.15f,1,3);
    return true;
}
bool WorldRenderer::DrawMonsterDeath(const MonsterState &monster) const
{
    if (monster.health>0) return false;
    m_Renderer.SetSpriteFlash(0);
    if (DrawChapter1Boar(monster)) return true;
    using namespace AnimalDeathSprites;
    const auto model=MonsterModel(monster);
    if (model==Model::Chatacabra)
    {
        const int direction=ChatacabraFrames::Direction(monster.animationFacing.x,monster.animationFacing.z);
        const int pose=ChatacabraFrames::DeathPose(monster.deathTime);
        const auto hd=m_ChatHdTextures[4][direction/4];
        const auto texture=hd ? hd : m_ChatDeathTexture;
        if (texture)
        {
            const auto f=hd ? ChatacabraHDFrames::Frames[4][pose*8+direction] : ChatacabraFrames::DeathFrames[pose*8+direction];
            const auto p=ToScreen(monster.position);
            const float size=monster.definition.spriteHeight*GameConstants::Chatacabra::SpriteScale;
            const float width=size*f.widthScale,height=size*f.heightScale;
            DrawShadow(monster.position,size*.275f,30);
            m_Renderer.DrawSprite(texture,p.x+(.5f-f.x)*width,p.z+(f.y-.5f)*height,width,height,
                hd ? direction%4 : direction,pose,hd ? 4 : 8,4,1,1,1,1,0,0,0,1,1,.5f);
            return true;
        }
    }
    else if (model==Model::Predator || model==Model::EcologyGuardian)
    {
        const int index=model==Model::Predator ? 0 : 1;
        if (const auto texture=m_MonsterDeathTextures[index])
        {
            const auto &f=Monsters[index][Direction(monster.animationFacing)];
            DrawCorpseFrame(monster.position,texture,f.x,f.y,f.width,f.height,Width,Height,
                monster.definition.spriteHeight,1,monster.definition.id=="mutated_guardian" ? .7f : 1);
            return true;
        }
    }
    return DrawAnimalDeath(monster.position,1,monster.animationFacing,monster.definition.spriteHeight,monster.deathTime);
}

bool WorldRenderer::DrawRosterNpc(const NpcState &npc) const
{
    if (npc.identity==0) return false; // Mira keeps the original elder artwork.
    const int visual=npc.identity==20 ? 0 : npc.identity;
    if (visual<0 || visual>=20 || !m_RosterNpcTextures[visual]) return false;
    const Vec2 facing=!m_State || !npc.work.talking ? npc.facing : Vec2{m_State->player.x-npc.position.x,m_State->player.z-npc.position.z};
    const float dx=facing.x-facing.z,dy=(facing.x+facing.z)*.5f;
    const int direction=std::abs(dx)>std::abs(dy) ? (dx<0 ? 1 : 2) : (dy<0 ? 0 : 3);
    const int pose=npc.moving ? (static_cast<int>(npc.phase)%4+4)%4 : 1;
    const auto frame=NpcRosterFrames::Frames[visual][pose*4+direction];
    const float size=GameConstants::Npc::SpriteHeight*frame.scale;
    const Vec2 screen=ToScreen(npc.position);
    DrawShadow(npc.position,32*GameConstants::Npc::SpriteHeight/100,9*GameConstants::Npc::SpriteHeight/100);
    m_Renderer.DrawSprite(m_RosterNpcTextures[visual],screen.x+(.5f-frame.x)*size,
        screen.z+(frame.y-.5f)*size,size,size,direction,pose,4,4,1,1,1,1,0,0,0,1,1,.5f);
    return true;
}

void WorldRenderer::DrawPixelNpc(const NpcState &npc, int variant) const
{
    const float dx = npc.facing.x - npc.facing.z, dy = (npc.facing.x + npc.facing.z) * .5f;
    const int direction = std::abs(dx) > std::abs(dy) ? (dx < 0 ? 1 : 2) : (dy < 0 ? 0 : 3);
    const int frame = npc.moving ? (static_cast<int>(npc.phase) % 4 + 4) % 4 : 1;
    const auto &region = PixelNpcFrames::Frames[variant][frame][direction];
    const float scale = PixelNpcFrames::Scale[variant]*GameConstants::Npc::SpriteHeight/100;
    const Vec2 screen = ToScreen(npc.position);
    DrawShadow(npc.position, 32*GameConstants::Npc::SpriteHeight/100, 9*GameConstants::Npc::SpriteHeight/100);
    const int role=NpcSystem::Role(npc);
    static constexpr float tint[8][3]={{1,1,1},{.85f,.8f,.75f},{.8f,1,.85f},{1,.85f,.65f},
        {.8f,.9f,.7f},{.8f,.85f,1},{1,1,.85f},{.85f,.8f,1}};
    m_Renderer.DrawSprite(m_NpcTextures[variant],
                          screen.x + (region.x + region.width * .5f - region.footX) * scale,
                          screen.z + (region.footY - region.y - region.height * .5f) * scale,
                          region.width * scale, region.height * scale, region.x, region.y,
                          PixelNpcFrames::Width[variant], PixelNpcFrames::Height[variant],
                          1, tint[role][0], tint[role][1], tint[role][2], 0, 0, 0, static_cast<float>(region.width),
                          static_cast<float>(region.height), .5f);
}

void WorldRenderer::DrawHouse(Vec2 position, float red, float green, float blue, int variant) const
{
    const int style = variant % 3;
    if (style > 0 && m_HouseVariants[style - 1] != 0)
    {
        DrawShadow(position, 172, 36, 120);
        DrawPixelSprite(position, m_HouseVariants[style - 1], 220, 220, .10f);
        return;
    }
    if (m_HouseTexture != 0)
    {
        const Vec2 screen = ToScreen(position);
        DrawShadow(position, 172, 36, 120);
        m_Renderer.DrawSprite(m_HouseTexture, screen.x, screen.z + (.5f-m_HousePivotY)*220,
                              220, 220, 0, 0, 1, 1);
        return;
    }
    const std::vector<float> &model = m_ModelCache.LoadOrCreate("house.v1", {158, 48, 88, 76, 103, 58, 23, 43});
    const Vec2 screen = ToScreen(position);
    DrawShadow(position, 172, 36, 120);
    DrawBlock(m_Renderer, screen.x, screen.z + 40, model[0], model[3] + 24, .56f, .43f, .27f);
    DrawCanopy(m_Renderer, screen.x, screen.z + 91, model[0] + 26, model[5] + 26, red, green, blue);
    DrawBlock(m_Renderer, screen.x + 36, screen.z + 107, 21, 45, .27f, .24f, .20f);
    DrawBlock(m_Renderer, screen.x + 36, screen.z + 127, 28, 10, .36f, .33f, .29f);
    DrawBlock(m_Renderer, screen.x + 26, screen.z + 12, model[6], model[7], .23f, .12f, .045f);
    DrawBlock(m_Renderer, screen.x + 31, screen.z + 11, 3, 4, .70f, .54f, .23f);
    DrawBlock(m_Renderer, screen.x - 27, screen.z + 42, 26, 28, .18f, .11f, .055f);
    DrawBlock(m_Renderer, screen.x - 27, screen.z + 43, 19, 19, .86f, .60f, .24f);
    m_Renderer.DrawSolidRect(screen.x - 27, screen.z + 43, 2, 15, 0, .25f, .14f, .065f, 1);
    m_Renderer.DrawSolidRect(screen.x - 27, screen.z + 43, 16, 2, 0, .25f, .14f, .065f, 1);
}

void WorldRenderer::DrawTree(Vec2 position, int variant) const
{
    const Vec2 screen = ToScreen(position);
    if (m_TreeTexture != 0)
    {
        // Export pivot is measured from the image bottom; keep the trunk at the world anchor.
        // Each version's pivot comes from its tree.sprite.json (512 x 640).
        const float spriteHeight = 148.0f + static_cast<float>(variant) * 13.0f;
        const float spriteWidth = spriteHeight * .8f;
        DrawShadow(position, spriteWidth * .65f, 17.0f, spriteHeight * .7f);
        m_Renderer.DrawSprite(m_TreeTexture, screen.x, screen.z + (.5f - m_TreePivotY) * spriteHeight,
                              spriteWidth, spriteHeight, 0, 0, 1, 1, 1,
                              m_PixelTree ? 1.0f : .76f - variant * .015f,
                              m_PixelTree ? 1.0f : .83f, m_PixelTree ? 1.0f : .68f - variant * .02f,
                              std::sin(m_State->time * 1.4f + position.x * .2f + position.z * .3f) * .025f,
                              m_TreePivotY);
        return;
    }
    const std::vector<float> &model = m_ModelCache.LoadOrCreate("tree.v1", {48, 13, 10, 48, 48, 52});
    const float height = 48.0f + static_cast<float>(variant) * 10.0f;
    DrawShadow(position, model[0] * 1.4f, model[1] * 1.6f, height);
    DrawBlock(m_Renderer, screen.x, screen.z + height * .4f, model[2] * 1.8f, height, .36f, .19f, .08f);
    const float sway = std::sin(m_State->time * 1.4f + position.x * .2f + position.z * .3f) * 1.2f;
    DrawCanopy(m_Renderer, screen.x + sway, screen.z + height * .8f, model[4] * 1.6f, model[5], .12f, .34f, .14f);
    DrawCanopy(m_Renderer, screen.x - 9 + sway, screen.z + height + 12, model[4] * 1.3f, model[5] * .9f, .20f, .46f, .18f);
    DrawCanopy(m_Renderer, screen.x + 8 + sway, screen.z + height + 31, model[4], model[5] * .75f, .30f, .57f, .22f);
}

void WorldRenderer::DrawCampfire(Vec2 position) const
{
    const Vec2 screen = ToScreen(position);
    const float pulse = .82f + std::sin(m_State->time * 7.0f) * .08f;
    m_Renderer.DrawEffectRect(screen.x, screen.z + 17, 174, 118, Pi * .25f, 1.0f, .20f, .02f, .17f * pulse, 3);
    m_Renderer.DrawEffectRect(screen.x, screen.z + 20, 132, 98, Pi * .25f, 1.0f, .18f, .015f, .12f * pulse, 3);
    m_Renderer.DrawEffectRect(screen.x, screen.z, 62, 24, 0, .09f, .065f, .04f, .7f, 3);
    if (m_CampfireTexture != 0)
    {
        const int frame = static_cast<int>(m_State->time * 12.0f + std::abs(position.x * 3 + position.z * 5)) % 36;
        m_Renderer.DrawSprite(m_CampfireTexture, screen.x, screen.z + (.5f - .125f) * 160,
                              160, 160, frame % 6, frame / 6, 6, 6);
        return;
    }
    for (int stone = 0; stone < 8; ++stone)
    {
        const float angle = stone * Pi * .25f;
        m_Renderer.DrawEffectRect(screen.x + std::cos(angle) * 24, screen.z + std::sin(angle) * 8,
                                  13, 10, angle * .1f, .32f, .31f, .27f, 1, 17);
    }
    DrawBlock(m_Renderer, screen.x - 6, screen.z + 2, 33, 8, .22f, .12f, .055f);
    DrawBlock(m_Renderer, screen.x + 7, screen.z + 5, 29, 7, .28f, .16f, .075f);
    // Keep flames upright; the shader forms the hot core and rising embers.
    m_Renderer.DrawEffectRect(screen.x, screen.z + 32, 48, 72, 0, 1, .35f, .05f, .95f, 1);
    for (int puff = 0; puff < 4; ++puff)
    {
        const float age = std::fmod(m_State->time * .22f + puff * .25f, 1.0f);
        const float drift = std::sin(age * 4 + position.x) * 9 + age * 18;
        m_Renderer.DrawEffectRect(screen.x + drift, screen.z + 60 + age * 90,
                                  22 + age * 42, 27 + age * 35, 0, .30f, .29f, .26f,
                                  std::sin(age * Pi) * .16f, 16);
    }
}

void WorldRenderer::DrawHerbPatch(Vec2 position) const
{
    const Vec2 screen = ToScreen(position);
    if (m_PropsTexture != 0)
    {
        DrawShadow(position, 22, 6);
        m_Renderer.DrawSprite(m_PropsTexture, screen.x, screen.z + (.5f - .21132453f) * 100,
                              100, 100, 1, 0, 2, 1);
        return;
    }
    m_Renderer.DrawSolidRect(screen.x, screen.z + 7, 42, 14, Pi * .25f, .12f, .24f, .09f, .38f);
    DrawBlock(m_Renderer, screen.x, screen.z + 14, 6, 23, .20f, .45f, .15f);
    DrawCanopy(m_Renderer, screen.x - 7, screen.z + 17, 22, 17, .28f, .68f, .22f);
    DrawCanopy(m_Renderer, screen.x + 6, screen.z + 24, 20, 18, .36f, .78f, .26f);
}

WorldRenderer::GroundChunk WorldRenderer::BuildGroundChunk(int chunkX, int chunkY) const
{
    // Fixed world-space lattice: adjacent chunks share exactly the same edges.
    const int minimumX = chunkX * GroundChunkDots;
    const int minimumY = chunkY * GroundChunkDots;
    GroundChunk chunk;
    const auto noise = [](int x, int y) {
        std::uint32_t value = static_cast<std::uint32_t>(x) * 374761393u +
                              static_cast<std::uint32_t>(y) * 668265263u;
        value = (value ^ (value >> 13)) * 1274126177u;
        return static_cast<float>((value ^ (value >> 16)) & 65535u) / 65535.0f;
    };
    for (int y = minimumY; y < minimumY + GroundChunkDots; ++y)
        for (int x = minimumX; x < minimumX + GroundChunkDots; ++x)
        {
            const float projectedX = (x + .5f) * GroundDotSize;
            const float projectedY = (y + .5f) * GroundDotSize;
            const Vec2 position = {projectedX / TileWidth + projectedY / TileHeight,
                                   projectedY / TileHeight - projectedX / TileWidth};
            const float grain = noise(x, y);
            const float patch = std::sin(position.x * .31f + std::sin(position.z * .19f)) * .5f +
                                std::cos(position.z * .37f) * .3f;
            const float edge = std::sin(position.x * 1.3f + position.z * .7f) * .16f +
                               std::sin(position.z * 2.1f - position.x * .5f) * .09f;
            const float road = RoadDistance(position);
            const float dirt = std::max(0.0f, std::min(1.0f, (.22f + edge - road) / .44f));
            const float shore = Distance(position, m_State->world.lake) - m_State->world.lakeRadius + edge;
            int color = std::max(0, std::min(4, static_cast<int>(2 + patch * 1.5f + (grain - .5f) * 2)));
            if (grain < dirt)
                color = 6 + std::max(0, std::min(5, static_cast<int>(2 + patch + grain * 3)));
            else if (grain > .92f && dirt < .25f)
                color = 5;
            if (shore < .65f)
            {
                const float wet = std::max(0.0f, std::min(1.0f, (.65f - shore) / .80f));
                if (grain < wet)
                    color = 12 + std::min(3, static_cast<int>(grain * 4));
            }
            if (shore < -.35f)
            {
                const float ripple = std::sin(projectedY * .14f + projectedX * .025f);
                color = 16 + std::max(0, std::min(4, static_cast<int>(1.5f + ripple + grain)));
                if (shore > -.70f && grain > .65f)
                    color = 21;
            }
            else if (dirt > .5f && grain > .975f)
                color = noise(x + 7, y - 3) > .5f ? 22 : 23;

            const float left = x * GroundDotSize;
            const float right = (x + 1) * GroundDotSize;
            const float bottom = y * GroundDotSize;
            const float top = (y + 1) * GroundDotSize;
            const float vertices[] = {left, bottom, 0, left, top, 0, right, top, 0,
                                      left, bottom, 0, right, top, 0, right, bottom, 0};
            chunk.batches[color].insert(chunk.batches[color].end(), std::begin(vertices), std::end(vertices));
        }
    return chunk;
}

void WorldRenderer::DrawGround() const
{
    if (m_State->width <= 0 || m_State->height <= 0)
        return;
    const Vec2 origin = ToScreen({0, 0});
    const float worldScale = WorldScale * m_State->height / 720.0f * BossIntro::Zoom(*m_State);
    const float halfWidth = m_State->width / (2.0f * worldScale);
    const float halfHeight = m_State->height / (2.0f * worldScale);
    const int centerX = static_cast<int>(std::floor(-origin.x / GroundChunkSize));
    const int centerY = static_cast<int>(std::floor(-origin.z / GroundChunkSize));
    const int radiusX = static_cast<int>(std::ceil(halfWidth / GroundChunkSize)) + 1;
    const int radiusY = static_cast<int>(std::ceil(halfHeight / GroundChunkSize)) + 1;
    const int minimumX = centerX - radiusX, maximumX = centerX + radiusX + 1;
    const int minimumY = centerY - radiusY, maximumY = centerY + radiusY + 1;
    auto &cache = m_GroundCache;
    if (cache.lake.x != m_State->world.lake.x || cache.lake.z != m_State->world.lake.z ||
        cache.lakeRadius != m_State->world.lakeRadius)
    {
        cache.chunks.clear();
        cache.ready = false;
        cache.lake = m_State->world.lake;
        cache.lakeRadius = m_State->world.lakeRadius;
    }
    if (!cache.ready || cache.minimumX != minimumX || cache.maximumX != maximumX ||
        cache.minimumY != minimumY || cache.maximumY != maximumY)
    {
        // Keep a bounded margin, evict distant chunks, and calculate only new chunks.
        for (auto it = cache.chunks.begin(); it != cache.chunks.end();)
        {
            const auto &key = it->first;
            if (key.first < minimumX || key.first >= maximumX || key.second < minimumY || key.second >= maximumY)
                it = cache.chunks.erase(it);
            else
                ++it;
        }
        for (int y = minimumY; y < maximumY; ++y)
            for (int x = minimumX; x < maximumX; ++x)
                if (cache.chunks.find({x, y}) == cache.chunks.end())
                    cache.chunks.emplace(std::make_pair(x, y), BuildGroundChunk(x, y));

        // One persistent GPU buffer; regroup/upload only when the chunk window changes.
        size_t total = 0;
        for (const auto &entry : cache.chunks)
            for (const auto &batch : entry.second.batches)
                total += batch.size();
        std::vector<float> vertices;
        vertices.reserve(total);
        for (size_t color = 0; color < cache.count.size(); ++color)
        {
            cache.first[color] = static_cast<int>(vertices.size() / 3);
            for (const auto &entry : cache.chunks)
            {
                const auto &batch = entry.second.batches[color];
                vertices.insert(vertices.end(), batch.begin(), batch.end());
            }
            cache.count[color] = static_cast<int>(vertices.size() / 3) - cache.first[color];
        }
        if (cache.buffer == 0)
            glGenBuffers(1, &cache.buffer);
        glBindBuffer(GL_ARRAY_BUFFER, cache.buffer);
        glBufferData(GL_ARRAY_BUFFER, vertices.size() * sizeof(float), vertices.data(), GL_STATIC_DRAW);
        cache.minimumX = minimumX;
        cache.maximumX = maximumX;
        cache.minimumY = minimumY;
        cache.maximumY = maximumY;
        cache.ready = true;
    }
    const float palette[][3] = {
        {.105f, .155f, .075f}, {.125f, .180f, .085f}, {.145f, .200f, .095f},
        {.165f, .220f, .105f}, {.185f, .240f, .115f}, {.225f, .270f, .135f},
        {.245f, .205f, .135f}, {.270f, .225f, .150f}, {.295f, .245f, .165f},
        {.320f, .265f, .180f}, {.345f, .290f, .200f}, {.370f, .315f, .220f},
        {.180f, .190f, .130f}, {.235f, .230f, .160f}, {.290f, .275f, .190f},
        {.340f, .320f, .230f}, {.060f, .165f, .180f}, {.070f, .190f, .205f},
        {.085f, .215f, .230f}, {.110f, .245f, .255f}, {.160f, .290f, .290f},
        {.260f, .355f, .330f}, {.295f, .300f, .235f}, {.400f, .385f, .295f}};

    // Reuse the solid-rectangle shader and submit one batch per palette color instead of per dot.
    m_Renderer.DrawSolidRect(0, 0, 1, 1, 0, palette[0][0], palette[0][1], palette[0][2], 1);
    GLint program = 0;
    glGetIntegerv(GL_CURRENT_PROGRAM, &program);
    const GLint attribute = glGetAttribLocation(program, "a_Position");
    const GLint colorUniform = glGetUniformLocation(program, "u_Color");
    glUniform4f(glGetUniformLocation(program, "u_Trans"), origin.x / halfWidth, origin.z / halfHeight,
                1.0f / halfWidth, 1.0f / halfHeight);
    glUniform1i(glGetUniformLocation(program, "u_EffectType"), 0);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, m_TerrainTexture);
    glUniform1i(glGetUniformLocation(program, "u_TerrainTexture"), 0);
    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, m_DesertSandTexture);
    glUniform1i(glGetUniformLocation(program, "u_DesertTexture"), 1);
    glUniform1i(glGetUniformLocation(program, "u_HasDesertTexture"), m_DesertSandTexture != 0);
    glActiveTexture(GL_TEXTURE0);
    std::array<std::array<float,4>, 2> desertBounds = {};
    int desertCount = 0;
    for (const auto &region : GameContent::Get().story.regions)
        if (WorldBiomes::IsDesertRegion(region.id) && desertCount < 2)
            desertBounds[desertCount++] = {{region.minimumX,region.minimumZ,region.maximumX,region.maximumZ}};
    glUniform1i(glGetUniformLocation(program,"u_DesertCount"),desertCount);
    glUniform4fv(glGetUniformLocation(program,"u_DesertBounds[0]"),desertCount,desertBounds[0].data());
    glUniform1i(glGetUniformLocation(program, "u_PixelTerrain"), m_PixelTerrain);
    glUniform2f(glGetUniformLocation(program, "u_TerrainTileSize"), TileWidth, TileHeight);
    std::array<Vec2, GameContent::MaxRoadHouses> houses = {}, bends = {};
    std::array<float, GameContent::MaxRoadHouses> junctions = {};
    for (size_t index = 0; index < Map().houses.size(); ++index)
    {
        houses[index] = Map().houses[index].position;
        bends[index] = Map().houses[index].roadBend;
        junctions[index] = Map().houses[index].junction;
    }
    const int houseCount = static_cast<int>(Map().houses.size());
    glUniform1i(glGetUniformLocation(program, "u_RoadHouseCount"), houseCount);
    glUniform2fv(glGetUniformLocation(program, "u_RoadHouses[0]"), houseCount, &houses[0].x);
    glUniform2fv(glGetUniformLocation(program, "u_RoadBends[0]"), houseCount, &bends[0].x);
    glUniform1fv(glGetUniformLocation(program, "u_RoadJunctions[0]"), houseCount, junctions.data());
    glUniform2f(glGetUniformLocation(program, "u_RoadPlaza"), Map().noticeBoard.x, Map().noticeBoard.z-2);
    std::array<Vec2, GameContent::MaxCampfires> fires = {};
    for (size_t index = 0; index < Map().campfires.size(); ++index)
        fires[index] = Map().campfires[index].position;
    const int fireCount = static_cast<int>(Map().campfires.size());
    glUniform1i(glGetUniformLocation(program, "u_CampfireCount"), fireCount);
    glUniform2fv(glGetUniformLocation(program, "u_Campfires[0]"), fireCount, &fires[0].x);
    std::array<std::array<float,4>, GameContent::MaxStoryRegions> regionBounds = {};
    std::array<std::array<float,3>, GameContent::MaxStoryRegions> regionColors = {};
    const auto &regions = GameContent::Get().story.regions;
    for (size_t index = 0; index < regions.size(); ++index)
    {
        const auto &region = regions[index];
        regionBounds[index] = {{region.minimumX,region.minimumZ,region.maximumX,region.maximumZ}};
        regionColors[index] = region.color;
    }
    const int regionCount = static_cast<int>(regions.size());
    glUniform1i(glGetUniformLocation(program,"u_RegionCount"),regionCount);
    glUniform4fv(glGetUniformLocation(program,"u_RegionBounds[0]"),regionCount,regionBounds[0].data());
    glUniform3fv(glGetUniformLocation(program,"u_RegionColors[0]"),regionCount,regionColors[0].data());
    glBindBuffer(GL_ARRAY_BUFFER, cache.buffer);
    glEnableVertexAttribArray(attribute);
    glVertexAttribPointer(attribute, 3, GL_FLOAT, GL_FALSE, sizeof(float) * 3, nullptr);
    for (size_t index = 0; index < cache.count.size(); ++index)
    {
        if (cache.count[index] == 0)
            continue;
        const bool texturedLand = m_TerrainTexture != 0 && (index < 16 || index >= 22);
        glUniform1i(glGetUniformLocation(program, "u_EffectType"), texturedLand ? 6 : 0);
        glUniform1i(glGetUniformLocation(program, "u_TerrainColumn"), index < 6 ? 0 : (index < 12 ? 1 : 2));
        glUniform4f(colorUniform, palette[index][0], palette[index][1], palette[index][2], 1);
        glDrawArrays(GL_TRIANGLES, cache.first[index], cache.count[index]);
    }
    glDisableVertexAttribArray(attribute);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    glUniform1i(glGetUniformLocation(program, "u_EffectType"), 0);
    // A world-space circle projects to an ellipse; animate its entire surface on the GPU.
    if (cache.lakeRadius > 0)
    {
        const Vec2 screen = ToScreen(cache.lake);
        const float width = cache.lakeRadius * TileWidth * std::sqrt(2.0f);
        const float height = cache.lakeRadius * TileHeight * std::sqrt(2.0f);
        if (std::abs(screen.x) <= halfWidth + width * .5f &&
            std::abs(screen.z) <= halfHeight + height * .5f)
            m_Renderer.DrawEffectRect(screen.x, screen.z, width, height, 0, .08f, .24f, .26f, .9f, 2);
    }
}

bool WorldRenderer::DrawDesertAnimal(const AnimalState &animal) const
{
    if (animal.column<3 || animal.column>4) return false;
    const int species=animal.column-3;
    const auto texture=m_DesertAnimalTextures[species];
    if (!texture) return false;
    const float dx=animal.facing.x-animal.facing.z, dy=(animal.facing.x+animal.facing.z)*.5f;
    const int direction=std::abs(dx)>std::abs(dy) ? (dx<0 ? 1 : 2) : (dy<0 ? 0 : 3);
    const int walk=(static_cast<int>(m_State->time*(animal.fleeTime>0 ? 14 : 6)+animal.phase)%4+4)%4;
    const int pose=animal.health<=0 ? 5 : animal.hitFlash>0 ? 4 : walk;
    const auto &frame=DesertAnimalFrames::Frames[species][pose*4+direction];
    const float scale=(species==0 ? 42.0f : 140.0f)*frame.scale;
    const auto p=ToScreen(animal.position);
    DrawShadow(animal.position,species==0 ? 32.0f : 75.0f,8);
    m_Renderer.SetSpriteFlash(animal.health>0 ? animal.hitFlash/GameConstants::Feedback::MonsterFlashDuration : 0);
    m_Renderer.DrawSprite(texture,p.x+(frame.width*.5f-frame.footX)*scale,
        p.z+(frame.footY-frame.height*.5f)*scale,frame.width*scale,frame.height*scale,
        frame.x,frame.y,DesertAnimalFrames::TextureWidths[species],DesertAnimalFrames::TextureHeights[species],
        1,1,1,1,0,0,0,static_cast<float>(frame.width),static_cast<float>(frame.height),.5f);
    m_Renderer.SetSpriteFlash(0);
    return true;
}

void WorldRenderer::DrawTerrain() const
{
    const auto stone=m_Renderer.UiTexture(L"./Assets/PixelArt/World/frontier-sandstone-steps-v2.png");
    m_Renderer.DrawSolidRect(0,0,0,0,0,1,1,1,0);
    GLint program=0,previousUnit=0,previousTexture=0;
    glGetIntegerv(GL_CURRENT_PROGRAM,&program);
    glGetIntegerv(GL_ACTIVE_TEXTURE,&previousUnit);
    glActiveTexture(GL_TEXTURE2);
    glGetIntegerv(GL_TEXTURE_BINDING_2D,&previousTexture);
    glBindTexture(GL_TEXTURE_2D,stone);
    glUniform1i(glGetUniformLocation(program,"u_StepTexture"),2);
    glActiveTexture(previousUnit);
    const auto masonry=[&](float x,float y,const float *basis,bool sand,bool wall,float u,float v,float du,float dv) {
        glUseProgram(program);
        glUniform4f(glGetUniformLocation(program,"u_StepUV"),u,v,du,dv);
        const float shade=(wall ? .53f : 1.0f)*(sand ? 1.0f : .96f);
        m_Renderer.DrawEffectRect(x,y,1,1,0,shade,shade,shade,1,stone ? 23 : 0,basis);
    };
    for (const auto &strip : Map().terrain)
    {
        const float length=TerrainGeometry::Length(strip);
        const Vec2 center={(strip.start.x+strip.end.x)*.5f,(strip.start.z+strip.end.z)*.5f};
        if (Distance(center,BossIntro::Focus(*m_State))>length*.5f+50) continue;
        const Vec2 d={(strip.end.x-strip.start.x)/length,(strip.end.z-strip.start.z)/length};
        const Vec2 n={-d.z,d.x};
        const int segments=static_cast<int>(std::ceil(std::max(length/.65f,strip.height*24)));
        const float stepHeight=strip.height/std::ceil(strip.height/.65f);
        const auto stairHeight=[&](Vec2 p) {
            return std::floor(TerrainGeometry::Height(strip,p)/stepHeight+.5f)*stepHeight;
        };
        // Finish lower layers first so a later ravine tile cannot cover an elevated path.
        for (int layer=0;layer<4;++layer)
        for (int order=0;order<segments;++order)
        {
            const int index=d.x+d.z>0 ? segments-1-order : order;
            const float t0=index/static_cast<float>(segments),t1=(index+1)/static_cast<float>(segments);
            const Vec2 a={strip.start.x+d.x*length*t0,strip.start.z+d.z*length*t0};
            const Vec2 b={strip.start.x+d.x*length*t1,strip.start.z+d.z*length*t1};
            const Vec2 mid={(a.x+b.x)*.5f,(a.z+b.z)*.5f};
            const float ha=TerrainGeometry::Height(strip,a);
            const float h=stairHeight(mid);
            const float ax=(b.x-a.x-b.z+a.z)*TileWidth*.25f;
            const float ay=(b.x-a.x+b.z-a.z)*TileHeight*.25f;
            const auto floor=ToScreen(mid);
            if (layer==0 && strip.kind!=0)
            {
                // Keep the original ground visible; only soften the structure's contact shadow.
                const float width=strip.halfWidth+1;
                const float basis[]={ax*3,ay*3,(n.x-n.z)*TileWidth*.5f*width,(n.x+n.z)*TileHeight*.5f*width};
                m_Renderer.DrawEffectRect(floor.x,floor.z-WorldLayout::GroundHeight(mid)*TerrainGeometry::HeightPixels,
                    1,1,0,.16f,.13f,.10f,.10f*h/strip.height,3,basis);
            }
            if (layer==0) continue;
            if (layer==1 && strip.kind==0)
            {
                for (int side : {-1,1})
                    for (int band=0;band<3;++band)
                    {
                        const float inner=strip.halfWidth+band*2;
                        const Vec2 sideCenter={mid.x+n.x*(inner+1)*side,mid.z+n.z*(inner+1)*side};
                        const float ih=h*(1-TerrainGeometry::Smooth(band/3.0f));
                        const float oh=h*(1-TerrainGeometry::Smooth((band+1)/3.0f));
                        const auto p=ToScreen(sideCenter);
                        const float shoulder[]={ax,ay,(n.x-n.z)*TileWidth*.5f*side,
                            (n.x+n.z)*TileHeight*.5f*side+(oh-ih)*TerrainGeometry::HeightPixels*.5f};
                        m_Renderer.DrawEffectRect(p.x,p.z+((ih+oh)*.5f-WorldLayout::GroundHeight(sideCenter))*TerrainGeometry::HeightPixels,
                            1,1,0,.28f+band*.025f,.30f+band*.025f,.24f+band*.02f,1,0,shoulder);
                    }
            }
            else if (layer==1) for (int side : {-1,1})
            {
                const Vec2 edge={mid.x+n.x*strip.halfWidth*side,mid.z+n.z*strip.halfWidth*side};
                const auto p=ToScreen(edge);
                const float basis[]={ax,ay,0,h*TerrainGeometry::HeightPixels*.5f};
                const bool sand=WorldBiomes::IsDesert(mid);
                masonry(p.x,p.z+(h*.5f-WorldLayout::GroundHeight(edge))*TerrainGeometry::HeightPixels,
                    basis,sand,true,t0*length/4,0,(t1-t0)*length/4,h/4);
            }
            if (layer==3 && index>0)
            {
                const Vec2 previousMid={a.x-d.x*length/segments*.5f,a.z-d.z*length/segments*.5f};
                const float previousHeight=stairHeight(previousMid);
                if (std::abs(h-previousHeight)>.001f)
                {
                    const auto p=ToScreen(a);
                    const float riser[]={(n.x-n.z)*TileWidth*.5f*strip.halfWidth,
                        (n.x+n.z)*TileHeight*.5f*strip.halfWidth,0,std::abs(h-previousHeight)*TerrainGeometry::HeightPixels*.5f};
                    masonry(p.x,p.z+((h+previousHeight)*.5f-ha)*TerrainGeometry::HeightPixels,
                        riser,WorldBiomes::IsDesert(a),true,0,previousHeight/4,strip.halfWidth*.5f,std::abs(h-previousHeight)/4);
                    // Bevel and contact shadow keep even nearly edge-on steps readable.
                    const float sign=h>previousHeight ? 1.0f : -1.0f;
                    const Vec2 lip={a.x+d.x*.07f*sign,a.z+d.z*.07f*sign};
                    const auto lipScreen=ToScreen(lip);
                    const float edge[]={(n.x-n.z)*TileWidth*.5f*strip.halfWidth,
                        (n.x+n.z)*TileHeight*.5f*strip.halfWidth,
                        d.x*TileWidth*.035f-d.z*TileWidth*.035f,(d.x+d.z)*TileHeight*.035f};
                    m_Renderer.DrawEffectRect(lipScreen.x,lipScreen.z+
                        (std::max(h,previousHeight)-WorldLayout::GroundHeight(lip))*TerrainGeometry::HeightPixels,
                        1,1,0,.78f,.85f,.91f,1,0,edge);
                    const Vec2 shadow={a.x-d.x*.10f*sign,a.z-d.z*.10f*sign};
                    const auto shadowScreen=ToScreen(shadow);
                    m_Renderer.DrawEffectRect(shadowScreen.x,shadowScreen.z+
                        (std::min(h,previousHeight)-WorldLayout::GroundHeight(shadow))*TerrainGeometry::HeightPixels,
                        1,1,0,.24f,.29f,.35f,.85f,0,edge);
                }
            }
            if (layer!=2) continue;
            // Horizontal treads and vertical risers share the world's 2:1 isometric axes.
            const float basis[]={ax,ay,
                (n.x-n.z)*TileWidth*.5f*strip.halfWidth,(n.x+n.z)*TileHeight*.5f*strip.halfWidth};
            const bool sand=WorldBiomes::IsDesert(mid);
            const float topY=floor.z+(h-WorldLayout::GroundHeight(mid))*TerrainGeometry::HeightPixels;
            masonry(floor.x,topY,basis,sand,false,t0*length/4,0,(t1-t0)*length/4,strip.halfWidth*.5f);
            for (int side : {-1,1})
            {
                const float inset=strip.halfWidth-.10f;
                const float rim[]={ax,ay,(n.x-n.z)*TileWidth*.05f,(n.x+n.z)*TileHeight*.05f};
                m_Renderer.DrawEffectRect(floor.x+(n.x-n.z)*TileWidth*.5f*inset*side,
                    topY+(n.x+n.z)*TileHeight*.5f*inset*side,
                    1,1,0,.76f,.83f,.89f,1,0,rim);
            }
        }
        if (m_TerrainPropsTexture)
        {
            const int variant=strip.kind==0 ? 0 : strip.kind==1 ? 1 : WorldBiomes::IsDesert(center) ? 3 : 2;
            const auto &frame=TerrainPropFrames::Frames[variant];
            const Vec2 prop={center.x+n.x*(strip.halfWidth+11),center.z+n.z*(strip.halfWidth+11)};
            const auto p=ToScreen(prop);
            const float height=strip.kind==1 ? 175.0f : 300.0f;
            const float scale=height/frame.bodyHeight;
            m_Renderer.DrawSprite(m_TerrainPropsTexture,p.x+(frame.width*.5f-frame.footX)*scale,
                p.z+(frame.footY-frame.height*.5f)*scale,frame.width*scale,frame.height*scale,
                frame.x,frame.y,TerrainPropFrames::TextureWidth,TerrainPropFrames::TextureHeight,
                1,1,1,1,0,0,0,static_cast<float>(frame.width),static_cast<float>(frame.height),.5f);
        }
    }
    glActiveTexture(GL_TEXTURE2);
    glBindTexture(GL_TEXTURE_2D,previousTexture);
    glActiveTexture(previousUnit);
}

void WorldRenderer::RenderWorld(const GameState &state)
{
    m_Renderer.SetDamageFeedback(state.playerHitTime);
    m_Renderer.SetAttackFeedback(state.attackHitTime);
    m_State = &state;
    const float viewZoom=state.prologueTime>=0 ? PrologueSystem::ViewZoom(state) : BossIntro::Zoom(state);
    m_Renderer.SetWorldScale(WorldScale * state.height / 720.0f * viewZoom);
    DrawGround();
    DrawTerrain();
    if (NaturalDisasters::Threat(state))
    {
        const auto disc=[&](Vec2 world,float radius,float r,float g,float b,float alpha,int effect) {
            const auto p=ToScreen(world);
            const float basis[]={TileWidth*.5f*radius,TileHeight*.5f*radius,-TileWidth*.5f*radius,TileHeight*.5f*radius};
            m_Renderer.DrawEffectRect(p.x,p.z,1,1,0,r,g,b,alpha,effect,basis);
        };
        const Vec2 center=NaturalDisasters::Center(state);
        const float radius=NaturalDisasters::Radius(state);
        const bool active=NaturalDisasters::Phase(state)==NaturalDisasters::Active;
        const int kind=NaturalDisasters::Kind(state);
        const float colors[][3]={{.4f,.65f,1},{.1f,.45f,1},{1,.2f,.02f},{.7f,.45f,.15f},{.9f,.7f,.2f}};
        disc(center,radius,colors[kind][0],colors[kind][1],colors[kind][2],active ? .26f : .12f,3);
        for (int i=0;i<40;++i)
        {
            const float angle=i*2*Pi/40;
            const Vec2 p={center.x+std::cos(angle)*radius,center.z+std::sin(angle)*radius};
            disc(p,.45f,1,.45f,.08f,.7f,3);
            if (active && kind==NaturalDisasters::Wildfire && i%4==0)
            {
                const auto screen=ToScreen(p);
                m_Renderer.DrawEffectRect(screen.x,screen.z+24,40,60,0,1,.35f,.05f,.75f,1);
            }
        }
        disc(NaturalDisasters::Shelter(state),5,.15f,.95f,.5f,.35f,3);
        disc(state.world.elder,3,.15f,.95f,.5f,.35f,3);
        DrawQuestGlimmer(NaturalDisasters::Shelter(state),90,state.time);
        if (NaturalDisasters::Timer(state,"impact")>0)
            disc(NaturalDisasters::Find(state,"impact")->position,kind==NaturalDisasters::Earthquake ? radius : 3.5f,1,.15f,.05f,.6f,3);
    }
    enum class DrawType { House, Tree, Campfire, Npc, Animal, Tracks, Herb, Monster, Player, NoticeBoard, Decoration, Scenery, Investigation, StoryMarker, GatherNode, FieldMonster, Companion, Prologue, RegionalSite, RegionalEnemy, RegionalGather, RaidMonster, EventSite, Horse, RepeatRescue, AdventureEnemy, AdventureMarker };
    struct DrawItem { Vec2 position; DrawType type; int index; };
    const auto adventureEnemies=AdventureLife::Enemies(state);
    const auto adventureMarkers=AdventureLife::Markers(state);
    std::vector<DrawItem> items;
    std::vector<const RegionSite *> regionalSites;
    std::vector<const RegionEnemy *> regionalEnemies;
    std::vector<const RegionGather *> regionalGathers;
    for (const auto &entry:state.regions)
    {
        for (const auto &site:entry.second.sites)
        { regionalSites.push_back(&site); items.push_back({site.position,DrawType::RegionalSite,static_cast<int>(regionalSites.size())-1}); }
        for (const auto &enemy:entry.second.enemies) if (!enemy.collected)
        { regionalEnemies.push_back(&enemy); items.push_back({enemy.monster.position,DrawType::RegionalEnemy,static_cast<int>(regionalEnemies.size())-1}); }
        for (const auto &gather:entry.second.gathers) if (gather.timer<=0)
        { regionalGathers.push_back(&gather); items.push_back({gather.position,DrawType::RegionalGather,static_cast<int>(regionalGathers.size())-1}); }
    }
    for (size_t i=0;i<adventureEnemies.size();++i)
        items.push_back({adventureEnemies[i].second.position,DrawType::AdventureEnemy,static_cast<int>(i)});
    for (size_t i=0;i<adventureMarkers.size();++i)
        items.push_back({adventureMarkers[i].first,DrawType::AdventureMarker,static_cast<int>(i)});
    for (size_t i=0;i<state.eventMonsters.size();++i)
        items.push_back({state.eventMonsters[i].monster.position,DrawType::RaidMonster,static_cast<int>(i)});
    if (state.trackingActive && state.trackingStep<3)
        items.push_back({AdventureEvents::TrackSites[state.trackingStep],DrawType::EventSite,0});
    if (state.festivalStage==2)
        for (int i=0;i<3;++i) items.push_back({AdventureEvents::LanternSites[i],DrawType::EventSite,i+1});
    if (state.festivalStage==3) items.push_back({AdventureEvents::FestivalTarget(),DrawType::EventSite,4});
    for (int index : WorldStreaming::Indices(state,4))
        items.push_back({Map().houses[index].position, DrawType::House, index});
    items.push_back({Map().noticeBoard, DrawType::NoticeBoard, 0});
    for (int index : WorldStreaming::Indices(state,5))
        if (Distance(WorldLayout::Trees()[index].position, state.world.lake) > state.world.lakeRadius + .5f)
            items.push_back({WorldLayout::Trees()[index].position, DrawType::Tree, index});
    for (int index : WorldStreaming::Indices(state,6))
        if (Distance(WorldLayout::Landmarks()[index].position, state.world.lake) > state.world.lakeRadius + .5f)
            items.push_back({WorldLayout::Landmarks()[index].position, DrawType::Scenery, index});
    for (const auto &campfire : Map().campfires)
        items.push_back({campfire.position, DrawType::Campfire, 0});
    // Stable world cells: camera movement never changes an existing decoration's placement.
    const Vec2 focus = BossIntro::Focus(state);
    const int centerX = static_cast<int>(std::floor(focus.x / 1.4f));
    const int centerZ = static_cast<int>(std::floor(focus.z / 1.4f));
    const int radius = static_cast<int>(std::ceil((10.0f + 5.0f * state.width /
        std::max(1.0f, static_cast<float>(state.height))) / BossIntro::Zoom(state)));
    for (int z = centerZ - radius; z <= centerZ + radius; ++z)
        for (int x = centerX - radius; x <= centerX + radius; ++x)
        {
            std::uint32_t seed = static_cast<std::uint32_t>(x) * 374761393u + static_cast<std::uint32_t>(z) * 668265263u;
            seed = (seed ^ (seed >> 13)) * 1274126177u;
            const Vec2 p = {(x + .15f + (seed & 255u) / 365.0f) * 1.4f,
                            (z + .15f + ((seed >> 8) & 255u) / 365.0f) * 1.4f};
            if (p.x < state.world.minimumCoordinate || p.x > state.world.maximumCoordinate ||
                p.z < state.world.minimumCoordinate || p.z > state.world.maximumCoordinate) continue;
            if (WorldLayout::IsBlocked(p)) continue;
            const Vec2 screen = ToScreen(p);
            const float scale = WorldScale * state.height / 720.0f * BossIntro::Zoom(state);
            if (std::abs(screen.x) * scale > state.width * .5f + 30 ||
                std::abs(screen.z) * scale > state.height * .5f + 35 ||
                Distance(p, state.world.lake) < state.world.lakeRadius + .35f)
                continue;
            bool occupied = false;
            for (const auto &house : Map().houses)
                occupied |= Distance(p, house.position) < 2.1f;
            for (const auto &fire : Map().campfires)
                occupied |= Distance(p, fire.position) < .7f;
            if (occupied)
                continue;
            const float road = RoadDistance(p);
            const float patch = std::sin(p.x * .65f + std::sin(p.z * .4f)) * std::cos(p.z * .53f);
            if (road > .15f && seed % 5 < 2 && patch > -.15f)
                items.push_back({p, DrawType::Decoration, static_cast<int>(seed % 10)});
            else if (road > -.35f && seed % 3 == 0)
                items.push_back({p, DrawType::Decoration, 8 + static_cast<int>(seed % 2)});
        }
    for (int index : WorldStreaming::Indices(state,0))
        items.push_back({state.npcs[index].position, DrawType::Npc, index});
    for (int index : WorldStreaming::Indices(state,1))
        items.push_back({state.animals[index].position, DrawType::Animal, index});
    for (int i : WorldStreaming::Indices(state,3))
        if (!state.fieldMonsters[i].collected)
            items.push_back({state.fieldMonsters[i].monster.position,DrawType::FieldMonster,static_cast<int>(i)});
    if (state.baseLevels[3]>0) items.push_back({state.companion,DrawType::Companion,0});
    if (RepeatRescueSystem::Active(state))
        items.push_back({RepeatRescueSystem::Find(state)->position,DrawType::RepeatRescue,0});
    if (state.prologueTime>=PrologueSystem::RoadEnd && state.prologueTime<PrologueSystem::EscapeEnd)
        items.push_back({PrologueSystem::PredatorPosition(state,state.prologueTime),DrawType::Prologue,0});
    if (state.prologueTime>=PrologueSystem::ImpactTime && state.prologueTime<PrologueSystem::TheftTime)
        items.push_back({PrologueSystem::PlayerPosition(state,PrologueSystem::ImpactTime),DrawType::Prologue,1});
    items.push_back({state.world.tracks, DrawType::Tracks, 0});
    if (state.quest == QuestStage::Herb || (state.herbRegrowTime <= 0 &&
        state.quest != QuestStage::Elder && state.quest != QuestStage::Tracks))
        items.push_back({state.world.herb, DrawType::Herb, 0});
    if (state.quest == QuestStage::Hunt || state.quest == QuestStage::Trophy || StorySystem::IsHunting(state) || StorySystem::HasDrop(state))
        items.push_back({state.monster.position, DrawType::Monster, 0});
    const auto &storySteps = GameContent::Get().story.steps;
    for (int index = 0; index < static_cast<int>(storySteps.size()); ++index)
        if (InvestigationSprites::Find(storySteps[index].id) >= 0)
            items.push_back({storySteps[index].position, DrawType::Investigation, index});
    if (StorySystem::Current(state) && !StorySystem::IsHunting(state) && !StorySystem::HasDrop(state) &&
        InvestigationSprites::Find(StorySystem::Current(state)->id) < 0)
        items.push_back({StorySystem::Target(state),DrawType::StoryMarker,0});
    items.push_back({state.player, DrawType::Player, 0});
    if (state.horse.visible && !state.horse.mounted)
        items.push_back({state.horse.position, DrawType::Horse, 0});
    for (int index : WorldStreaming::Indices(state,2))
    {
        const auto &node = state.gatherNodes[index];
        const auto screen = ToScreen(node.position);
        const float scale = WorldScale * state.height / 720.0f * BossIntro::Zoom(state);
        if (std::abs(screen.x)*scale > state.width*.5f+160 || std::abs(screen.z)*scale > state.height*.5f+180) continue;
        items.push_back({node.position, DrawType::GatherNode, static_cast<int>(index)});
    }

    const float cullScale = WorldScale * state.height / 720.0f * viewZoom;
    items.erase(std::remove_if(items.begin(), items.end(), [&](const DrawItem &item) {
        if (state.prologueTime>=0)
        {
            // Keep tutorial markers and unrelated fights out of the opening scene.
            switch (item.type)
            {
            case DrawType::House: case DrawType::Tree: case DrawType::Campfire:
            case DrawType::Decoration: case DrawType::Scenery: case DrawType::Player: case DrawType::Prologue: break;
            case DrawType::Npc: if (state.prologueTime<PrologueSystem::CampTime) return true; break;
            default: return true;
            }
        }
        if (item.type!=DrawType::Player && item.type!=DrawType::Monster && item.type!=DrawType::Companion &&
            item.type!=DrawType::Prologue && !WorldStreaming::Active(state,item.position)) return true;
        if (item.type != DrawType::House && item.type != DrawType::Tree &&
            item.type != DrawType::Campfire && item.type != DrawType::Npc && item.type != DrawType::Animal)
            return false;
        // Conservative anchor bounds include bodies, cast shadows, labels and campfire smoke.
        float extent = 384.0f;
        if (item.type == DrawType::Tree)
            extent = std::max(extent, 240.0f + std::abs(WorldLayout::Trees()[item.index].variant) * 24.0f);
        if (item.type == DrawType::Npc)
            extent = std::max(extent, GameConstants::Npc::SpriteHeight * 4.0f);
        const Vec2 screen = ToScreen(item.position);
        return (std::abs(screen.x) - extent) * cullScale > state.width * .5f ||
               (std::abs(screen.z) - extent) * cullScale > state.height * .5f;
    }), items.end());

    // Higher screen coordinates are farther away. Draw them first so foreground objects cover them.
    std::sort(items.begin(), items.end(), [this](const DrawItem &left, const DrawItem &right) {
        return ToScreen(left.position).z > ToScreen(right.position).z;
    });
    for (const DrawItem &item : items)
    {
        ApplyLocalLight(m_Renderer, item.position, state.time);
        switch (item.type)
        {
        case DrawType::AdventureMarker:
        {
            DrawQuestGlimmer(item.position,80,state.time);
            const auto p=ToScreen(item.position);
            if (Distance(state.player,item.position)<16)
                m_Renderer.DrawLabel(state.width*.5f+p.x,state.height*.5f+p.z+90,
                    adventureMarkers[item.index].second.c_str(),.7f,1,.8f,.65f,1,true);
            break;
        }
        case DrawType::RegionalSite:
        {
            const auto &site=*regionalSites[item.index];
            if (site.kind==0)
            {
                NpcState npc={}; npc.position=site.position; npc.identity=20; npc.facing={state.player.x-site.position.x,state.player.z-site.position.z};
                if (!DrawRosterNpc(npc)) DrawSprite(site.position,2,0,52,78,true);
            }
            else if (site.kind==1 && m_HouseVariants[0]) DrawPixelSprite(site.position,m_HouseVariants[0],130,145,.85f);
            else DrawInvestigation(site.position,site.kind==2 ? 0 : 7);
            if (Distance(state.player,site.position)<10)
            {
                const auto p=ToScreen(site.position);
                m_Renderer.DrawLabel(state.width*.5f+p.x,state.height*.5f+p.z+110,site.name.c_str(),.8f,.95f,1,.6f,1,true);
            }
            break;
        }
        case DrawType::RegionalGather:
        {
            const auto &node=*regionalGathers[item.index];
            const auto texture=m_Renderer.UiTexture(ItemTexture(static_cast<ItemId>(node.item)));
            const auto p=ToScreen(node.position);
            if (texture) m_Renderer.DrawSprite(texture,p.x,p.z+18,50,50,0,0,1,1);
            break;
        }
        case DrawType::EventSite:
        {
            const auto p=ToScreen(item.position);
            if (item.index==0) DrawInvestigation(item.position,0);
            else if (item.index==4)
            {
                m_Renderer.DrawSolidRect(p.x,p.z+28,9,55,0,.5f,.31f,.12f,1);
                m_Renderer.DrawEffectRect(p.x,p.z+50,30,30,0,.95f,.55f,.2f,1,3);
            }
            else
            {
                const bool lit=state.festivalScore & (1<<(item.index-1));
                m_Renderer.DrawSolidRect(p.x,p.z+20,5,40,0,.45f,.3f,.12f,1);
                m_Renderer.DrawEffectRect(p.x,p.z+45,20,25,0,1,lit ? .8f : .3f,.15f,1,15);
            }
            m_Renderer.DrawLabel(state.width*.5f+p.x,state.height*.5f+p.z+85,
                item.index==0 ? L"추적 흔적 · E 조사" : item.index==4 ? L"축제 훈련 표적" : L"축제 등불 · E",1,.85f,.4f,.5f,1,true);
            break;
        }
        case DrawType::Prologue:
        {
            const float t=state.prologueTime;
            const auto p=ToScreen(item.position);
            if (item.index==1)
            {
                const float scatter=PrologueSystem::Progress(t,PrologueSystem::ImpactTime,PrologueSystem::ImpactTime+.5f);
                const float bounce=std::sin(scatter*Pi)*12;
                DrawShadow(item.position,44,9);
                if (m_PrologueEquipmentTexture)
                    m_Renderer.DrawSprite(m_PrologueEquipmentTexture,p.x+36*scatter,p.z+19+bounce,68,61,
                        145,190,1254,1254,1,1,1,1,0,0,-.15f,1017,910,.5f);
                break;
            }
            const Vec2 aim=PrologueSystem::PredatorFacing(state,t);
            // Positive projected Y points away from the camera: atlas column 3 is the rear view.
            const int column=PrologueSystem::PredatorDirection(aim);
            const bool charging=t>=PrologueSystem::ChargeStart && t<PrologueSystem::ImpactTime+.25f;
            const bool moving=t<PrologueSystem::ChargeStart || t>=PrologueSystem::EscapeStart;
            const float fps=t>=PrologueSystem::EscapeStart ? 14.0f : 8.0f;
            const int row=charging ? 3 : moving ? 1+static_cast<int>(t*fps)%2 : 0;
            DrawShadow(item.position,40,12);
            if (m_PredatorTexture)
                m_Renderer.DrawSprite(m_PredatorTexture,p.x,p.z+46,120,120,column,row,4,4,
                    PrologueSystem::Progress(t,PrologueSystem::RoadEnd,PrologueSystem::RoadEnd+.3f),1,1,1,0,0,0,1,1,.5f);
            else DrawPixelAnimal(item.position,1,aim,static_cast<int>(t*8)%4,100);
            break;
        }
        case DrawType::Companion:
            DrawSprite(item.position,2,0,52,78,true);
            break;
        case DrawType::RepeatRescue:
        {
            const auto *rescue=RepeatRescueSystem::Find(state);
            NpcState npc={}; npc.position=item.position; npc.identity=7;
            npc.facing={state.player.x-item.position.x,state.player.z-item.position.z};
            npc.moving=rescue->health==2 && Navigation::Distance(item.position,state.player)>1 &&
                Navigation::Distance(item.position,state.player)<15 && !RepeatRescueSystem::Threatened(state,item.position);
            if (!DrawRosterNpc(npc)) DrawSprite(item.position,2,0,52,78,true);
            DrawQuestGlimmer(item.position,90,state.time);
            const auto screen=ToScreen(item.position);
            m_Renderer.DrawLabel(screen.x,screen.z+86,rescue->health==1 ? L"조난자 · E 동행" : L"구조 동행인 · 장로에게 호송",
                .95f,.85f,.55f,.7f,1,true);
            break;
        }
        case DrawType::AdventureEnemy:
        case DrawType::FieldMonster:
        case DrawType::RegionalEnemy:
        case DrawType::RaidMonster:
        {
            const auto &monster=item.type==DrawType::AdventureEnemy ? adventureEnemies[item.index].second :
                item.type==DrawType::FieldMonster ? state.fieldMonsters[item.index].monster :
                item.type==DrawType::RegionalEnemy ? regionalEnemies[item.index]->monster : state.eventMonsters[item.index].monster;
            MonsterDrawContext context={&m_Renderer,[this](Vec2 p){return ToScreen(p);},
                [this,&state,&monster](Vec2 p,int,int,float,float,bool) {
                    if (DrawMonsterDeath(monster)) return;
                    const Vec2 aim=monster.chatPattern>=0 ? monster.animationFacing : Vec2{state.player.x-p.x,state.player.z-p.z};
                    const unsigned int texture=monster.definition.id=="forest_predator" ? m_PredatorTexture :
                        MonsterSystem::IsEcologyGuardian(monster) ? m_EcologyGuardianTexture : 0;
                    if (texture)
                    {
                        const float dx=aim.x-aim.z,dz=-(aim.x+aim.z),size=monster.definition.spriteHeight;
                        const int column=std::abs(dx)>std::abs(dz) ? (dx<0 ? 1 : 2) : (dz<0 ? 0 : 3);
                        const int row=monster.chatPattern>=0 ? 3 : 1+static_cast<int>(state.time*7)%2;
                        const Vec2 screen=ToScreen(p);
                        DrawShadow(p,size*.25f,10);
                        m_Renderer.DrawSprite(texture,screen.x,screen.z+size*.38f,size,size,
                            column,row,4,4,1,1,monster.definition.id=="mutated_guardian" ? .7f : 1,1);
                    }
                    else DrawPixelAnimal(p,1,aim,static_cast<int>(state.time*7)%4,monster.definition.spriteHeight,monster.health<=0);
                },state.width,state.height,state.time,Pi};
            const bool hasLoot=item.type!=DrawType::RaidMonster &&
                (item.type!=DrawType::AdventureEnemy || adventureEnemies[item.index].first=="elite_guard");
            MonsterSystem::Draw(monster,context,monster.health<=0 && hasLoot);
            if (monster.health>0 && monster.chatPattern>=0)
            {
                const Vec2 target=monster.definition.id=="forest_predator" ? monster.position : monster.chatTarget;
                const float radius=MonsterSystem::IsEcologyGuardian(monster) ? 2.4f : 1.8f;
                for (int i=0;i<32;++i)
                {
                    const float angle=i*2*Pi/32;
                    const auto p=ToScreen({target.x+std::cos(angle)*radius,target.z+std::sin(angle)*radius});
                    m_Renderer.DrawEffectRect(p.x,p.z,6,4,0,1,.2f,.08f,.8f,3);
                }
            }
            break;
        }
        case DrawType::GatherNode:
        {
            const auto &node = state.gatherNodes[item.index];
            const auto p = ToScreen(node.position);
            if (node.regrowTime > 0)
            {
                if (HarvestSystem::IsOre(node.kind)) DrawDesertProp(node.position,2,35,true);
                break;
            }
            const auto texture = m_Renderer.UiTexture(ItemTexture(HarvestSystem::Item(node)));
            const int frame = static_cast<int>((state.time + item.index*.13f)*15)%24;
            const float size = HarvestSystem::IsOre(node.kind) ? 95.0f : 65.0f;
            DrawShadow(node.position,size*.45f,7);
            m_Renderer.DrawSprite(texture,p.x,p.z+size*(52.0f/64-.5f),size,size,frame%5,frame/5,5,5);
            DrawItemSparkle(node.position,85,item.index*.37f);
            if (Distance(node.position,state.player)<4)
            {
                const auto name = std::wstring(ItemName(HarvestSystem::Item(node))) + (HarvestSystem::IsOre(node.kind) ? L" 광맥 · E 채굴" : L" · E 채집");
                m_Renderer.DrawLabel(state.width*.5f+p.x,state.height*.5f+p.z+70,name.c_str(),1,.88f,.55f,.55f,1,true);
            }
            break;
        }
        case DrawType::Investigation:
        {
            const auto &step = storySteps[item.index];
            const int asset = InvestigationSprites::Find(step.id);
            const Vec2 p = ToScreen(item.position);
            if (StorySystem::Current(state) == &step)
                m_Renderer.DrawEffectRect(p.x, p.z, 65, 24, 0, .35f, .85f, .72f,
                    .22f + .06f * std::sin(state.time * 2), 3);
            const bool control = step.id == "ruin_control";
            const bool coreStopped = asset == 7 && state.endingChoice == 2;
            if (WorldBiomes::IsDesert(item.position) && asset < 7)
            {
                static const int variants[] = {10,8,11,6,12,13,14};
                DrawDesertProp(item.position,variants[asset],InvestigationSprites::Assets[asset].size,
                    control && state.ruinDeviceDisabled);
            }
            else DrawInvestigation(item.position, asset, (control && state.ruinDeviceDisabled) || coreStopped);
            if (step.action == GameContent::StoryAction::Rescue)
            {
                const bool rescued = state.storyFinished || state.storyStep > item.index;
                if (!rescued)
                {
                    const auto &escort=state.escorts[step.id=="rescue_scout" ? 1 : 0];
                    DrawSprite(escort.following ? escort.position : Vec2{item.position.x+.35f,item.position.z}, 0, 0, 52, 78, true);
                    if (escort.following)
                    {
                        const auto safe=ToScreen({step.position.x+6,step.position.z});
                        m_Renderer.DrawEffectRect(safe.x,safe.z,50,22,0,.3f,1,.7f,.65f,3);
                    }
                    m_Renderer.DrawLabel(state.width*.5f+p.x,state.height*.5f+p.z+84,
                        step.id == "rescue_scout" ? L"부상당한 정찰병" : L"고립된 피난민",1,.82f,.52f,.6f,1,true);
                }
            }
            if (control && !state.ruinDeviceDisabled)
                m_Renderer.DrawEffectRect(p.x, p.z + 48, 28, 70, 0, .25f, .85f, 1,
                    .22f + .06f * std::sin(state.time * 4), 15);
            break;
        }
        case DrawType::StoryMarker:
        {
            const Vec2 p = ToScreen(item.position);
            m_Renderer.DrawEffectRect(p.x,p.z,34,14,0,.35f,.85f,.72f,.28f,3);
            m_Renderer.DrawEffectRect(p.x,p.z+18+std::sin(state.time*2)*2,7,9,0,.65f,1,.85f,.8f,3);
            break;
        }
        case DrawType::Scenery:
        {
            const auto &landmark = WorldLayout::Landmarks()[item.index];
            const Vec2 screen = ToScreen(item.position);
            DrawShadow(item.position, landmark.height * .45f, 10, landmark.height * .2f);
            if (landmark.kind==WorldLayout::SceneryKind::SignalGun)
            {
                const float size=landmark.height/70;
                DrawBlock(m_Renderer,screen.x,screen.z+9*size,48*size,10*size,.25f,.14f,.07f);
                DrawBlock(m_Renderer,screen.x+9*size,screen.z+20*size,38*size,9*size,.27f,.29f,.29f);
                DrawBlock(m_Renderer,screen.x-9*size,screen.z+22*size,6*size,17*size,.48f,.43f,.28f);
                DrawBlock(m_Renderer,screen.x-10*size,screen.z,5*size,20*size,.25f,.14f,.07f);
                DrawBlock(m_Renderer,screen.x+12*size,screen.z,5*size,20*size,.25f,.14f,.07f);
                if (Distance(state.player,item.position)<5)
                    m_Renderer.DrawLabel(screen.x,screen.z+42*size,L"기계식 화약 신호총 · 야영지 장비",.88f,.80f,.60f,.6f,1,true);
                break;
            }
            if (WorldBiomes::IsDesert(item.position))
            {
                const int sprite = landmark.id == "ancient_nest" ? 15 : landmark.kind == WorldLayout::SceneryKind::Ruin ?
                    4 + item.index%4 : landmark.kind == WorldLayout::SceneryKind::Cart ? 9 :
                    landmark.kind == WorldLayout::SceneryKind::Bush ? 1 : landmark.kind == WorldLayout::SceneryKind::Log ? 3 : 2;
                DrawDesertProp(item.position,sprite,landmark.height);
                break;
            }
            if (landmark.kind == WorldLayout::SceneryKind::Boulder && m_RockTexture != 0)
            {
                DrawPixelSprite(item.position, m_RockTexture, landmark.height, landmark.height, .23f);
                break;
            }
            if (landmark.kind == WorldLayout::SceneryKind::Pine && m_PineTexture != 0)
            {
                DrawPixelSprite(item.position, m_PineTexture, landmark.height * (2.0f / 3.0f),
                                landmark.height, .0332f);
                break;
            }
            const int pixelFrame = landmark.kind == WorldLayout::SceneryKind::Bush ? 0 :
                landmark.kind == WorldLayout::SceneryKind::Log ? 1 :
                landmark.kind == WorldLayout::SceneryKind::Fence ? 2 :
                landmark.kind == WorldLayout::SceneryKind::Cart ? 3 :
                landmark.kind == WorldLayout::SceneryKind::Ruin ? 4 : -1;
            if (m_PixelSceneryTexture != 0 && pixelFrame >= 0)
            {
                const auto pivot=PixelPropFrames::Pivots[pixelFrame];
                m_Renderer.DrawSprite(m_PixelSceneryTexture,
                    screen.x+(.5f-pivot.x)*landmark.height,
                    screen.z+(pivot.y-.5f)*landmark.height,
                    landmark.height,landmark.height,pixelFrame%3,pixelFrame/3,3,2,
                    1,1,1,1,0,0,0,1,1,.5f);
                break;
            }
            if (m_SceneryTexture != 0)
                m_Renderer.DrawSprite(m_SceneryTexture, screen.x, screen.z + (.5f-.27075773f)*landmark.height,
                                      landmark.height, landmark.height, static_cast<int>(landmark.kind), 0, 7, 1);
            else if (landmark.kind == WorldLayout::SceneryKind::Bush)
                DrawCanopy(m_Renderer, screen.x, screen.z + 10, 30, 26, .16f, .29f, .09f);
            else
                DrawBlock(m_Renderer, screen.x, screen.z + 10, 30, 22, .32f, .30f, .24f);
            break;
        }
        case DrawType::Decoration:
        {
            if (WorldBiomes::IsDesert(item.position))
            {
                DrawDesertProp(item.position,item.index==0 ? 0 : item.index<7 ? 1 : 2,
                    item.index==0 ? 65.0f : item.index<7 ? 22.0f : 13.0f);
                break;
            }
            const Vec2 p = ToScreen(item.position);
            const float variation = .85f + item.index * .035f;
            if (item.index < 7)
                m_Renderer.DrawEffectRect(p.x, p.z + 6, 13 * variation, 17 * variation, 0,
                                          .22f * variation, .34f * variation, .13f, .9f, 14);
            else if (item.index == 7)
                m_Renderer.DrawEffectRect(p.x, p.z, 10, 4, .5f, .40f, .25f, .105f, .85f, 18);
            else
            {
                m_Renderer.DrawEffectRect(p.x + 1, p.z - 1, 12, 5, 0, .035f, .04f, .03f, .35f, 3);
                if (m_RockTexture != 0)
                    DrawPixelSprite(item.position, m_RockTexture, 20, 20, .23f);
                else
                    m_Renderer.DrawEffectRect(p.x, p.z + 1, 9, 6, -.2f, .38f, .37f, .30f, 1, 17);
            }
            break;
        }
        case DrawType::House:
            if (WorldBiomes::IsDesert(item.position)) DrawDesertProp(item.position,8,180);
            else DrawHouse(item.position, .42f, .18f, .09f, item.index);
            break;
        case DrawType::Tree:
        {
            const auto &tree = WorldLayout::Trees()[item.index];
            if (WorldBiomes::IsDesert(item.position)) { DrawDesertProp(item.position,0,110); break; }
            if (tree.pine && m_PineTexture != 0)
            {
                const float height = 190.0f + tree.variant * 12;
                DrawShadow(item.position, height * .35f, 15, height * .7f);
                DrawPixelSprite(item.position, m_PineTexture, height * (2.0f / 3.0f), height, .0332f,
                                std::sin(state.time * 1.4f + item.position.x) * .02f);
            }
            else if (tree.pine && m_SceneryTexture != 0)
            {
                const Vec2 screen = ToScreen(item.position);
                const float height = 170.0f + tree.variant * 12;
                DrawShadow(item.position, height * .4f, 15, height * .7f);
                m_Renderer.DrawSprite(m_SceneryTexture, screen.x, screen.z + (.5f-.27075773f)*height,
                                      height, height, 6, 0, 7, 1, 1, 1, 1, 1,
                                      std::sin(state.time*1.4f + item.position.x)*.02f, .27075773f);
            }
            else
                DrawTree(item.position, tree.variant);
            break;
        }
        case DrawType::Campfire:
            if (WorldBiomes::IsDesert(item.position)) DrawDesertProp(item.position,8,125);
            else DrawCampfire(item.position);
            break;
        case DrawType::Npc:
        {
            if (state.prologueTime<0 && state.npcs[item.index].health<100)
            {
                const auto p=ToScreen(item.position);
                m_Renderer.DrawLabel(state.width*.5f+p.x,state.height*.5f+p.z+100,L"부상 · 약초로 치료",1,.35f,.25f,.5f,1,true);
            }
            const NpcState &npc = state.npcs[item.index];
            const bool elder = Distance(npc.wanderSeed != 0 ? npc.home : npc.position, state.world.elder) < .1f;
            const float displayHeight=elder ? 100.0f : GameConstants::Npc::SpriteHeight;
            if (state.prologueTime<0 && Distance(npc.position,state.player)<GameConstants::Npc::LabelRange)
            {
                const Vec2 label=ToScreen(npc.position);
                const auto name=std::wstring(NpcSystem::Name(npc))+L" · "+NpcSystem::Job(npc);
                m_Renderer.DrawLabel(state.width*.5f+label.x,state.height*.5f+label.z+displayHeight+8,
                    name.c_str(),1,.9f,.65f,.75f,1,true);
            }
            if (DrawRosterNpc(npc)) break;
            if (m_ElderTexture != 0 && elder)
            {
                DrawShadow(npc.position, 35, 9);
                DrawPixelSprite(npc.position, m_ElderTexture, displayHeight * (2.0f / 3.0f), displayHeight, .0332f);
                break;
            }
            const int variant=(NpcSystem::Role(npc)==3 || NpcSystem::Role(npc)==5) ? 1 : 0;
            if (!elder && m_NpcTextures[variant] != 0)
            {
                DrawPixelNpc(npc, variant);
                break;
            }
            const Vec2 facing = npc.moving ? npc.facing : Vec2{state.player.x - npc.position.x, state.player.z - npc.position.z};
            const int frame = npc.moving ? (static_cast<int>(npc.phase) % 4 + 4) % 4 : 0;
            if (!DrawAtlasSprite(npc.position, m_HumanTexture, facing, frame, displayHeight, HumanPivotY))
                DrawSprite(npc.position, npc.column, npc.row, 88*displayHeight/100, 112*displayHeight/100);
            break;
        }
        case DrawType::Animal:
        {
            const AnimalState &animal = state.animals[item.index];
            if (animal.collected) break;
            if (animal.column>=3)
            {
                if (animal.health<=0) DrawAnimalDeath(animal.position,animal.column,animal.facing,animal.column==3 ? 42.0f : 140.0f,animal.deathTime);
                else DrawDesertAnimal(animal);
                if (animal.health<=0) DrawLoot(animal.position,LootTable::Animal(animal.column));
                else if (animal.health<WildlifeSystem::Health(animal.column))
                {
                    const auto p=ToScreen(animal.position);
                    const float y=animal.column==3 ? 65.0f : 155.0f;
                    m_Renderer.DrawSolidRect(p.x,p.z+y,45,4,0,.12f,.08f,.05f,1);
                    m_Renderer.DrawSolidRect(p.x,p.z+y,45.0f*animal.health/WildlifeSystem::Health(animal.column),4,0,.9f,.25f,.15f,1);
                }
                break;
            }
            if (animal.health <= 0)
            {
                const float height=animal.column==0 ? GameConstants::World::DeerSpriteSize :
                    animal.column==1 ? GameConstants::World::BoarSpriteSize : GameConstants::World::SheepSpriteSize;
                DrawAnimalDeath(animal.position,animal.column,animal.facing,height,animal.deathTime);
                DrawLoot(animal.position, LootTable::Animal(animal.column));
                break;
            }
            m_Renderer.SetSpriteFlash(animal.hitFlash/GameConstants::Feedback::MonsterFlashDuration);
            const Vec2 facing = animal.facing;
            const unsigned int texture = animal.column == 0 ? m_DeerTexture : (animal.column == 1 ? m_BoarTexture : m_SheepTexture);
            const int frame = (static_cast<int>(state.time * (animal.fleeTime>0 ? 14.0f : 8.0f) + animal.phase) % 4+4)%4;
            const float animalHeight = animal.column == 0 ? GameConstants::World::DeerSpriteSize :
                animal.column == 1 ? GameConstants::World::BoarSpriteSize : GameConstants::World::SheepSpriteSize;
            if (!DrawAnimalHit(animal.position, animal.column, facing, animalHeight, animal.hitFlash) &&
                !DrawPixelAnimal(animal.position, animal.column == 0 ? 0 : (animal.column == 1 ? 1 : 2), facing, frame,
                                 animal.column == 0 ? GameConstants::World::DeerSpriteSize :
                                     (animal.column == 1 ? GameConstants::World::BoarSpriteSize : GameConstants::World::SheepSpriteSize)) &&
                !DrawAtlasSprite(animal.position, texture, facing, frame, animal.column == 0 ? 128.0f : 110.0f, AnimalPivotY))
                DrawSprite(animal.position, animal.column, animal.row, 105, 82);
            m_Renderer.SetSpriteFlash(0);
            if (animal.health < WildlifeSystem::Health(animal.column))
            {
                const Vec2 p=ToScreen(animal.position);
                m_Renderer.DrawSolidRect(p.x,p.z+85,45,4,0,.12f,.08f,.05f,1);
                m_Renderer.DrawSolidRect(p.x,p.z+85,45.0f*animal.health/WildlifeSystem::Health(animal.column),4,0,.9f,.25f,.15f,1);
            }
            break;
        }
        case DrawType::Tracks:
            if (state.quest == QuestStage::Tracks)
            {
                const Vec2 p = ToScreen(item.position);
                m_Renderer.DrawEffectRect(p.x, p.z, 65, 24, 0, .35f, .85f, .72f, .25f, 3);
            }
            DrawInvestigation(item.position, 0);
            break;
        case DrawType::Herb: DrawHerbPatch(item.position); break;
        case DrawType::Monster:
        {
            MonsterDrawContext context = {&m_Renderer, [this](Vec2 p) { return ToScreen(p); },
                                          [this, &state](Vec2 p, int c, int r, float w, float h, bool s) {
                                              if (DrawMonsterDeath(state.monster)) return;
                                              const Vec2 facing = {state.player.x - p.x, state.player.z - p.z};
                                              const float distance = Distance(p, state.player);
                                              const bool walking = (state.quest == QuestStage::Hunt || StorySystem::IsHunting(state)) &&
                                                  distance > state.monster.definition.attackRange && distance < state.monster.definition.chaseRange;
                                              const bool chapterAnimation = state.monster.health <= 0 ||
                                                  state.monster.hitAnimation > 0 || state.monster.attackAnimation > 0;
                                              if ((MonsterSystem::IsEcologyGuardian(state.monster) && m_EcologyGuardianTexture) ||
                                                  (state.monster.definition.id=="forest_predator" && m_PredatorTexture))
                                              {
                                                  const auto &monster=state.monster;
                                                  const Vec2 aim=monster.chatPattern>=0 ? monster.animationFacing : facing;
                                                  const float sx=aim.x-aim.z, sy=-(aim.x+aim.z);
                                                  const int column=std::abs(sx)>std::abs(sy) ? (sx<0 ? 1 : 2) : (sy<0 ? 0 : 3);
                                                  const int row=monster.chatPattern>=0 ? 3 : walking ? 1+static_cast<int>(state.time*7)%2 : 0;
                                                  const float size=monster.definition.spriteHeight;
                                                  const Vec2 screen=ToScreen(p);
                                                  DrawShadow(p,size*.28f,12);
                                                  m_Renderer.DrawSprite(monster.definition.id=="forest_predator" ? m_PredatorTexture : m_EcologyGuardianTexture,screen.x,screen.z+size*.38f,
                                                      size,size,column,row,4,4,1,
                                                      monster.definition.id=="mutated_guardian" ? 1 : .8f,
                                                      monster.definition.id=="mutated_guardian" ? .7f : 1,1,0,0,0,1,1,.5f);
                                                  return;
                                              }
                                              if (state.monster.definition.id == "ancient_guardian" &&
                                                  (m_AncientGuardianTexture || m_ChatHdTextures[0][0] || m_ChatHdTextures[0][1]))
                                              {
                                                  const auto &monster=state.monster;
                                                  const Vec2 aim=monster.health<=0 || monster.chatPattern>=0 || BossIntro::Active(state) ? monster.animationFacing : facing;
                                                  const int direction=ChatacabraFrames::Direction(aim.x,aim.z);
                                                  const bool guardianWalking=walking && !state.bossIntroPending && distance>GameConstants::Chatacabra::EngageRange && monster.chatPattern<0;
                                                  int pose=guardianWalking && monster.health>0 && monster.chatStagger<=0 ? static_cast<int>(state.time*6)%4 : 0;
                                                  const Vec2 screen=ToScreen(p);
                                                  const float size=state.monster.definition.spriteHeight*GameConstants::Chatacabra::SpriteScale;
                                                  int sheet=0;
                                                  auto texture=m_AncientGuardianTexture;
                                                  const int action=monster.health>0 ? (monster.chatPattern>=0 ? monster.chatPattern :
                                                      (monster.chatArmorHits>0 && !guardianWalking ? 2 : -1)) : -1;
                                                  if (action>=0 && action<3 && (m_ChatAttackTextures[action] || m_ChatHdTextures[action+1][direction/4]))
                                                  {
                                                      pose=monster.chatPattern<0 ? 3 : ChatacabraFrames::Pose(action,monster.chatElapsed);
                                                      sheet=action+1;
                                                      texture=m_ChatAttackTextures[action];
                                                  }
                                                  if (monster.chatPattern == MonsterSystem::Charge)
                                                  {
                                                      sheet = 0;
                                                      pose = monster.chatElapsed < GameConstants::Chatacabra::ChargeWindup ? 0 :
                                                          static_cast<int>(monster.chatElapsed * 12) % 4;
                                                      texture = m_AncientGuardianTexture;
                                                  }
                                                  if (monster.chatPattern == MonsterSystem::Roar || monster.chatWeakTime > 0)
                                                  {
                                                      sheet = 1;
                                                      pose = 1;
                                                      texture = m_ChatAttackTextures[0];
                                                  }
                                                  const bool deathSprite=monster.health<=0 && m_ChatDeathTexture;
                                                  if (deathSprite)
                                                  {
                                                      pose=ChatacabraFrames::DeathPose(monster.deathTime);
                                                      texture=m_ChatDeathTexture;
                                                  }
                                                  if (BossIntro::Active(state) && !state.bossDefeatIntro)
                                                  {
                                                      const int introPose = BossIntro::SlamPose(state.bossIntroTime);
                                                      sheet = introPose >= 0 ? 2 : 0;
                                                      pose = introPose >= 0 ? introPose : 0;
                                                      texture = sheet == 2 && m_ChatAttackTextures[1] ? m_ChatAttackTextures[1] : m_AncientGuardianTexture;
                                                  }
                                                  auto frame=deathSprite ? ChatacabraFrames::DeathFrames[pose*8+direction] :
                                                      ChatacabraFrames::Frames[sheet][pose*8+direction];
                                                  int columns = 8, column = direction;
                                                  const int hdAction = monster.health <= 0 ? 4 : sheet;
                                                  if (const auto hdTexture = m_ChatHdTextures[hdAction][direction / 4])
                                                  {
                                                      if (monster.health <= 0) pose = ChatacabraFrames::DeathPose(monster.deathTime);
                                                      texture = hdTexture;
                                                      frame = ChatacabraHDFrames::Frames[hdAction][pose * 8 + direction];
                                                      columns = 4;
                                                      column = direction % 4;
                                                  }
                                                  const float width=size*frame.widthScale;
                                                  const float height=size*frame.heightScale*(monster.health<=0 && !deathSprite && columns==8 ? .45f : 1.0f);
                                                  DrawShadow(p,state.monster.definition.spriteHeight*.55f * GameConstants::Chatacabra::SpriteScale / 2,
                                                      12 * GameConstants::Chatacabra::SpriteScale / 2);
                                                  m_Renderer.DrawSprite(texture,screen.x+(.5f-frame.x)*width,
                                                      screen.z+(frame.y-.5f)*height,
                                                      width,height,column,pose,columns,4,1,1,
                                                      monster.chatRage && monster.health > 0 ? .72f : 1.0f,
                                                      monster.chatRage && monster.health > 0 ? .65f : 1.0f,0,0,0,1,1,.5f);
                                                  return;
                                              }
                                              if ((!walking || chapterAnimation) && DrawChapter1Boar(state.monster)) return;
                                              if (state.monster.health > 0 && DrawAnimalHit(p, 1, facing,
                                                  state.monster.definition.spriteHeight, state.monster.hitFlash)) return;
                                              if (state.monster.health <= 0 && DrawBoarDeath(p, state.monster.animationFacing,
                                                  state.monster.definition.spriteHeight, state.monster.deathTime)) return;
                                              const int frame = walking ? static_cast<int>(state.time * 8.0f) % 4 : 0;
                                              if (!DrawPixelAnimal(p, 1, facing, frame, state.monster.definition.spriteHeight, state.monster.health <= 0) &&
                                                  !DrawAtlasSprite(p, m_BoarTexture, facing, frame, state.monster.definition.spriteHeight, AnimalPivotY, state.monster.health <= 0))
                                                  DrawSprite(p, c, r, w*(state.monster.definition.spriteHeight/125), h*(state.monster.definition.spriteHeight/125), s);
                                          },
                                          state.width, state.height, state.time, Pi};
            m_Renderer.SetSpriteFlash(state.monster.health > 0 ? state.monster.hitFlash / GameConstants::Feedback::MonsterFlashDuration : 0);
            const bool hasLoot = state.quest == QuestStage::Trophy || StorySystem::HasDrop(state);
            if (MonsterSystem::IsEcologyGuardian(state.monster))
            {
                const auto &monster=state.monster;
                const float radius=monster.definition.id=="final_guardian" ? 3.4f : 2.4f;
                if (monster.health>0 && (monster.chatPattern>=0 || monster.chatImpactTime>0))
                {
                    const Vec2 center=monster.chatPattern>=0 ? monster.chatTarget : monster.chatImpactPosition;
                    // Project the same world-space circle used by the damage check.
                    for (int i=0;i<48;++i)
                    {
                        const float angle=i*2*Pi/48;
                        const Vec2 point=ToScreen({center.x+std::cos(angle)*radius,center.z+std::sin(angle)*radius});
                        m_Renderer.DrawEffectRect(point.x,point.z,6,4,0,1,.22f,.08f,.8f,3);
                    }
                }
            }
            if (state.monster.definition.id=="ancient_guardian" && state.monster.health>0 &&
                (state.monster.chatPattern==MonsterSystem::Tongue || state.monster.chatPattern==MonsterSystem::Slam ||
                 state.monster.chatPattern==MonsterSystem::Charge))
            {
                using namespace GameConstants::Chatacabra;
                const auto &monster=state.monster;
                const bool charge = monster.chatPattern == MonsterSystem::Charge;
                const bool pending=monster.chatElapsed<(charge ? ChargeWindup : monster.chatPattern==0 ? FirstImpact : SecondImpact);
                if (pending && (monster.chatPattern == 0 || charge))
                {
                    const Vec2 direction = MonsterSystem::ChatDirection(monster);
                    const float dx = monster.chatTarget.x - monster.chatOrigin.x, dz = monster.chatTarget.z - monster.chatOrigin.z;
                    const float range = charge ? std::sqrt(dx * dx + dz * dz) : TongueRange;
                    const float halfWidth = charge ? ChargeHalfWidth : TongueHalfWidth;
                    const Vec2 origin = charge ? monster.chatOrigin : monster.position;
                    const Vec2 center = ToScreen({origin.x + direction.x * range * .5f,
                        origin.z + direction.z * range * .5f});
                    // Half-axes of the actual world-space tongue rectangle, projected isometrically.
                    const float basis[] = {
                        (direction.x - direction.z) * TileWidth * .5f * range * .5f,
                        (direction.x + direction.z) * TileHeight * .5f * range * .5f,
                        (-direction.z - direction.x) * TileWidth * .5f * halfWidth,
                        (-direction.z + direction.x) * TileHeight * .5f * halfWidth};
                    m_Renderer.DrawEffectRect(center.x, center.z, 1, 1, 0, 1, .13f, .04f, .85f, 21, basis);
                    if (charge)
                        for (const auto end : {monster.chatOrigin, monster.chatTarget})
                        {
                            const auto cap = ToScreen(end);
                            m_Renderer.DrawEffectRect(cap.x, cap.z, TelegraphWidthPerUnit * halfWidth,
                                TelegraphHeightPerUnit * halfWidth, 0, 1, .13f, .04f, .7f, 20);
                        }
                }
                else if (pending)
                {
                    const float radius = monster.chatArmorHits > 0 ? ArmoredSlamRadius : SlamRadius;
                    const Vec2 target = ToScreen(monster.chatTarget);
                    m_Renderer.DrawEffectRect(target.x, target.z, TelegraphWidthPerUnit * radius,
                        TelegraphHeightPerUnit * radius, 0, 1, .13f, .04f, .85f, 20);
                }
            }
            if (BossIntro::Active(state)) context.drawSprite(state.monster.position, 1, 2, 128, 96, true);
            else MonsterSystem::Draw(state.monster, context, false);
            if (hasLoot && !BossIntro::Active(state)) DrawLoot(state.monster.position, LootTable::Monster(state.monster.definition));
            m_Renderer.SetSpriteFlash(0);
            break;
        }
        case DrawType::Horse:
            DrawHorse(state, false);
            break;
        case DrawType::Player:
        {
            const Vec2 foot = ToScreen(state.player);
            if (PrologueSystem::KnockedDown(state.prologueTime) && m_PrologueKnockdownTexture)
            {
                const int frame=PrologueSystem::KnockdownFrame(state.prologueTime);
                // Alpha bounds in the original 2172 x 724 sheet; each cell is 543 pixels wide.
                constexpr int left[]={90,36,87,119},top[]={158,363,274,212};
                constexpr int right[]={473,511,517,465},bottom[]={567,530,524,518};
                const float size=.18f;
                const int width=right[frame]-left[frame],height=bottom[frame]-top[frame];
                DrawShadow(state.player,frame==0 ? 38.0f : 76.0f,11);
                m_Renderer.DrawSprite(m_PrologueKnockdownTexture,
                    foot.x+((left[frame]+right[frame])*.5f-271.5f)*size,foot.z+height*.5f*size,
                    width*size,height*size,frame*543+left[frame],top[frame],2172,724,
                    1,1,1,1,0,0,0,static_cast<float>(width),static_cast<float>(height),.5f);
                break;
            }
            if (state.horse.mounted)
            {
                m_Renderer.SetSpriteFlash(DamageFeedback::Fade(state.playerHitTime, DamageFeedback::FlashDuration));
                const bool drawn = DrawHorse(state, true);
                m_Renderer.SetSpriteFlash(0);
                if (drawn) break;
            }
            if (state.lootTime > 0 && m_SearchTexture != 0)
            {
                const float dx = state.facing.x - state.facing.z, dy = (state.facing.x + state.facing.z) * .5f;
                const int row = std::abs(dx) > std::abs(dy) ? (dx < 0 ? 0 : 1) : (dy < 0 ? 2 : 3);
                const int frame = static_cast<int>((HarvestSystem::Duration(state) - state.lootTime) / GameConstants::Loot::FrameDuration) % GameConstants::Loot::FrameCount;
                const auto pivot = SearchSpriteFrames::Pivots[row][frame];
                DrawShadow(state.player, 42, 9);
                m_Renderer.DrawSprite(m_SearchTexture, foot.x + (.5f - pivot.x) * GameConstants::Loot::SpriteSize,
                    foot.z + (pivot.y - .5f) * GameConstants::Loot::SpriteSize, GameConstants::Loot::SpriteSize, GameConstants::Loot::SpriteSize, frame, row, 4, 4,
                    1, 1, 1, 1, 0, 0, 0, 1, 1, .5f);
                break;
            }
            if (state.dodge>0 && m_GeneralRollTexture!=0)
            {
                const int direction=RollAnimation::Direction(state.dodgeDirection);
                const auto region=RollAnimation::Frames[direction][RollAnimation::Frame(state.dodge)];
                const float scale=RollAnimation::Scale[direction]*.8f;
                DrawShadow(state.player,38,8);
                m_Renderer.SetSpriteFlash(DamageFeedback::Fade(state.playerHitTime,DamageFeedback::FlashDuration));
                m_Renderer.DrawSprite(m_GeneralRollTexture,
                    foot.x+(region.x+region.width*.5f-region.anchorX)*scale,
                    foot.z+(region.anchorY-region.y-region.height*.5f)*scale,
                    region.width*scale,region.height*scale,region.x,region.y,RollAnimation::Width,RollAnimation::Height,
                    1,1,state.equippedArmor==2 ? .75f : 1,state.equippedWeapon==2 ? .72f : 1,0,0,0,
                    static_cast<float>(region.width),static_cast<float>(region.height),.5f);
                m_Renderer.SetSpriteFlash(0);
                break;
            }
            if (state.moving || state.dodge > 0)
                for (int puff = 0; puff < 3; ++puff)
                {
                    const float age = std::fmod(state.time * (state.sprint ? 2.8f : 1.9f) + puff / 3.0f, 1.0f);
                    const float backX = -(state.facing.x - state.facing.z) * age * 18;
                    const float backY = -(state.facing.x + state.facing.z) * age * 9;
                    m_Renderer.DrawEffectRect(foot.x + backX + (puff - 1) * 4, foot.z + backY + age * 5,
                                              9 + age * 15, 5 + age * 9, 0, .49f, .42f, .29f,
                                              std::sin(age * Pi) * .18f, 19);
                }
            const auto drawSwordSlash = [&]()
            {
                if (state.weaponStyle != 0 || state.attack <= 0.0f || m_SwordSlashTexture == 0)
                    return;
                // pixelfx: 24 frames, 5 columns, 136x104 cells; origin is (44, 92) from top-left.
                const int frame = std::max(0, std::min(23, static_cast<int>((1.0f - state.attack / GameConstants::Player::AttackDuration) * 24)));
                const float angle = std::atan2((state.facing.x + state.facing.z) * .5f,
                                               state.facing.x - state.facing.z);
                constexpr float scale = .8f, offsetX = (68 - 44) * scale, offsetY = (92 - 52) * scale;
                const float c = std::cos(angle), s = std::sin(angle);
                m_Renderer.DrawSprite(m_SwordSlashTexture, foot.x + c * offsetX - s * offsetY,
                                      foot.z + 28 + s * offsetX + c * offsetY,
                                      136 * scale, 104 * scale, frame % 5, frame / 5, 5, 5,
                                      1, 1, 1, 1, 0, 0, angle);
            };
            if (state.weaponStyle == 0 && m_SwordSlashTexture == 0 && state.attack > .035f && state.attack < .25f)
            {
                const float progress = 1.0f - state.attack / GameConstants::Player::AttackDuration;
                const float angle = std::atan2(state.facing.x + state.facing.z, state.facing.x - state.facing.z);
                const float swing = angle - Pi * .5f + (progress - .5f) * 1.8f;
                m_Renderer.DrawEffectRect(foot.x, foot.z + 28, 92, 55, swing,
                                          .76f, .85f, 1, std::sin(progress * Pi) * .48f, 15);
            }
            if (DrawWeaponAttack(state)) break;
            if (m_GeneralWalkTexture != 0)
            {
                m_Renderer.SetSpriteFlash(DamageFeedback::Fade(state.playerHitTime, DamageFeedback::FlashDuration));
                DrawGeneralPlayer(state);
                m_Renderer.SetSpriteFlash(0);
                drawSwordSlash();
                break;
            }
            if (m_PixelPlayer)
            {
                m_Renderer.SetSpriteFlash(DamageFeedback::Fade(state.playerHitTime, DamageFeedback::FlashDuration));
                DrawPixelPlayer(state);
                m_Renderer.SetSpriteFlash(0);
                drawSwordSlash();
                break;
            }
            if (state.attack > 0.0f && m_PlayerAttackTexture != 0)
            {
                const int frame = std::max(0, std::min(7, static_cast<int>((1.0f-state.attack/GameConstants::Player::AttackDuration)*8)));
                const int direction = (static_cast<int>(std::lround(std::atan2(-state.facing.z, -state.facing.x) / (Pi*.25f)))+8)%8;
                const Vec2 screen = ToScreen(state.player);
                // A wider attack canvas preserves the walking sprite's body scale and foot position.
                constexpr float height = 88.0f * (256.0f/192.0f), pivotY = .26802864f;
                DrawShadow(state.player, 88.0f*(128.0f/192.0f)*.6f, 9.0f);
                m_Renderer.SetSpriteFlash(DamageFeedback::Fade(state.playerHitTime, DamageFeedback::FlashDuration));
                m_Renderer.DrawSprite(m_PlayerAttackTexture, screen.x, screen.z+(.5f-pivotY)*height,
                                      height, height, direction, frame, 8, 8);
                m_Renderer.SetSpriteFlash(0);
                drawSwordSlash();
                break;
            }
            const float fps = state.sprint ? GameConstants::Player::SprintFps : GameConstants::Player::WalkFps;
            const int frame = state.moving ? static_cast<int>(state.time * fps) % 4 : 0;
            m_Renderer.SetSpriteFlash(DamageFeedback::Fade(state.playerHitTime, DamageFeedback::FlashDuration));
            if (!DrawAtlasSprite(state.player, m_PlayerTexture != 0 ? m_PlayerTexture : m_HumanTexture, state.facing, frame, 88, HumanPivotY))
                DrawSprite(state.player, 0, 0, 42, 54);
            m_Renderer.SetSpriteFlash(0);
            drawSwordSlash();
            break;
        }
        case DrawType::NoticeBoard:
        {
            const Vec2 screen = ToScreen(item.position);
            DrawShadow(item.position, 42, 9);
            if (m_NoticeBoardTexture != 0)
            {
                DrawPixelSprite(item.position, m_NoticeBoardTexture, 110, 110, .082f);
                break;
            }
            if (m_PropsTexture != 0)
            {
                m_Renderer.DrawSprite(m_PropsTexture, screen.x, screen.z + (.5f - .21132453f) * 110,
                                      110, 110, 0, 0, 2, 1);
                break;
            }
            for (int side = -1; side <= 1; side += 2)
            {
                DrawBlock(m_Renderer, screen.x + side * 16, screen.z + 18, 7, 42, .22f, .14f, .065f);
                m_Renderer.DrawSolidRect(screen.x + side * 16 - 1, screen.z + 18, 2, 42, 0, .29f, .20f, .09f, 1);
            }
            DrawBlock(m_Renderer, screen.x, screen.z + 30, 49, 32, .32f, .22f, .11f);
            m_Renderer.DrawSolidRect(screen.x, screen.z + 30, 38, 21, 0, .32f, .22f, .11f, 1);
            DrawCanopy(m_Renderer, screen.x, screen.z + 48, 57, 17, .30f, .17f, .075f);
            for (int note = -1; note <= 1; ++note)
            {
                m_Renderer.DrawSolidRect(screen.x + note * 11, screen.z + 30, 8, 13, 0, .73f, .65f, .43f, 1);
                m_Renderer.DrawSolidRect(screen.x + note * 11, screen.z + 32, 4, 2, 0, .35f, .28f, .16f, 1);
            }
            break;
        }
        }
    }
    if (state.prologueTime>=0)
    {
        m_Renderer.SetLocalLight(0,0,0);
        m_Renderer.SetSpriteFlash(0);
        m_State=nullptr;
        return;
    }
    if (BossIntro::Active(state) && !state.bossDefeatIntro && state.bossIntroTime >= GameConstants::Chatacabra::IntroImpactTime &&
        state.bossIntroTime <= GameConstants::Chatacabra::IntroImpactTime + GameConstants::Chatacabra::ImpactDuration && m_ChatImpactTextures[1])
    {
        const float age = state.bossIntroTime - GameConstants::Chatacabra::IntroImpactTime;
        const int frame = std::min(96, static_cast<int>(age * 30));
        const Vec2 point = ToScreen(state.monster.position);
        m_Renderer.SetLocalLight(0, 0, 0);
        const float scale = GameConstants::Chatacabra::IntroImpactScale;
        m_Renderer.DrawSprite(m_ChatImpactTextures[1], point.x, point.z + (164 - 104) * scale,
            288 * scale, 208 * scale, frame % 9, frame / 9, 9, 11);
    }
    if (state.monster.definition.id=="ancient_guardian" && state.monster.chatImpactTime>0)
    {
        using namespace GameConstants::Chatacabra;
        const int effect=state.monster.chatImpactType==0 ? 0 : 1;
        const float age=ImpactDuration-state.monster.chatImpactTime;
        const int columns=effect==0 ? 7 : 9, count=effect==0 ? 76 : 97;
        const int frame=std::min(count-1,static_cast<int>(age*GameConstants::HitEffect::FramesPerSecond));
        const Vec2 point=ToScreen(state.monster.chatImpactPosition);
        const float scale=state.monster.chatArmorHits>0 ? ArmoredImpactScale : ImpactScale;
        const float width=(effect==0 ? 176.0f : 288.0f)*scale, height=(effect==0 ? 100.0f : 208.0f)*scale;
        const float pivot=(effect==0 ? 78.0f : 164.0f)*scale;
        m_Renderer.SetLocalLight(0,0,0);
        if (m_ChatImpactTextures[effect] && age<=(effect==0 ? SalivaDuration : ImpactDuration))
            m_Renderer.DrawSprite(m_ChatImpactTextures[effect],point.x,point.z+pivot-height*.5f,
                width,height,frame%columns,frame/columns,columns,11);
    }
    if (state.monster.definition.id == "ancient_guardian" && state.monster.health > 0 && !BossIntro::Active(state))
    {
        using namespace GameConstants::Chatacabra;
        const auto &monster = state.monster;
        const auto point = ToScreen(monster.position);
        m_Renderer.SetLocalLight(0, 0, 0);
        if (monster.chatRage && m_ChatHardTextures[0])
        {
            const float top = monster.definition.spriteHeight * SpriteScale * .55f;
            m_Renderer.DrawSprite(m_ChatHardTextures[0], point.x, point.z + top + 95,
                105, 105, 0, 0, 1, 1, .8f + .2f * std::sin(state.time * 5));
        }
        if (monster.chatRageTime > 0 && m_ChatHardTextures[1])
        {
            const int frame = std::min(96, static_cast<int>((RageEffectDuration - monster.chatRageTime) * 30));
            m_Renderer.DrawSprite(m_ChatHardTextures[1], point.x, point.z + 60 * ImpactScale,
                288 * ImpactScale, 208 * ImpactScale, frame % 9, frame / 9, 9, 11);
        }
        if (monster.chatArmorBreakTime > 0 && m_ChatHardTextures[2])
        {
            const int frame = std::min(60, static_cast<int>((ArmorBreakEffectDuration - monster.chatArmorBreakTime) * 30));
            for (int side : {-1, 1})
            {
                const auto arm = ToScreen(MonsterSystem::ChatArmPoint(monster, side));
                m_Renderer.DrawSprite(m_ChatHardTextures[2], arm.x + 44 * CombatScale, arm.z + 34 * CombatScale,
                    224 * CombatScale, 112 * CombatScale, frame % 6, frame / 6, 6, 11);
            }
        }
        if (monster.chatArmorHits > 0)
            for (int side : {-1, 1})
            {
                const auto arm = ToScreen(MonsterSystem::ChatArmPoint(monster, side));
                m_Renderer.DrawEffectRect(arm.x, arm.z, TelegraphWidthPerUnit * TargetRadius,
                    TelegraphHeightPerUnit * TargetRadius, 0, .25f, .9f, 1, .65f, 20);
            }
        if (monster.chatWeakTime > 0)
        {
            const auto weak = MonsterSystem::ChatWeakPoint(monster);
            const auto target = ToScreen(weak);
            m_Renderer.DrawEffectRect(target.x, target.z, TelegraphWidthPerUnit * TargetRadius,
                TelegraphHeightPerUnit * TargetRadius, 0, 1, .82f, .2f, .8f, 20);
            DrawQuestGlimmer(weak, 112);
        }
        if (monster.chatPattern == MonsterSystem::Charge && monster.chatElapsed >= ChargeWindup &&
            monster.chatElapsed < ChargeWindup + ChargeTravelTime && m_ChatImpactTextures[1])
        {
            const int frame = 5 + static_cast<int>((monster.chatElapsed - ChargeWindup) * 20) % 18;
            m_Renderer.DrawSprite(m_ChatImpactTextures[1], point.x, point.z + 60 * CombatScale,
                288 * CombatScale, 208 * CombatScale, frame % 9, frame / 9, 9, 11, .65f);
        }
    }
    if (state.lootNode >= 0 && static_cast<size_t>(state.lootNode) < state.gatherNodes.size() && state.lootTime > 0 &&
        HarvestSystem::IsOre(state.gatherNodes[state.lootNode].kind))
    {
        const auto node = ToScreen(state.gatherNodes[state.lootNode].position);
        const auto foot = ToScreen(state.player);
        const float age=HarvestSystem::Duration(state)-state.lootTime;
        const float phase=std::fmod(age,1.0f);
        const float angle=-1.5f+std::sin(phase*Pi)*1.6f;
        const float x=foot.x+12, y=foot.z+40;
        m_Renderer.DrawSolidRect(x,y,4,40,angle,.42f,.25f,.1f,1);
        m_Renderer.DrawSolidRect(x-std::sin(angle)*19,y+std::cos(angle)*19,27,7,angle,.65f,.72f,.73f,1);
        if (m_MiningTexture)
        {
            const int frame=static_cast<int>(phase*30);
            m_Renderer.DrawSprite(m_MiningTexture,node.x-42,node.z+36,208,112,frame%6,frame/6,6,11,.8f);
        }
    }
    if (state.playerSlowTime > 0 && m_ChatHardTextures[3] && !BossIntro::Active(state))
    {
        const auto foot = ToScreen(state.player);
        const int frame = static_cast<int>((GameConstants::Player::HitSlowDuration - state.playerSlowTime) * 30) % 72;
        m_Renderer.SetLocalLight(0, 0, 0);
        m_Renderer.DrawSprite(m_ChatHardTextures[3], foot.x, foot.z + 45, 96, 114,
            frame % 10, frame / 10, 10, 8, std::min(1.0f, state.playerSlowTime / .15f));
    }
    if (state.playerHitTime > 0 && m_PlayerHitTexture != 0)
    {
        const float age = std::max(0.0f, DamageFeedback::Elapsed(state.playerHitTime) - DamageFeedback::HitStop);
        const int frame = std::min(27, static_cast<int>(age * GameConstants::HitEffect::FramesPerSecond));
        const Vec2 screen = ToScreen(state.playerHitPosition);
        m_Renderer.SetLocalLight(0, 0, 0);
        m_Renderer.DrawSprite(m_PlayerHitTexture, screen.x, screen.z + 28,
                              128, 88, frame % 5, frame / 5, 5, 6);
    }
    m_Renderer.SetLocalLight(0, 0, 0);
    for (const auto &number : state.damageNumbers)
    {
        const float age = GameConstants::HitEffect::NumberDuration - number.remaining;
        const float strength=GameConstants::Combo::Strength(number.combo);
        const float pop=std::max(0.0f,1-age/GameConstants::Combo::PopDuration);
        const float impactScale=GameConstants::HitEffect::Scale*(1+.35f*strength);
        const bool heavy = number.combo >= GameConstants::Combo::HeavyInterval;
        const int frames = heavy ? 28 : 16, columns = heavy ? 5 : 4, rows = heavy ? 6 : 4;
        const float width = heavy ? 216.0f : 136.0f, height = heavy ? 136.0f : 80.0f;
        const Vec2 screen = ToScreen(number.position);
        const int frame = std::min(frames - 1, static_cast<int>(age * GameConstants::HitEffect::FramesPerSecond));
        if (age <= (frames - 1) / GameConstants::HitEffect::FramesPerSecond)
            m_Renderer.DrawSprite(m_AttackHitTextures[heavy ? 1 : 0],
                screen.x + (width * .5f - (heavy ? 84 : 44)) * impactScale,
                screen.z + 35 + ((heavy ? 106 : 64) - height * .5f) * impactScale,
                width * impactScale, height * impactScale, frame % columns, frame / columns, columns, rows);
        const int extraSparks = std::min(GameConstants::Combo::MaxExtraSparks, number.combo / GameConstants::Combo::HeavyInterval);
        for (int extra = 0; extra < extraSparks; ++extra)
        {
            const float delayedAge = age - GameConstants::HitEffect::ExtraSparkDelay * (extra + 1);
            if (delayedAge < 0 || delayedAge >= GameConstants::HitEffect::SparkDuration) continue;
            const int sparkFrame = std::min(15, static_cast<int>(delayedAge * GameConstants::HitEffect::FramesPerSecond));
            const float angle = extra * 2.094f + number.combo * .65f;
            m_Renderer.DrawSprite(m_AttackHitTextures[0],
                screen.x + std::cos(angle) * 35 + 24,
                screen.z + 55 + std::sin(angle) * 20 + 24,
                136, 80, sparkFrame % 4, sparkFrame / 4, 4, 4, .85f);
        }
        if (number.combo >= GameConstants::Combo::HeavyInterval)
        {
            const int goldFrame = std::min(30, static_cast<int>(age * GameConstants::HitEffect::GoldFramesPerSecond));
            m_Renderer.DrawSprite(m_AttackHitTextures[2], screen.x, screen.z + 35 + 40 * 1.6f,
                320, 179.2f, goldFrame % 5, goldFrame / 5, 5, 7, .4f+.3f*strength);
        }
        const std::wstring text = L"-" + std::to_wstring(number.damage);
        const float spread = static_cast<float>(number.combo % 3 - 1) * GameConstants::HitEffect::NumberSpread;
        const float numberScale=GameConstants::HitEffect::NumberScale*(1+.55f*strength)*(1+.3f*pop);
        m_Renderer.DrawLabel(state.width * .5f + screen.x + spread,
            state.height * .5f + screen.z + GameConstants::HitEffect::NumberHeight + age * GameConstants::HitEffect::NumberRiseSpeed+pop*(6+12*strength), text.c_str(),
            1, .96f-.55f*strength, .35f-.25f*strength, numberScale,
            std::min(1.0f, number.remaining / GameConstants::HitEffect::NumberFadeDuration), true);
    }
    if (state.lootTime > 0 || state.lootPickupTime > 0)
    {
        const Vec2 screen = ToScreen(state.player);
        const std::wstring text = state.lootTime > 0
            ? std::wstring(state.lootNode >= 0 && HarvestSystem::IsOre(state.gatherNodes[state.lootNode].kind) ? L"채굴 중 " : L"수집 중 ") +
                std::to_wstring(static_cast<int>((1 - state.lootTime / HarvestSystem::Duration(state)) * 100)) + L"%"
            : L"전리품 획득!";
        m_Renderer.DrawLabel(state.width * .5f + screen.x, state.height * .5f + screen.z + 110,
            text.c_str(), 1, .87f, .4f, .65f, 1, true);
        if (state.lootPickupTime > 0)
            m_Renderer.DrawEffectRect(screen.x, screen.z + 40, 100, 80, state.time,
                1, .8f, .25f, state.lootPickupTime, 15);
    }
    if (const auto *step = StorySystem::Current(state))
    {
        if (!StorySystem::IsHunting(state) && !StorySystem::HasDrop(state))
        {
            const int asset = InvestigationSprites::Find(step->id);
            const float height = asset >= 0 ? std::max(112.0f, InvestigationSprites::Assets[asset].size) : 125.0f;
            DrawQuestGlimmer(StorySystem::Target(state), height);
        }
    }
    else if (state.quest == QuestStage::Tracks) DrawQuestGlimmer(state.world.tracks);
    else if (state.quest == QuestStage::Herb) DrawQuestGlimmer(state.world.herb, 95);
    else if (state.quest == QuestStage::Elder || state.quest == QuestStage::Return || state.quest == QuestStage::Complete)
        DrawQuestGlimmer(state.world.elder, 135);
    for (const auto &entry:state.regions)
    {
        const auto progress=state.regionProgress.find(entry.first);
        if (progress==state.regionProgress.end() || !progress->second.started)
        {
            for (const auto &site:entry.second.sites) if (site.kind==0) DrawQuestGlimmer(site.position,110);
        }
        else if (const auto *goal=RegionSystem::Goal(entry.second,progress->second))
            DrawQuestGlimmer(RegionSystem::Target(entry.second,*goal),120);
    }
    for (const auto &site:JourneySystem::Sites())
    {
        if (!JourneySystem::Safe(state,site.position) || std::hypot(state.player.x-site.position.x,state.player.z-site.position.z)>32) continue;
        const auto p=ToScreen(site.position);
        const int icon=site.kind==6 ? 3 : site.kind;
        const bool discovered=JourneySystem::Done(state,site.id);
        const float sparklePhase=site.position.x*.071f+site.position.z*.113f+site.kind;
        const float beaconPulse=.5f+.5f*std::sin(state.time*2.8f+sparklePhase);
        // Unresolved discoveries shine independently; completed sites keep only a faint ground halo.
        m_Renderer.DrawEffectRect(p.x,p.z+8,110+beaconPulse*18,44+beaconPulse*8,0,
            1,.76f,.25f,discovered ? .06f : .18f+beaconPulse*.16f,3);
        m_Renderer.SetSpriteEmission(discovered ? 0 : .6f+beaconPulse*.65f);
        m_Renderer.DrawSprite(m_JourneyTexture,p.x,p.z+32,80,80,icon%3,icon/3,3,2,
            discovered ? .65f : 1,1,1,1,0,0,0,1,1,.5f);
        m_Renderer.SetSpriteEmission(0);
        if (!discovered) DrawItemSparkle(site.position,100,sparklePhase);
        m_Renderer.DrawLabel(p.x,p.z+80,site.kind==2 ? L"E 위험 지름길 / Shift+E 안전길" :
            site.kind==5 ? L"E 야영지 등록 / V 귀환" : site.kind==6 ? L"E 여행자 돕기" :
            site.kind==3 ? L"선택형 생태 사건" : L"E 길목 발견",1,.9f,.65f,.45f,1,true);
        if (site.kind==2 || site.kind==3)
            for (int i=0;i<(site.kind==2 ? 1 : 2);++i)
            {
                const auto *enemy=JourneySystem::Find(state,site.id+"_enemy_"+std::to_string(i));
                if (!enemy) continue;
                const auto e=ToScreen(enemy->position);
                DrawPixelAnimal(enemy->position,site.kind==3 && i==0 ? 1 : 0,{1,0},static_cast<int>(state.time*6)%4,70,enemy->health<=0);
                if (enemy->health>0) m_Renderer.DrawLabel(e.x,e.z+70,(L"HP "+std::to_wstring(enemy->health)).c_str(),1,.6f,.4f,.5f,1,true);
            }
    }
    if (state.arrowTime>0)
    {
        const auto from=ToScreen(state.arrowFrom),to=ToScreen(state.arrowTo);
        const float phase=1-state.arrowTime/.3f;
        m_Renderer.DrawSolidRect(from.x+(to.x-from.x)*phase,from.z+(to.z-from.z)*phase+30,24,3,
            std::atan2(to.z-from.z,to.x-from.x),1,.86f,.52f,.9f);
    }
    const bool fullBodyWeapon=!state.horse.mounted && state.weaponStyle>=1 && state.weaponStyle<=2 &&
        m_WeaponAttackTextures[state.weaponStyle-1]!=0;
    if (state.attack>0 && state.weaponStyle!=0 && !fullBodyWeapon)
    {
        const auto p=ToScreen(state.player);
        float dx=(state.facing.x-state.facing.z)*TileWidth;
        float dy=(state.facing.x+state.facing.z)*TileHeight;
        const float length=std::sqrt(dx*dx+dy*dy);
        if (length>.001f) { dx/=length; dy/=length; } else { dx=1; dy=0; }
        const Vec2 forward={dx,dy}, side={-dy,dx};
        const Vec2 hand={p.x+forward.x*13,p.z+35+forward.z*13};
        const auto point=[&](Vec2 origin,float along,float across) {
            return Vec2{origin.x+forward.x*along+side.x*across,origin.z+forward.z*along+side.z*across};
        };
        const auto line=[&](Vec2 a,Vec2 b,float width,float r,float g,float blue) {
            const float x=b.x-a.x,y=b.z-a.z;
            m_Renderer.DrawSolidRect((a.x+b.x)*.5f,(a.z+b.z)*.5f,std::sqrt(x*x+y*y),width,std::atan2(y,x),r,g,blue,1);
        };
        if (state.weaponStyle==1)
        {
            const Vec2 grip=point(hand,WeaponMotion::Reach(1,state.attack)*25,0);
            line({p.x,p.z+35},grip,6,.8f,.65f,.48f);
            line(point(grip,-25,0),point(grip,40,0),4,.58f,.36f,.16f);
            line(point(grip,40,0),point(grip,51,0),7,.8f,.9f,.95f);
        }
        else
        {
            const float draw=WeaponMotion::Draw(state.attack);
            const Vec2 grip=point(hand,8,0),pull=point(grip,-5-draw*18,0);
            Vec2 previous=point(grip,-5,-24);
            for (int i=1;i<=6;++i)
            {
                const float across=-24+i*8.0f;
                const Vec2 next=point(grip,8*(1-across*across/576)-5,across);
                line(previous,next,4,.7f,.45f,.2f); previous=next;
            }
            line(point(grip,-5,-24),pull,1,.92f,.88f,.72f);
            line(pull,point(grip,-5,24),1,.92f,.88f,.72f);
            line({p.x,p.z+35},grip,5,.8f,.65f,.48f);
            line({p.x-side.x*9,p.z+35-side.z*9},pull,5,.8f,.65f,.48f);
            if (state.attackPending) line(pull,point(pull,35,0),2,.95f,.86f,.55f);
        }
    }
    for (int i=0;i<4;++i) if (state.baseLevels[i]>0 && WorldStreaming::Active(state,state.world.elder))
    {
        const Vec2 site={state.world.elder.x+(i-1.5f)*2,state.world.elder.z-5};
        const auto p=ToScreen(site);
        if (i==0 && m_HouseVariants[0]) DrawPixelSprite(site,m_HouseVariants[0],100.0f+state.baseLevels[i]*10.0f,110,.85f);
        else if (i==1) DrawHerbPatch(site);
        else DrawSprite(site,i,0,48,70,true);
        const wchar_t *names[]={L"내 집",L"농장",L"교역소",L"동료 야영지"};
        m_Renderer.DrawLabel(state.width*.5f+p.x,state.height*.5f+p.z+90,names[i],1,.9f,.6f,.45f,1,true);
    }
    m_State = nullptr;
}
