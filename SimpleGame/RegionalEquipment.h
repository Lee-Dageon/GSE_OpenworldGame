#pragma once
#include "GameState.h"
#include <algorithm>

namespace RegionalEquipment
{
inline const RegionObjectProgress *Find(const GameState &s)
{
    const auto p=s.regionProgress.find("journey_routes");
    if (p==s.regionProgress.end()) return nullptr;
    const auto item=p->second.objects.find("frost_charm");
    return item==p->second.objects.end() ? nullptr : &item->second;
}
inline bool Equipped(const GameState &s)
{ const auto *item=Find(s); return item && item->collected && item->rewarded; }
inline void RestoreLegacy(GameState &s)
{
    if (Find(s)) return;
    const auto frost=s.regionProgress.find("frost_reach");
    if (frost==s.regionProgress.end() || (!frost->second.finished && frost->second.stepId!="frost_report")) return;
    // Legacy crafting already added two defense points: recover ownership without adding them twice.
    auto &item=s.regionProgress["journey_routes"].objects["frost_charm"];
    item.collected=item.rewarded=true;
}
inline void Grant(GameState &s)
{
    auto &item=s.regionProgress["journey_routes"].objects["frost_charm"];
    if (item.collected) return;
    item.collected=item.rewarded=true; s.defense+=2;
}
inline const wchar_t *Toggle(GameState &s)
{
    RestoreLegacy(s);
    const auto *owned=Find(s);
    if (!owned || !owned->collected) return L"고원 이야기에서 폭풍 파편·서리 약초로 기후 안정 부적을 제작하세요.";
    auto &item=s.regionProgress["journey_routes"].objects["frost_charm"];
    if (item.rewarded) { item.rewarded=false; s.defense=std::max(0,s.defense-2); return L"기후 안정 부적 해제 · M 장착"; }
    item.rewarded=true; s.defense+=2;
    return L"기후 안정 부적 장착 · 방어 +2 · 날씨 이동 둔화 방지 · M 해제";
}
}
