#include "../SimpleGame/GameAudio.h"
#include <cassert>
#include <cmath>
#include <iostream>

int main()
{
    std::array<double,9> signatures={};
    for (int c=0;c<9;++c)
    {
        const auto cue=static_cast<GameAudio::Cue>(c); const int count=GameAudio::Length(cue);
        double energy=0; float previous=0; bool changed=false;
        for (int i=0;i<count;++i)
        {
            const float sample=GameAudio::Synthesize(cue,i,count);
            assert(std::isfinite(sample) && std::abs(sample)<=1);
            energy+=sample*sample; signatures[c]+=sample*(i%71+1);
            changed=changed || sample!=previous; previous=sample;
        }
        assert(energy>.01 && changed);
        assert(GameAudio::Synthesize(cue,0,count)==0 && GameAudio::Synthesize(cue,count,count)==0);
        for (int other=0;other<c;++other) assert(std::abs(signatures[c]-signatures[other])>.0001);
    }
    GameAudio::Engine audio(false);
    assert(!audio.Start() && !audio.Ready() && !audio.Muted());
    GameState state={}; state.prologueTime=-1;
    auto tick=[&](float seconds=.1f) { state.time+=seconds; state.worldTime+=seconds; audio.Update(state,seconds,true); };
    tick(); assert(audio.Events()==0);
    state.attack=.3f; tick(); assert(audio.Events()==1);
    state.attack=.2f; tick(); assert(audio.Events()==1);
    state.attackHitTime=.25f; tick(); const auto hits=audio.Events(); assert(hits==2);
    state.attackHitTime=.15f; tick(); assert(audio.Events()==hits);
    state.moving=true;
    for (int i=0;i<10;++i) tick(); // A blocked character produces no footsteps.
    assert(audio.Events()==hits);
    state.player.x+=1; tick(); assert(audio.Events()==hits+1);
    audio.SetMuted(true); state.attack=.5f; tick(); assert(audio.Events()==hits+1 && audio.Muted());
    audio.SetMuted(false); tick(); assert(audio.Events()==hits+1); // No attack burst after unmuting.
    state.inventoryOpen=true; state.attack=.9f; tick(); assert(audio.Events()==hits+1);
    state.inventoryOpen=false; tick(); assert(audio.Events()==hits+1);
    audio.Update(state,.1f,false); state.attack=1; tick(); assert(audio.Events()==hits+1);
    state.time=0; state.attackHitTime=1; audio.Update(state,.1f,true); assert(audio.Events()==hits+1);
    GameAudio::Engine bow(false); GameState archer={}; archer.prologueTime=-1; archer.weaponStyle=2;
    bow.Update(archer,.1f,true);
    archer.attack=.3f; archer.attackPending=true; bow.Update(archer,.1f,true);
    const auto before=bow.Events();
    archer.attack=0; archer.attackPending=false; ++archer.bowReleaseSequence;
    bow.Update(archer,.1f,true); assert(bow.Events()==before+1); // A slow frame may cross the entire release.
    bow.Update(archer,.1f,true); assert(bow.Events()==before+1);
    archer.attack=.3f; archer.attackPending=true; bow.Update(archer,.1f,true);
    archer.attack=0; archer.attackPending=false; bow.Update(archer,.1f,true);
    assert(bow.Events()==before+1); // Cancelling a drawn arrow never makes a release sound.
    GameAudio::Engine warning(false); GameState danger={}; danger.prologueTime=-1;
    danger.regionProgress["natural_disasters"].objects["state"].health=NaturalDisasters::Warning;
    warning.Update(danger,.1f,true); assert(warning.Events()==1);
    for (int i=0;i<60;++i) warning.Update(danger,.1f,true);
    assert(warning.Events()==1);
    for (int i=0;i<15;++i) warning.Update(danger,.1f,true);
    assert(warning.Events()==2);
    GameAudio::Engine miner(false); GameState mining={}; mining.prologueTime=-1;
    mining.gatherNodes.push_back({}); mining.gatherNodes.back().kind=4;
    miner.Update(mining,.1f,true); mining.lootNode=0; mining.lootTime=3;
    miner.Update(mining,.1f,true); assert(miner.Events()==1);
    for (int i=0;i<3;++i) miner.Update(mining,.1f,true);
    assert(miner.Events()==1);
    mining.lootTime=0;
    for (int i=0;i<10;++i) miner.Update(mining,.1f,true);
    assert(miner.Events()==1);
    GameAudio::Engine regional(false); GameState frontier={}; frontier.prologueTime=-1;
    auto &guard=frontier.regionProgress["village_adventures"].objects["elite_guard"];
    guard.health=10; guard.rewarded=true; guard.position=frontier.player;
    for (int i=0;i<40;++i) regional.Update(frontier,.25f,true);
    assert(regional.Events()==1);
    audio.Stop();
    std::cout << "PASS: nine distinct bounded audio cues, dry-run policy, real footsteps, hit edges, mute/menu/focus/load suppression\n";
}
