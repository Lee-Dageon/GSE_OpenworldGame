#pragma once
#include "GameContent.h"
#include "NpcSystem.h"
#include "NpcActivities.h"
#include "AdventureLife.h"
#include "RegionContent.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <locale>
#include <sstream>
#include <stdexcept>

// Monitoring reads game state on the game thread; it never changes simulation state.
namespace WorldMonitor
{
inline std::string Text(const std::wstring &value)
{
    if (value.empty()) return {};
    const int size = WideCharToMultiByte(CP_UTF8, 0, value.data(), static_cast<int>(value.size()), nullptr, 0, nullptr, nullptr);
    std::string result(size, '\0');
    WideCharToMultiByte(CP_UTF8, 0, value.data(), static_cast<int>(value.size()), result.data(), size, nullptr, nullptr);
    return result;
}

inline std::string Quote(const std::string &value)
{
    std::ostringstream out;
    out << '"';
    for (unsigned char c : value)
    {
        if (c == '"' || c == '\\') out << '\\' << c;
        else if (c < 32) out << "\\u" << std::hex << std::setw(4) << std::setfill('0') << static_cast<int>(c);
        else out << c;
    }
    out << '"';
    return out.str();
}

inline void Number(std::ostream &out, double value)
{
    if (std::isfinite(value)) out << value;
    else out << "null";
}

inline std::string Region(Vec2 p)
{
    // The smallest containing area wins when the story's region rectangles overlap.
    const GameContent::StoryRegion *found = nullptr;
    float area = 0;
    for (const auto &r : GameContent::Get().story.regions)
        if (p.x >= r.minimumX && p.x <= r.maximumX && p.z >= r.minimumZ && p.z <= r.maximumZ)
        {
            const float candidate = (r.maximumX-r.minimumX)*(r.maximumZ-r.minimumZ);
            if (!found || candidate < area) { found = &r; area = candidate; }
        }
    return found ? found->id : "outside";
}

inline std::string Snapshot(const GameState &s)
{
    std::ostringstream npcs, monsters, regions;
    npcs.imbue(std::locale::classic()); monsters.imbue(std::locale::classic());
    struct Totals {
        int population=0, present=0, injured=0, alive=0, working=0, mined=0, gathered=0, hunted=0, items=0;
        std::array<int,3> preferences={};
    };
    std::map<std::string, Totals> totals;
    int npcCount=0, npcAlive=0, monsterCount=0, monsterAlive=0, unloadedNpcs=0, unloadedMonsters=0;
    const auto position = [](std::ostream &out, Vec2 p) {
        out << "{\"x\":"; Number(out,p.x); out << ",\"z\":"; Number(out,p.z); out << '}';
    };
    for (size_t i=0; i<s.npcs.size(); ++i)
    {
        const auto &n=s.npcs[i];
        const auto home=Region(n.wanderSeed==0 ? n.position : n.home), current=Region(n.position);
        auto &t=totals[home];
        if (n.health>0) { ++t.population; ++npcAlive; }
        if (n.health>0 && NpcSystem::Role(n)!=0) ++t.preferences[NpcActivities::Preference(n)];
        if (n.health>0 && n.health<100) ++t.injured;
        if (n.health>0 && n.work.target>=0) ++t.working;
        t.mined+=n.work.mined; t.gathered+=n.work.gathered; t.hunted+=n.work.hunted;
        for (int amount:n.work.inventory.stacks) t.items+=amount;
        ++totals[current].present;
        if (npcCount++) npcs << ',';
        const auto &definitions=GameContent::Get().map.npcs;
        const auto id=i<definitions.size() ? definitions[i].id : "npc_"+std::to_string(i);
        npcs << "{\"id\":" << Quote(id) << ",\"identity\":" << n.identity
             << ",\"name\":" << Quote(Text(NpcSystem::Name(n))) << ",\"job\":" << Quote(Text(NpcSystem::Job(n)))
             << ",\"home_region\":" << Quote(home) << ",\"region\":" << Quote(current)
             << ",\"loaded\":true,\"health\":"; Number(npcs,n.health);
        npcs << ",\"status\":" << Quote(NpcActivities::Status(n))
             << ",\"position\":"; position(npcs,n.position);
        npcs << ",\"disposition\":" << Quote(Text(NpcActivities::PreferenceName(n)))
             << ",\"friendship\":" << AdventureLife::Count(s,n.identity==1 ? "doran_friendship" : "friendship_"+std::to_string(n.identity))
             << ",\"remaining_seconds\":"; Number(npcs,n.work.remaining);
        npcs << ",\"completed\":{\"mining\":" << n.work.mined << ",\"gathering\":" << n.work.gathered
             << ",\"hunting\":" << n.work.hunted << "},\"coins\":" << n.work.coins << ",\"last_result\":" << Quote(Text(n.work.lastResult))
             << ",\"target\":";
        const int target=n.work.target;
        if (target>=0 && n.work.task==2 && static_cast<size_t>(target)<s.animals.size())
            npcs << Quote("animal/"+std::to_string(target));
        else if (target>=0 && n.work.task!=2 && static_cast<size_t>(target)<s.gatherNodes.size())
            npcs << Quote(Text(ItemName(HarvestSystem::Item(s.gatherNodes[target]))));
        else npcs << "null";
        npcs << ",\"inventory\":[";
        bool itemComma=false;
        for (size_t item=0;item<n.work.inventory.stacks.size();++item)
        {
            const int amount=n.work.inventory.stacks[item]; if (amount<=0) continue;
            if (itemComma) npcs << ','; itemComma=true;
            npcs << "{\"item_id\":" << item << ",\"name\":" << Quote(Text(ItemName(static_cast<ItemId>(item))))
                 << ",\"count\":" << amount << '}';
        }
        npcs << "]}";
    }
    const auto enemy = [&](const std::string &id, const MonsterState &m, bool collected) {
        if (monsterCount++) monsters << ',';
        const auto region=Region(m.position);
        if (m.health>0 && !collected) { ++monsterAlive; ++totals[region].alive; }
        monsters << "{\"id\":" << Quote(id) << ",\"kind\":" << Quote(m.definition.id)
                 << ",\"name\":" << Quote(Text(m.definition.name)) << ",\"region\":" << Quote(region)
                 << ",\"loaded\":true,\"health\":" << m.health << ",\"max_health\":" << m.maxHealth
                 << ",\"status\":" << Quote(collected ? "collected" : m.health<=0 ? "dead" : "alive")
                 << ",\"position\":"; position(monsters,m.position); monsters << '}';
    };
    if (!s.monster.definition.id.empty()) enemy("encounter",s.monster,false);
    for (size_t i=0;i<s.fieldMonsters.size();++i)
        enemy("field_"+std::to_string(i),s.fieldMonsters[i].monster,s.fieldMonsters[i].collected);
    for (size_t i=0;i<s.eventMonsters.size();++i)
        enemy("event_"+std::to_string(i),s.eventMonsters[i].monster,s.eventMonsters[i].collected);
    for (const auto &entry:AdventureLife::Enemies(s)) enemy(entry.first,entry.second,false);

    // Keep unstreamed residents visible, without pretending their simulation is running.
    static const auto definitions=[] {
        std::vector<RegionRuntime> result;
        for (const auto &d:RegionContent::Catalog()) result.push_back(RegionContent::Load(d));
        return result;
    }();
    for (const auto &definition:definitions)
    {
        const auto live=s.regions.find(definition.id);
        const bool loaded=live!=s.regions.end();
        const auto &r=loaded ? live->second : definition;
        for (const auto &site:r.sites)
        {
            if (site.kind!=0) continue;
            ++totals[r.id].population; ++totals[r.id].present;
            if (npcCount++) npcs << ',';
            if (!loaded) ++unloadedNpcs; else ++npcAlive;
            npcs << "{\"id\":" << Quote(r.id+"/"+site.id) << ",\"name\":" << Quote(Text(site.name))
                 << ",\"job\":" << Quote(Text(L"지역 안내자")) << ",\"home_region\":" << Quote(r.id)
                 << ",\"region\":" << Quote(r.id) << ",\"loaded\":" << (loaded ? "true" : "false")
                 << ",\"health\":null,\"status\":" << Quote(loaded ? "static" : "unloaded")
                 << ",\"position\":"; position(npcs,site.position);
            npcs << ",\"disposition\":null}";
        }
        if (loaded) for (const auto &e:r.enemies) enemy(r.id+"/"+e.id,e.monster,e.collected);
        else unloadedMonsters+=static_cast<int>(r.enemies.size());
    }
    bool comma=false;
    const auto regionRow=[&](const std::string &id,const std::wstring &name) {
        if (comma) regions << ','; comma=true;
        const auto &t=totals[id];
        const bool streamed=std::any_of(definitions.begin(),definitions.end(),[&](const RegionRuntime &r){return r.id==id;});
        const bool loaded=!streamed || s.regions.count(id)!=0;
        regions << "{\"id\":" << Quote(id) << ",\"name\":" << Quote(Text(name))
                << ",\"loaded\":" << (loaded ? "true" : "false") << ",\"population\":" << t.population
                << ",\"npc_present\":" << t.present << ",\"injured\":" << t.injured << ",\"monsters_alive\":";
        if (loaded) regions << t.alive; else regions << "null";
        regions << ",\"mood\":";
        if (!loaded) regions << "null";
        else regions << Quote(t.alive>0 ? "threatened" : t.injured>0 ? "injured" : "calm");
        regions << ",\"mood_source\":\"derived\",\"rumors\":";
        if (!loaded) regions << "null";
        else
        {
            std::vector<std::wstring> rumors;
            const bool village=id==Region(s.world.elder);
            const auto *rumor=AdventureLife::Find(s,"rumor");
            if (rumor && rumor->health==1 && (village || id==Region(rumor->position)))
                rumors.push_back(L"버려진 수레의 보물 소문 · 지도 목표 추적 중");
            if (village && (s.worldEventStage==1 || s.worldEventStage==2))
                rumors.push_back(s.worldEventStage==1 ? L"짐승의 마을 습격 경보" : L"마을 방어 진행 중");
            regions << '[';
            for (size_t i=0;i<rumors.size();++i) { if (i) regions << ','; regions << Quote(Text(rumors[i])); }
            regions << ']';
        }
        regions << ",\"rumors_source\":\"active_adventures_and_events\",\"disposition\":";
        if (!loaded) regions << "null";
        else regions << Quote(Text(L"채굴 "+std::to_wstring(t.preferences[0])+L" · 채집 "+
            std::to_wstring(t.preferences[1])+L" · 사냥 "+std::to_wstring(t.preferences[2])));
        regions << ",\"disposition_source\":\"resident_work_preferences\""
                << ",\"workers\":" << t.working << ",\"items_held\":" << t.items
                << ",\"mining_completed\":" << t.mined << ",\"gathering_completed\":" << t.gathered
                << ",\"hunts_completed\":" << t.hunted << '}';
    };
    for (const auto &r:GameContent::Get().story.regions) regionRow(r.id,r.name);
    regionRow("outside",L"지역 밖");
    std::ostringstream out; out.imbue(std::locale::classic());
    const auto now=std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch()).count();
    out << "{\"schema_version\":1,\"timestamp_ms\":" << now << ",\"pid\":" << GetCurrentProcessId()
        << ",\"world_time\":"; Number(out,s.worldTime);
    out << ",\"simulation_time\":"; Number(out,s.time);
    out << ",\"player\":{\"position\":"; position(out,s.player);
    out << ",\"health\":"; Number(out,s.health);
    out << ",\"weapon_style\":" << s.weaponStyle << ",\"attack_remaining\":"; Number(out,s.attack);
    out << ",\"quest\":" << static_cast<int>(s.quest) << ",\"story_step\":" << s.storyStep
        << ",\"book_page\":" << s.adventurePage << ",\"bestiary_index\":" << s.bestiaryIndex << '}';
    out << ",\"audio\":{\"ready\":" << (s.audioReady ? "true" : "false")
        << ",\"muted\":" << (s.audioMuted ? "true" : "false") << ",\"events\":" << s.audioEvents
        << ",\"frames_played\":" << s.audioFramesPlayed << '}';
    out << ",\"counts\":{\"npcs\":" << npcCount << ",\"npcs_alive_loaded\":" << npcAlive
        << ",\"npcs_unloaded\":" << unloadedNpcs << ",\"monsters_loaded\":" << monsterCount
        << ",\"monsters_alive\":" << monsterAlive << ",\"monsters_unloaded\":" << unloadedMonsters
        << ",\"npcs_working\":" << std::count_if(s.npcs.begin(),s.npcs.end(),[](const NpcState &n){return n.health>0 && n.work.target>=0;})
        << ",\"animals_alive\":" << std::count_if(s.animals.begin(),s.animals.end(),[](const AnimalState &a){return a.health>0 && !a.collected;})
        << "},\"simulation_paused\":" << (s.inventoryOpen || s.journalOpen || s.adventureOpen || s.prologueTime>=0 || s.bossIntroTime>=0 ? "true" : "false")
        << ",\"regions\":[" << regions.str() << "],\"npcs\":[" << npcs.str() << "],\"monsters\":[" << monsters.str() << ']'
        << ",\"animals\":[";
    for (size_t i=0;i<s.animals.size();++i)
    {
        const auto &a=s.animals[i];
        if (i) out << ',';
        out << "{\"id\":" << Quote("animal/"+std::to_string(i)) << ",\"name\":" << Quote(Text(WildlifeSystem::Name(a.column)))
            << ",\"region\":" << Quote(Region(a.position)) << ",\"health\":" << a.health
            << ",\"status\":" << Quote(a.collected ? "collected" : a.health<=0 ? "dead" : "alive")
            << ",\"position\":"; position(out,a.position);
        out << ",\"hunter\":";
        if (a.npcHunter>=0 && static_cast<size_t>(a.npcHunter)<s.npcs.size() && !a.collected)
            out << Quote(Text(NpcSystem::Name(s.npcs[a.npcHunter])));
        else out << "null";
        out << '}';
    }
    out << "],\"activity_events\":[";
    bool eventComma=false;
    for (const auto &event:s.npcActivityEvents)
    {
        if (eventComma) out << ','; eventComma=true;
        const auto actor=std::find_if(s.npcs.begin(),s.npcs.end(),[&](const NpcState &n){return n.identity==event.identity;});
        out << "{\"sequence\":" << event.sequence << ",\"time\":"; Number(out,event.time);
        out << ",\"npc_identity\":" << event.identity << ",\"name\":"
            << Quote(actor==s.npcs.end() ? "" : Text(NpcSystem::Name(*actor)))
            << ",\"region\":" << Quote(actor==s.npcs.end() ? "outside" : Region(actor->home))
            << ",\"message\":" << Quote(Text(event.message)) << '}';
    }
    out << "],\"adventure\":{\"book_open\":" << (s.adventureOpen ? "true" : "false") << ",\"book_page\":" << s.adventurePage
        << ",\"rumor_active\":" << (AdventureLife::Count(s,"rumor")==1 ? "true" : "false")
        << ",\"expedition_stage\":" << AdventureLife::Count(s,"expedition")
        << ",\"solution\":" << Quote(Text(AdventureLife::ModeName(s)))
        << ",\"village_trust\":" << AdventureLife::Count(s,"village_trust")
        << ",\"doran_friendship\":" << AdventureLife::Count(s,"doran_friendship")
        << ",\"market_level\":" << AdventureLife::Count(s,"market_level")
        << ",\"expeditions_completed\":" << AdventureLife::Count(s,"expeditions_completed")
        << ",\"rumors_completed\":" << AdventureLife::Count(s,"rumors_completed")
        << ",\"elites_completed\":" << AdventureLife::Count(s,"elites_completed")
        << ",\"selected_mastery\":" << WeaponMastery::Selected(s) << ",\"mastery_levels\":["
        << WeaponMastery::Level(s,0) << ',' << WeaponMastery::Level(s,1) << ',' << WeaponMastery::Level(s,2) << "]}";
    int evacuating=0,sheltered=0;
    for (const auto &n:s.npcs) if (n.health>0 && n.work.evacuating)
        { if (n.work.activity==NpcActivity::Sheltered) ++sheltered; else ++evacuating; }
    out << ",\"natural_disaster\":{\"kind\":" << Quote(Text(NaturalDisasters::Name(s)))
        << ",\"phase\":" << Quote(Text(NaturalDisasters::PhaseName(s))) << ",\"phase_id\":" << NaturalDisasters::Phase(s)
        << ",\"remaining_seconds\":"; Number(out,NaturalDisasters::Timer(s,"state"));
    out << ",\"center\":"; position(out,NaturalDisasters::Center(s));
    out << ",\"shelter\":"; position(out,NaturalDisasters::Shelter(s));
    out << ",\"radius\":"; Number(out,NaturalDisasters::Radius(s));
    out << ",\"evacuating\":" << evacuating << ",\"sheltered\":" << sheltered
        << ",\"village_damage\":" << NaturalDisasters::Value(s,"damage")
        << ",\"resources_affected\":" << NaturalDisasters::Value(s,"resource_losses")
        << ",\"npcs_injured\":" << NaturalDisasters::Value(s,"npc_injured")
        << ",\"animals_lost\":" << NaturalDisasters::Value(s,"animal_losses")
        << ",\"aid_supplied\":" << (NaturalDisasters::Find(s,"aid") && NaturalDisasters::Find(s,"aid")->collected ? "true" : "false")
        << ",\"completed\":" << NaturalDisasters::Value(s,"completed") << ",\"repairs\":" << NaturalDisasters::Value(s,"repairs") << "}}";
    return out.str();
}

inline void Publish(const GameState &s)
{
    static auto next=std::chrono::steady_clock::time_point::min();
    const auto now=std::chrono::steady_clock::now();
    if (now<next) return;
    next=now+std::chrono::seconds(1);
    static bool warned=false;
    try
    {
        const auto directory=std::filesystem::temp_directory_path()/L"GreenwakeMonitor";
        std::filesystem::create_directories(directory);
        const auto target=directory/L"state.json", temporary=directory/(std::to_wstring(GetCurrentProcessId())+L".tmp");
        {
            std::ofstream file(temporary,std::ios::binary|std::ios::trunc);
            const auto json=Snapshot(s);
            file.write(json.data(),static_cast<std::streamsize>(json.size())); file.close();
            if (!file) throw std::runtime_error("cannot write monitoring snapshot");
        }
        if (!MoveFileExW(temporary.c_str(),target.c_str(),MOVEFILE_REPLACE_EXISTING))
            throw std::runtime_error("cannot replace monitoring snapshot");
        warned=false;
    }
    catch (const std::exception &e)
    {
        if (!warned) std::cerr << "Monitor: " << e.what() << '\n';
        warned=true;
    }
}
}
