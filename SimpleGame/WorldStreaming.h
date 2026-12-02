#pragma once
#include "GameContent.h"
#include <cmath>
#include <algorithm>

namespace WorldStreaming
{
constexpr float ChunkSize=64;
inline std::pair<int,int> Key(Vec2 p)
{
    return {static_cast<int>(std::floor(p.x/ChunkSize)),static_cast<int>(std::floor(p.z/ChunkSize))};
}
inline bool Active(const GameState &s,Vec2 p)
{
    return s.loadedChunks.empty() || s.loadedChunks.count(Key(p))!=0;
}
inline void RefreshDynamic(GameState &s)
{
    for (auto &entry:s.loadedChunks)
    {
        auto &objects=entry.second.objects;
        objects.erase(std::remove_if(objects.begin(),objects.end(),[](const ChunkObject &o){return o.kind<4;}),objects.end());
    }
    const auto add=[&](Vec2 p,int kind,size_t index) {
        const auto chunk=s.loadedChunks.find(Key(p));
        if (chunk!=s.loadedChunks.end()) chunk->second.objects.push_back({kind,static_cast<int>(index)});
    };
    for (size_t i=0;i<s.npcs.size();++i) add(s.npcs[i].position,0,i);
    for (size_t i=0;i<s.animals.size();++i) add(s.animals[i].position,1,i);
    for (size_t i=0;i<s.gatherNodes.size();++i) add(s.gatherNodes[i].position,2,i);
    for (size_t i=0;i<s.fieldMonsters.size();++i) add(s.fieldMonsters[i].monster.position,3,i);
}
inline std::vector<int> Indices(const GameState &s,int kind)
{
    std::vector<int> result;
    for (const auto &entry:s.loadedChunks) for (const auto &o:entry.second.objects)
        if (o.kind==kind) result.push_back(o.index);
    if (s.loadedChunks.empty())
    {
        const auto &map=GameContent::Get().map;
        const size_t count=kind==0 ? s.npcs.size() : kind==1 ? s.animals.size() : kind==2 ? s.gatherNodes.size() :
            kind==3 ? s.fieldMonsters.size() : kind==4 ? map.houses.size() : kind==5 ? map.trees.size() : map.landmarks.size();
        for (size_t i=0;i<count;++i) result.push_back(static_cast<int>(i));
    }
    return result;
}
inline void Update(GameState &s)
{
    const auto center=Key(s.player);
    if (center.first==s.streamX && center.second==s.streamZ && !s.loadedChunks.empty()) { RefreshDynamic(s); return; }
    s.streamX=center.first; s.streamZ=center.second;
    for (auto it=s.loadedChunks.begin();it!=s.loadedChunks.end();)
        if (std::abs(it->first.first-center.first)>1 || std::abs(it->first.second-center.second)>1)
        { it=s.loadedChunks.erase(it); ++s.chunkUnloads; }
        else ++it;
    for (int z=center.second-1;z<=center.second+1;++z)
        for (int x=center.first-1;x<=center.first+1;++x)
        {
            const std::pair<int,int> key={x,z};
            if (s.loadedChunks.count(key)) continue;
            LoadedChunk chunk;
            const auto add=[&](Vec2 p,int kind,int index) { if (Key(p)==key) chunk.objects.push_back({kind,index}); };
            const auto &map=GameContent::Get().map;
            for (size_t i=0;i<map.houses.size();++i) add(map.houses[i].position,4,static_cast<int>(i));
            for (size_t i=0;i<map.trees.size();++i) add(map.trees[i].position,5,static_cast<int>(i));
            for (size_t i=0;i<map.landmarks.size();++i) add(map.landmarks[i].position,6,static_cast<int>(i));
            s.loadedChunks.emplace(key,std::move(chunk)); ++s.chunkLoads;
        }
    RefreshDynamic(s);
}
}
