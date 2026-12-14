#pragma once
#include "GameState.h"
#include "NaturalDisasterState.h"
#include "PrologueSystem.h"
#include <Windows.h>
#include <mmsystem.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

#pragma comment(lib,"winmm.lib")

// Original synthesized sounds; no external recordings or audio runtime are required.
namespace GameAudio
{
constexpr int SampleRate=22050;
constexpr float Pi=3.14159265358979323846f;
enum class Cue { Swing,Spear,Bow,Hit,Mining,Footstep,Beast,Alarm,Pickup };
inline float Noise(std::uint32_t index)
{
    index^=index>>16; index*=0x7feb352du; index^=index>>15; index*=0x846ca68bu; index^=index>>16;
    return static_cast<float>(index&65535u)/32767.5f-1.0f;
}
inline int Length(Cue cue)
{
    constexpr float seconds[]={.24f,.27f,.35f,.20f,.31f,.17f,.85f,1.05f,.30f};
    return static_cast<int>(seconds[static_cast<int>(cue)]*SampleRate);
}
// Sample coordinates, rather than wall-clock time, make assets reproducible and testable.
inline float Synthesize(Cue cue,int sample,int total)
{
    if (sample<0 || sample>=total || total<=1) return 0;
    const float t=static_cast<float>(sample)/SampleRate;
    const float u=static_cast<float>(sample)/(total-1);
    const float envelope=std::min(1.0f,u*80)*std::pow(1-u,2.0f);
    const auto seed=static_cast<std::uint32_t>(sample)+static_cast<std::uint32_t>(cue)*190081u;
    const float noise=Noise(seed),grain=Noise(seed/5+71);
    const auto tone=[&](float hz) { return std::sin(2*Pi*hz*t); };
    float sound=0;
    switch (cue)
    {
    case Cue::Swing: sound=(noise*.72f+grain*.20f)*std::sin(Pi*u); break;
    case Cue::Spear: sound=(noise*.48f+tone(180-90*u)*.32f)*std::sin(Pi*u)*1.1f; break;
    case Cue::Bow: sound=tone(290-130*u)*.45f+tone(580-260*u)*.18f+noise*.25f*std::exp(-t*38); break;
    case Cue::Hit: sound=tone(105-55*u)*.65f+noise*.48f*std::exp(-t*25); break;
    case Cue::Mining: sound=tone(1240)*.36f+tone(1867)*.20f+noise*.44f*std::exp(-t*60); break;
    case Cue::Footstep: sound=(grain*.55f+noise*.26f+tone(76)*.16f)*std::exp(-t*12); break;
    case Cue::Beast: sound=(tone(91+24*std::sin(t*11))*.58f+tone(185)*.14f+grain*.25f)*(0.5f+.5f*std::sin(Pi*u)); break;
    case Cue::Alarm: sound=(tone(360+100*std::sin(t*8))*.5f+tone(720)*.14f)*std::pow(std::sin(Pi*u),2.0f); break;
    case Cue::Pickup: sound=tone(660+220*u)*.42f+tone(990+330*u)*.15f; break;
    }
    return std::clamp(sound*envelope,-1.0f,1.0f);
}

class Engine
{
public:
    explicit Engine(bool enableDevice=true):m_EnableDevice(enableDevice) {}
    ~Engine() { Stop(); }
    Engine(const Engine&)=delete;
    Engine& operator=(const Engine&)=delete;
    bool Start()
    {
        if (m_Output) return true;
        if (!m_EnableDevice) return false;
        WAVEFORMATEX format={}; format.wFormatTag=WAVE_FORMAT_PCM;
        format.nChannels=2; format.nSamplesPerSec=SampleRate; format.wBitsPerSample=16;
        format.nBlockAlign=4; format.nAvgBytesPerSec=SampleRate*4;
        if (waveOutOpen(&m_Output,WAVE_MAPPER,&format,0,0,CALLBACK_NULL)!=MMSYSERR_NOERROR)
        { m_Output=nullptr; return false; }
        for (size_t i=0;i<m_Headers.size();++i)
        {
            auto &header=m_Headers[i]; header={};
            header.lpData=reinterpret_cast<LPSTR>(m_Buffers[i].data());
            header.dwBufferLength=static_cast<DWORD>(sizeof(m_Buffers[i]));
            if (waveOutPrepareHeader(m_Output,&header,sizeof(header))!=MMSYSERR_NOERROR)
            { Stop(); return false; }
        }
        return true;
    }
    void Stop()
    {
        if (m_Output)
        {
            waveOutReset(m_Output);
            for (auto &header:m_Headers) if (header.dwFlags&WHDR_PREPARED)
                waveOutUnprepareHeader(m_Output,&header,sizeof(header));
            waveOutClose(m_Output); m_Output=nullptr;
        }
        m_Queued={}; m_HavePrevious=false; m_Voices={}; m_Master=0;
        m_PrologueTime=-1; m_PrologueStepTime=0;
    }
    void SetMuted(bool muted)
    {
        if (m_Muted==muted) return;
        m_Muted=muted; Silence(); m_HavePrevious=false;
    }
    bool Muted() const { return m_Muted; }
    bool Ready() const { return m_Output!=nullptr; }
    std::uint64_t Events() const { return m_Events; }
    std::uint64_t FramesPlayed() const
    {
        if (!m_Output) return 0;
        MMTIME time={}; time.wType=TIME_SAMPLES;
        if (waveOutGetPosition(m_Output,&time,sizeof(time))!=MMSYSERR_NOERROR) return 0;
        return time.wType==TIME_SAMPLES ? time.u.sample : time.wType==TIME_BYTES ? time.u.cb/4 : 0;
    }
    void Update(const GameState &state,float dt,bool focused)
    {
        const bool paused=!focused || m_Muted || !std::isfinite(dt) || dt<=0 ||
            state.inventoryOpen || state.journalOpen || state.adventureOpen;
        if (paused)
        {
            if (!m_Suspended) Silence();
            m_Suspended=true; Remember(state); m_HavePrevious=false;
            m_PrologueTime=state.prologueTime; return;
        }
        dt=std::min(dt,.25f);
        m_Suspended=false;
        if (state.prologueTime>=0)
        {
            UpdatePrologue(state,dt);
            Submit(state);
            return;
        }
        if (m_PrologueTime>=0)
        {
            Silence(); m_HavePrevious=false; m_PrologueTime=-1;
        }
        const float moved=std::hypot(state.player.x-m_Previous.player.x,state.player.z-m_Previous.player.z);
        const bool reset=!m_HavePrevious || state.time<m_Previous.time || moved>12 || state.bowReleaseSequence<m_Previous.shots ||
            std::abs(state.worldTime-m_Previous.worldTime)>std::max(5.0,static_cast<double>(dt)*4);
        if (reset)
        {
            Silence(); Remember(state); m_HavePrevious=true;
            m_StepDistance=0; m_StepTime=0; m_MiningTime=0; m_BeastTime=8; m_AlarmTime=0;
        }
        else
        {
            const bool started=state.attack>0 && (m_Previous.attack<=0 || state.attack>m_Previous.attack+.03f);
            if (started && state.weaponStyle!=2) Emit(state.weaponStyle==1 ? Cue::Spear : Cue::Swing);
            if (state.bowReleaseSequence>m_Previous.shots) Emit(Cue::Bow);
            const float last=state.damageNumbers.empty() ? 0 : state.damageNumbers.back().remaining;
            if (state.attackHitTime>m_Previous.hit+.005f || state.playerHitTime>m_Previous.hurt+.005f ||
                (!state.damageNumbers.empty() && (state.damageNumbers.size()>m_Previous.damageCount || last>m_Previous.lastDamage+.005f)))
                Emit(Cue::Hit);
            if (state.lootPickupTime>m_Previous.pickup+.005f) Emit(Cue::Pickup);
            m_StepTime+=dt;
            if (state.moving && moved>.0001f && moved<3 && state.dodge<=0)
            {
                m_StepDistance+=moved;
                if (m_StepDistance>=(state.horse.mounted ? 1.6f : .8f) && m_StepTime>.18f)
                { Emit(Cue::Footstep); m_StepDistance=0; m_StepTime=0; }
            }
            else if (!state.moving) m_StepDistance=0;
            const bool mining=state.lootTime>0 && state.lootNode>=0 && static_cast<size_t>(state.lootNode)<state.gatherNodes.size() &&
                state.gatherNodes[state.lootNode].kind>=4 && state.gatherNodes[state.lootNode].kind<=11;
            if (mining)
            {
                m_MiningTime-=dt;
                if (state.lootNode!=m_Previous.node || m_Previous.loot<=0 || m_MiningTime<=0)
                { Emit(Cue::Mining); m_MiningTime=.55f; }
            }
            else m_MiningTime=0;
        }
        const int phase=NaturalDisasters::Phase(state);
        m_AlarmTime-=dt;
        if (phase==NaturalDisasters::Warning || phase==NaturalDisasters::Active)
        {
            if (phase!=m_Previous.phase || m_AlarmTime<=0)
            { Emit(Cue::Alarm,.45f); m_AlarmTime=phase==NaturalDisasters::Warning ? 7.0f : 14.0f; }
        }
        else m_AlarmTime=0;
        m_BeastTime-=dt;
        if (m_BeastTime<=0)
        {
            Vec2 nearest={}; float distance=24;
            const auto consider=[&](Vec2 p) {
                const float d=std::hypot(p.x-state.player.x,p.z-state.player.z);
                if (d<distance) { distance=d; nearest=p; }
            };
            for (const auto &animal:state.animals) if (animal.health>0 && !animal.collected) consider(animal.position);
            for (const auto &field:state.fieldMonsters) if (field.monster.health>0 && !field.collected) consider(field.monster.position);
            for (const auto &field:state.eventMonsters) if (field.monster.health>0) consider(field.monster.position);
            for (const auto &region:state.regions)
                for (const auto &enemy:region.second.enemies)
                    if (enemy.monster.health>0 && !enemy.collected) consider(enemy.monster.position);
            const auto adventures=state.regionProgress.find("village_adventures");
            if (adventures!=state.regionProgress.end()) for (const char *id:{"expedition_guard","elite_guard"})
            {
                const auto found=adventures->second.objects.find(id);
                if (found!=adventures->second.objects.end() && found->second.health>0 &&
                    found->second.rewarded && !found->second.collected) consider(found->second.position);
            }
            if (state.monster.health>0 && (state.quest==QuestStage::Hunt || state.storyStep>=0)) consider(state.monster.position);
            if (distance<24)
            {
                const float gain=std::pow(1-distance/24,2.0f)*.7f;
                const float pan=std::clamp(((nearest.x-state.player.x)-(nearest.z-state.player.z))/28,-.85f,.85f);
                Emit(Cue::Beast,gain,pan);
            }
            m_BeastTime=8;
        }
        Remember(state);
        Submit(state);
    }
private:
    void UpdatePrologue(const GameState &state,float dt)
    {
        const float t=state.prologueTime;
        if (m_PrologueTime<0 || t<m_PrologueTime)
        {
            Silence(); m_PrologueTime=0; m_PrologueStepTime=0;
        }
        const auto crossed=[&](float at) { return m_PrologueTime<at && t>=at; };
        if (crossed(PrologueSystem::RoadEnd+.25f)) Emit(Cue::Beast,.9f,.45f);
        if (crossed(PrologueSystem::ChargeStart)) Emit(Cue::Swing,.85f,.3f);
        if (crossed(PrologueSystem::ImpactTime)) Emit(Cue::Hit);
        if (crossed(PrologueSystem::ImpactTime+.2f)) Emit(Cue::Mining,.55f);
        if (crossed(PrologueSystem::TheftTime)) Emit(Cue::Swing,.5f,.2f);
        m_PrologueStepTime-=dt;
        const bool escaping=t>=PrologueSystem::EscapeStart && t<PrologueSystem::EscapeEnd;
        if ((state.moving || escaping) && m_PrologueStepTime<=0)
        {
            Emit(Cue::Footstep,escaping ? .65f : .8f,escaping ? .55f : 0);
            m_PrologueStepTime=escaping ? .2f : .5f;
        }
        else if (!state.moving && !escaping) m_PrologueStepTime=0;
        m_PrologueTime=t;
        Remember(state); m_HavePrevious=false;
    }
    void Submit(const GameState &state)
    {
        if (m_Output)
        {
            for (size_t i=0;i<m_Headers.size();++i)
            {
                auto &header=m_Headers[i];
                // A prepared buffer is filled once initially, then only after the device returns it.
                if (m_Queued[i] && !(header.dwFlags&WHDR_DONE)) continue;
                Render(state,m_Buffers[i]);
                if (waveOutWrite(m_Output,&header,sizeof(header))!=MMSYSERR_NOERROR) { Stop(); break; }
                m_Queued[i]=true;
            }
        }
    }
    struct Voice { Cue cue=Cue::Swing; int sample=0,total=0; float gain=0,pan=0; };
    struct Previous
    {
        Vec2 player={}; float time=0,attack=0,hit=0,hurt=0,loot=0,pickup=0,lastDamage=0;
        double worldTime=0; bool pending=false; size_t damageCount=0; int node=-1,phase=0;
        std::uint64_t shots=0;
    } m_Previous;
    void Remember(const GameState &s)
    {
        m_Previous={s.player,s.time,s.attack,s.attackHitTime,s.playerHitTime,s.lootTime,s.lootPickupTime,
            s.damageNumbers.empty() ? 0 : s.damageNumbers.back().remaining,s.worldTime,s.attackPending,s.damageNumbers.size(),s.lootNode,NaturalDisasters::Phase(s),s.bowReleaseSequence};
    }
    void Silence()
    {
        if (m_Output) waveOutReset(m_Output);
        m_Voices={}; m_Queued={}; m_Master=0;
    }
    void Emit(Cue cue,float gain=1,float pan=0)
    {
        ++m_Events;
        auto *selected=&m_Voices[0];
        for (auto &voice:m_Voices)
        {
            if (voice.sample>=voice.total || voice.gain==0) { selected=&voice; break; }
            if (voice.sample>selected->sample) selected=&voice;
        }
        *selected={cue,0,Length(cue),std::clamp(gain,0.0f,1.0f)*.38f,std::clamp(pan,-1.0f,1.0f)};
    }
    void Render(const GameState &s,std::array<std::int16_t,2048> &buffer)
    {
        const float day=static_cast<float>(std::fmod(s.worldTime,600.0)/600.0);
        const bool night=day>.72f || day<.12f;
        for (size_t frame=0;frame<buffer.size()/2;++frame,++m_Sample)
        {
            const float white=Noise(m_Sample),side=Noise(m_Sample+1777u);
            m_Wind+=.015f*(white-m_Wind);
            const float wind=m_Wind*(s.weather==2 ? .34f : .13f);
            const float rain=(s.weather==1 || s.weather==2) ? (white*.014f+side*.012f) : 0;
            const float t=static_cast<float>(m_Sample%static_cast<std::uint32_t>(SampleRate*120))/SampleRate;
            const float insect=night && s.weather==0 ? std::sin(2*Pi*3100*t)*.004f*std::max(0.0f,std::sin(t*13)) : 0;
            const float bird=!night && s.weather==0 ? std::sin(2*Pi*(1800*t+40*std::sin(t*9)))*.009f*std::pow(std::max(0.0f,std::sin(t*.85f)),18.0f) : 0;
            float left=wind+rain+insect+bird,right=wind+rain*.9f+insect*.8f+bird*.7f;
            for (auto &voice:m_Voices) if (voice.gain>0 && voice.sample<voice.total)
            {
                const float sample=Synthesize(voice.cue,voice.sample++,voice.total)*voice.gain;
                left+=sample*std::sqrt((1-voice.pan)*.5f); right+=sample*std::sqrt((1+voice.pan)*.5f);
            }
            m_Master+=(.58f-m_Master)*.002f;
            buffer[frame*2]=static_cast<std::int16_t>(std::clamp(left*m_Master,-.92f,.92f)*32767);
            buffer[frame*2+1]=static_cast<std::int16_t>(std::clamp(right*m_Master,-.92f,.92f)*32767);
        }
    }
    bool m_EnableDevice=true,m_Muted=false,m_Suspended=false,m_HavePrevious=false;
    HWAVEOUT m_Output=nullptr;
    std::array<WAVEHDR,3> m_Headers={};
    std::array<std::array<std::int16_t,2048>,3> m_Buffers={};
    std::array<bool,3> m_Queued={};
    std::array<Voice,12> m_Voices={};
    std::uint64_t m_Events=0;
    std::uint32_t m_Sample=0;
    float m_Master=0,m_Wind=0,m_StepDistance=0,m_StepTime=0,m_MiningTime=0,m_BeastTime=8,m_AlarmTime=0;
    float m_PrologueTime=-1,m_PrologueStepTime=0;
};
}
