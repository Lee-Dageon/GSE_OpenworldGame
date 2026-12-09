#pragma once
#include "GameState.h"
#include "WorldLayout.h"
#include <algorithm>
#include <cmath>

namespace NaturalDisasters
{
enum KindId { Storm, Flood, Wildfire, Earthquake, Drought };
enum PhaseId { Calm, Warning, Active, Recovery };
inline const RegionObjectProgress *Find(const GameState &s,const std::string &id)
{
    const auto p=s.regionProgress.find("natural_disasters");
    if (p==s.regionProgress.end()) return nullptr;
    const auto r=p->second.objects.find(id);
    return r==p->second.objects.end() ? nullptr : &r->second;
}
inline int Value(const GameState &s,const std::string &id)
{ const auto *r=Find(s,id); return r ? std::max(0,r->health) : 0; }
inline float Timer(const GameState &s,const std::string &id)
{ const auto *r=Find(s,id); return r ? std::max(0.0f,r->timer) : 0; }
inline int Phase(const GameState &s) { return std::clamp(Value(s,"state"),0,3); }
inline int Kind(const GameState &s) { return std::clamp(Value(s,"kind"),0,4); }
inline bool Threat(const GameState &s) { return Phase(s)==Warning || Phase(s)==Active; }
inline const wchar_t *Name(const GameState &s)
{
    static const wchar_t *names[]={L"폭풍",L"홍수",L"산불",L"지진",L"가뭄"}; return names[Kind(s)];
}
inline const wchar_t *PhaseName(const GameState &s)
{
    static const wchar_t *names[]={L"평온",L"경보·대피",L"재해 발생",L"피해 복구"}; return names[Phase(s)];
}
inline Vec2 Center(const GameState &s) { const auto *r=Find(s,"state"); return r ? r->position : s.world.elder; }
inline Vec2 Shelter(const GameState &s) { const auto *r=Find(s,"shelter"); return r ? r->position : s.world.spawn; }
inline float Radius(const GameState &s) { return std::clamp(Timer(s,"radius"),0.0f,40.0f); }
inline float Distance(Vec2 a,Vec2 b) { return std::hypot(a.x-b.x,a.z-b.z); }
inline bool Inside(const GameState &s,Vec2 p) { return Distance(p,Center(s))<=Radius(s); }
inline bool Sheltered(const GameState &s,Vec2 p)
{ return Distance(p,Shelter(s))<=5 || Distance(p,s.world.elder)<=3; }
inline bool Unsafe(const GameState &s,Vec2 p) { return Threat(s) && Inside(s,p) && !Sheltered(s,p); }
inline bool CrossesDanger(const GameState &s,Vec2 from,Vec2 to)
{
    if (!Threat(s)) return false;
    const Vec2 c=Center(s),delta={to.x-from.x,to.z-from.z};
    const float squared=delta.x*delta.x+delta.z*delta.z;
    const float t=squared>.0001f ? std::clamp(((c.x-from.x)*delta.x+(c.z-from.z)*delta.z)/squared,0.0f,1.0f) : 0;
    if (Distance(c,{from.x+t*delta.x,from.z+t*delta.z})>Radius(s)) return false;
    const int steps=std::max(1,static_cast<int>(std::ceil(std::sqrt(squared)/.12f)));
    for (int i=0;i<=steps;++i)
        if (Unsafe(s,{from.x+delta.x*i/steps,from.z+delta.z*i/steps})) return true;
    return false;
}
inline Vec2 TravelTarget(const GameState &s,Vec2 from,Vec2 destination)
{
    if (Unsafe(s,from) || !CrossesDanger(s,from,destination)) return destination;
    // A protected island surrounded by danger is reached after the event, not through it.
    if (Unsafe(s,destination) || Sheltered(s,destination)) return from;
    const Vec2 center=Center(s); const float radius=Radius(s)+3;
    const float angle=std::atan2(from.z-center.z,from.x-center.x);
    const float turn=std::remainder(std::atan2(destination.z-center.z,destination.x-center.x)-angle,6.2831853f);
    for (float side:{1.0f,-1.0f})
    {
        const float nextAngle=angle+(Distance(from,center)<radius-1 ? 0 : (turn>=0 ? 1 : -1)*side*.35f);
        const Vec2 point={center.x+std::cos(nextAngle)*radius,center.z+std::sin(nextAngle)*radius};
        if (WorldLayout::CanMove(s.world,point,point,.12f) && !CrossesDanger(s,from,point)) return point;
    }
    return from;
}
inline float MovementFactor(const GameState &s,Vec2 p)
{
    if (Phase(s)!=Active || !Unsafe(s,p)) return 1;
    static const float factors[]={.75f,.55f,.8f,.65f,.9f}; return factors[Kind(s)];
}
inline float FarmFactor(const GameState &s)
{ return (Phase(s)==Active && Kind(s)==Drought ? .2f : 1.0f)*(1-std::min(100,Value(s,"damage"))*.005f); }
inline int Weather(const GameState &s)
{
    if (Phase(s)!=Active) return -1;
    return Kind(s)==Storm ? 2 : Kind(s)==Flood ? 1 : Kind(s)==Wildfire || Kind(s)==Drought ? 3 : -1;
}
}
