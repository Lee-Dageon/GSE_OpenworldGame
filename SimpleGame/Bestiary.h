#pragma once
#include "GameContent.h"
#include "LootTable.h"
#include "RegionContent.h"
#include "WildlifeSystem.h"
#include <algorithm>
#include <cmath>

namespace Bestiary
{
struct Entry
{
    std::string id;
    std::wstring name,habitat;
    LootTable::Drops drops={};
    std::wstring advice;
};
inline std::wstring RegionName(Vec2 position)
{
    const GameContent::StoryRegion *found=nullptr;
    float area=0;
    for (const auto &region:GameContent::Get().story.regions)
        if (position.x>=region.minimumX && position.x<=region.maximumX &&
            position.z>=region.minimumZ && position.z<=region.maximumZ)
        {
            const float candidate=(region.maximumX-region.minimumX)*(region.maximumZ-region.minimumZ);
            if (!found || candidate<area) { found=&region; area=candidate; }
        }
    return found ? found->name : L"미개척지";
}
inline void AddHabitat(std::wstring &habitat,const std::wstring &name)
{
    if (habitat.find(name)!=std::wstring::npos) return;
    if (!habitat.empty()) habitat+=L" · ";
    habitat+=name;
}
inline const std::vector<Entry> &Entries()
{
    static const std::vector<Entry> entries=[] {
        const auto &content=GameContent::Get();
        std::vector<RegionRuntime> regions;
        for (const auto &descriptor:RegionContent::Catalog()) regions.push_back(RegionContent::Load(descriptor));
        std::vector<Entry> result;
        for (const auto &definition:content.monsters)
        {
            const auto &monster=definition.second;
            Entry entry={monster.id,monster.name,L"",LootTable::Monster(monster),L"공격을 피한 뒤 가까이 접근해 반격하세요."};
            if (content.map.monsterId==monster.id) AddHabitat(entry.habitat,RegionName(content.map.monsterSpawn));
            for (const auto &field:content.map.encounters)
                if (field.monsterId==monster.id) AddHabitat(entry.habitat,RegionName(field.position));
            for (const auto &step:content.story.steps)
                if (step.monsterId==monster.id && step.action==GameContent::StoryAction::Hunt)
                    AddHabitat(entry.habitat,RegionName(step.position));
            for (const auto &region:regions)
                if (std::any_of(region.enemies.begin(),region.enemies.end(),[&](const RegionEnemy &enemy){return enemy.monster.definition.id==monster.id;}))
                    AddHabitat(entry.habitat,region.name);
            if (entry.habitat.empty()) entry.habitat=L"아직 확인된 배치 없음";
            if (monster.id=="ancient_guardian") entry.advice=L"금빛 혀 약점을 맞히면 피해 2배. 푸른 앞다리를 5회 맞혀 갑옷을 파괴하세요.";
            else if (monster.id=="forest_predator") entry.advice=L"웅크리는 전조에 옆으로 회피하고 도약이 끝난 뒤 반격하세요.";
            else if (monster.id=="mutated_guardian" || monster.id=="final_guardian" || monster.id=="valley_variant" || monster.id=="storm_variant")
                entry.advice=L"바닥의 공격 예고 원 밖으로 피한 뒤 반격하세요.";
            result.push_back(std::move(entry));
        }
        for (int species=0;species<5;++species)
        {
            Entry entry={"animal_"+std::to_string(species),WildlifeSystem::Name(species),L"",LootTable::Animal(species),
                L"피격 후 달아납니다. 장애물을 피해 추적하고 쓰러지면 E로 수집하세요."};
            for (const auto &animal:content.map.animals)
                if (animal.initial.column==species) AddHabitat(entry.habitat,RegionName(animal.initial.position));
            if (entry.habitat.empty()) entry.habitat=L"아직 확인된 배치 없음";
            result.push_back(std::move(entry));
        }
        result.push_back({"expedition_guard",L"광맥의 경비 짐승",L"수락한 원정 광맥 주변",{},
            L"직접 사냥하거나 유인해 도란의 채굴을 지원하세요. 재료 보상은 원정 보고 때 받습니다."});
        LootTable::Drops elite={}; elite[static_cast<size_t>(ItemId::AncientCrystal)]=1;
        result.push_back({"elite_guard",L"현상수배 거대 멧돼지",L"수락한 정예 도전 장소",elite,
            L"처치 후 E로 고대 결정과 주화 보상을 받으세요. 공격 직후 반격하면 안전합니다."});
        result.push_back({"journey_wildlife",L"길목의 짐승",L"위험 지름길·생태 사건",{},
            L"위험 길목은 안전길로 우회할 수 있습니다. 이전 길목 기록에는 개별 종 정보가 없습니다."});
        return result;
    }();
    return entries;
}
inline const RegionObjectProgress *Record(const GameState &s,const std::string &space,const std::string &id)
{
    const auto group=s.regionProgress.find(space);
    if (group==s.regionProgress.end()) return nullptr;
    const auto entry=group->second.objects.find(id);
    return entry==group->second.objects.end() ? nullptr : &entry->second;
}
inline int Count(const GameState &s,const std::string &id)
{
    const auto *record=Record(s,"hunt_history",id);
    return record ? std::max(0,record->health) : 0;
}
inline bool Known(const GameState &s,const std::string &id)
{
    const auto *record=Record(s,"bestiary_knowledge",id);
    return Count(s,id)>0 || (record && record->collected);
}
inline bool WeaknessKnown(const GameState &s,const std::string &id)
{
    const auto *record=Record(s,"bestiary_knowledge",id);
    return record && record->rewarded;
}
inline void Observe(GameState &s)
{
    const auto visible=[&](Vec2 position) {
        return std::hypot(position.x-s.player.x,position.z-s.player.z)<=18 && WorldLayout::ClearLine(s.player,position);
    };
    const auto observe=[&](const std::string &id,Vec2 position,bool weakness=false) {
        if (!visible(position)) return;
        auto &record=s.regionProgress["bestiary_knowledge"].objects[id];
        record.position=position; record.collected=true;
        record.rewarded=record.rewarded || weakness;
    };
    const auto monster=[&](const MonsterState &value) {
        observe(value.definition.id,value.position,value.definition.id=="ancient_guardian" &&
            (value.chatWeakTime>0 || value.chatArmorBreakTime>0));
    };
    const auto &steps=GameContent::Get().story.steps;
    const bool storyEnemy=s.storyStep>=0 && static_cast<size_t>(s.storyStep)<steps.size() &&
        (steps[s.storyStep].action==GameContent::StoryAction::Hunt || steps[s.storyStep].action==GameContent::StoryAction::Collect);
    if (s.quest==QuestStage::Hunt || s.quest==QuestStage::Trophy || storyEnemy) monster(s.monster);
    for (const auto &field:s.fieldMonsters) if (!field.collected) monster(field.monster);
    for (const auto &field:s.eventMonsters) if (!field.collected) monster(field.monster);
    for (const auto &region:s.regions)
        for (const auto &enemy:region.second.enemies) if (!enemy.collected) monster(enemy.monster);
    for (const auto &animal:s.animals)
        if (!animal.collected) observe("animal_"+std::to_string(animal.column),animal.position);
    for (const char *id:{"expedition_guard","elite_guard"})
    {
        const auto *record=Record(s,"village_adventures",id);
        if (record && record->rewarded && !record->collected) observe(id,record->position);
    }
    const auto journey=s.regionProgress.find("journey_routes");
    if (journey!=s.regionProgress.end()) for (const auto &entry:journey->second.objects)
        if (entry.first.find("_enemy_")!=std::string::npos && !entry.second.collected) observe("journey_wildlife",entry.second.position);
}
inline std::vector<std::wstring> Lines(const GameState &s,int selected)
{
    const auto &entries=Entries();
    if (entries.empty()) return {L"등록된 생물이 없습니다."};
    const int index=std::clamp(selected,0,static_cast<int>(entries.size())-1);
    const auto &entry=entries[index];
    const bool known=Known(s,entry.id);
    const bool weakness=entry.id!="ancient_guardian" || WeaknessKnown(s,entry.id);
    const int discovered=static_cast<int>(std::count_if(entries.begin(),entries.end(),[&](const Entry &e){return Known(s,e.id);}));
    return {L"생물 발견 "+std::to_wstring(discovered)+L" / "+std::to_wstring(entries.size())+L" · 1 이전 생물 / 2 다음 생물",
        L"도감 "+std::to_wstring(index+1)+L" / "+std::to_wstring(entries.size())+L" · "+(known ? entry.name : L"미발견 생물"),
        L"처치 수: "+std::to_wstring(Count(s,entry.id)),
        L"서식지: "+(known ? entry.habitat : L"미확인 · 가까이 접근해 관찰하세요."),
        L"획득 재료: "+(known ? (LootTable::Summary(entry.drops).empty() ? L"직접 획득 재료 없음" : LootTable::Summary(entry.drops)) : L"미확인"),
        (entry.id=="ancient_guardian" ? L"발견한 약점: " : L"공략: ")+std::wstring(!known ? L"미확인" : weakness ? entry.advice : L"미발견 · 전투 중 금빛 혀 또는 갑옷 파괴를 관찰하세요."),
        L"실제 배치와 전리품을 기록합니다. 공략 문구가 추가 피해를 뜻하지는 않습니다.",
        L"도감 발견·약점은 K/L 저장·복원됩니다. 이전 사냥 기록도 처치 수에 포함합니다."};
}
}
