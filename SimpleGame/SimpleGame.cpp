#include "stdafx.h"
#include "GameConstants.h"
#include "AdventureHistory.h"

#include <GL/glew.h>
#include "GlfwSetup.h"
#include "Actor.h"
#include "GameInput.h"
#include "GameManager.h"
#include "GameState.h"
#include "GameUI.h"
#include "QuestSystem.h"
#include "Renderer.h"
#include "WorldRenderer.h"
#include "CraftingSystem.h"
#include "GameContent.h"
#include "StorySystem.h"
#include "BossIntro.h"
#include "LivingWorld.h"
#include "CombatSkills.h"
#include "PrologueSystem.h"
#include "RegionSystem.h"
#include "AdventureLife.h"
#include "WorldMonitor.h"
#include "GameAudio.h"

#include <Windows.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cwchar>
#include <exception>
#include <filesystem>
#include <iostream>
#include <iterator>
#include <memory>

namespace
{
constexpr int WindowWidth = 1280;
constexpr int WindowHeight = 720;

Renderer *g_Renderer = nullptr;
WorldRenderer *g_WorldRenderer = nullptr;
GameState g_GameState;
GameManager g_GameManager(g_GameState);
GameAudio::Engine g_Audio;
Actor g_SceneRoot("SceneRoot");
const char *g_CapturePath = nullptr;
std::string g_CaptureFilename;
int g_CaptureFrames = 0;
GLFWwindow *g_Window = nullptr;

std::uint64_t ElapsedMilliseconds()
{
    return static_cast<std::uint64_t>(glfwGetTime() * 1000.0);
}

void DrawChapterIntro()
{
    static std::string chapterId;
    static std::wstring chapterName, chapterTitle = L"튜토리얼";
    static float startedAt = g_GameState.time;
    const auto *step = StorySystem::Current(g_GameState);
    if (step && step->chapterId != chapterId)
    {
        for (const auto &chapter : GameContent::Get().story.chapters)
            if (chapter.id == step->chapterId)
            {
                chapterId = chapter.id;
                const auto separator = chapter.title.find(L':');
                chapterName = separator == std::wstring::npos ? L"" : chapter.title.substr(0, separator);
                chapterTitle = separator == std::wstring::npos ? chapter.title : chapter.title.substr(separator + 1);
                const auto first = chapterTitle.find_first_not_of(L" \t");
                chapterTitle = first == std::wstring::npos ? L"" : chapterTitle.substr(first);
                startedAt = g_GameState.time;
                break;
            }
    }
    const float elapsed = g_GameState.time - startedAt;
    if (elapsed < 0.0f || elapsed >= 3.5f || chapterTitle.empty())
        return;
    const float alpha = std::max(0.0f, std::min(1.0f, std::min(elapsed / .4f, 3.5f - elapsed)));
    const float scale = GameUiScale(g_GameState.width, g_GameState.height);
    const float centerX = g_GameState.width * .5f, centerY = g_GameState.height * .5f;
    g_Renderer->DrawSolidRect(0, 0, static_cast<float>(g_GameState.width), 150 * scale,
                              0, .025f, .03f, .025f, .72f * alpha);
    g_Renderer->DrawLabel(centerX, centerY + 18 * scale, chapterName.c_str(),
                          .9f, .72f, .4f, .9f * scale, alpha, true);
    g_Renderer->DrawLabel(centerX, centerY - 35 * scale, chapterTitle.c_str(),
                          1, .94f, .79f, 1.5f * scale, alpha, true);
}

void DrawWeather()
{
    const auto &s=g_GameState;
    const float cycle=static_cast<float>(std::fmod(s.worldTime,600.0)/600);
    if (NaturalDisasters::Threat(s))
    {
        const std::wstring alert=std::wstring(NaturalDisasters::Name(s))+L" · "+NaturalDisasters::PhaseName(s)+L" · "+std::to_wstring(static_cast<int>(NaturalDisasters::Timer(s,"state")))+L"초 · N 재난과 복구";
        g_Renderer->DrawLabel(s.width*.5f,s.height-100*GameUiScale(s.width,s.height),alert.c_str(),1,.7f,.3f,.65f*GameUiScale(s.width,s.height),1,true);
    }
    if (NaturalDisasters::Kind(s)==NaturalDisasters::Storm && NaturalDisasters::Timer(s,"flash")>0)
        g_Renderer->DrawSolidRect(0,0,static_cast<float>(s.width),static_cast<float>(s.height),0,1,1,1,.15f);
    const float night=std::max(0.0f,-std::sin(cycle*6.2831853f))*.32f;
    if (night>0) g_Renderer->DrawSolidRect(0,0,static_cast<float>(s.width),static_cast<float>(s.height),0,.025f,.04f,.15f,night);
    if (s.weather==3) g_Renderer->DrawSolidRect(0,0,static_cast<float>(s.width),static_cast<float>(s.height),0,.7f,.44f,.12f,.09f);
    if (s.weather==1 || s.weather==2 || s.weather==4)
    {
        for (int i=0;i<(s.weather==2 ? 120 : 60);++i)
        {
            const float x=std::fmod(i*97.3f+s.time*(s.weather==2 ? 60 : 15),static_cast<float>(s.width))-s.width*.5f;
            const float y=s.height*.5f-std::fmod(i*61.7f+s.time*(s.weather==4 ? 25 : 280),static_cast<float>(s.height));
            g_Renderer->DrawSolidRect(x,y,s.weather==4 ? 3.0f : 2.0f,s.weather==4 ? 3.0f : 18.0f,.22f,.72f,.85f,1,.4f);
        }
    }
}

void DrawJournal()
{
    const auto &s=g_GameState;
    const float scale=GameUiScale(s.width,s.height);
    const auto line=[&](float y,const std::wstring &text,float size=.6f) {
        g_Renderer->DrawLabel(s.width*.5f,s.height*.5f+y*scale,text.c_str(),1,.88f,.65f,size*scale,1,true);
    };
    if (s.prologueTime>=0)
    {
        const float t=s.prologueTime;
        const int scene=PrologueSystem::Scene(t);
        const wchar_t *titles[]={L"미개척지로 향하는 길",L"수풀 너머의 울음소리",L"갑작스러운 습격",L"장비를 빼앗기다",L"그린웨이크 야영지"};
        const wchar_t *captions[][2]={
            {L"나는 미개척지 조사대에 합류한",L"신참 사냥꾼이다."},
            {L"야영지를 앞두고, 거대한 짐승이",L"길을 막아섰다."},
            {L"돌진을 피하지 못했다.",L"충격에 철제 장비가 손에서 튕겨 나갔다."},
            {L"몸을 일으키기도 전에, 짐승이",L"철제 장비를 낚아채 달아났다."},
            {L"미라: 무사히 왔군요.",L"이곳의 사냥법부터 배워 봅시다."}};
        const float impact=std::max(0.0f,1-std::abs(t-PrologueSystem::ImpactTime)/.2f);
        if (impact>0)
            g_Renderer->DrawSolidRect(0,0,static_cast<float>(s.width),static_cast<float>(s.height),0,.65f,.08f,.025f,impact*.35f);
        const float fade=PrologueSystem::Fade(t);
        if (fade>0)
            g_Renderer->DrawSolidRect(0,0,static_cast<float>(s.width),static_cast<float>(s.height),0,0,0,0,fade);
        const float topBar=std::max(58.0f,68*scale),bottomBar=PrologueSystem::SubtitleBar(s);
        const float textScale=std::max(1.18f,1.4f*scale);
        const float opacity=1-PrologueSystem::ExitBlend(t);
        g_Renderer->DrawSolidRect(0,(s.height-topBar)*.5f,static_cast<float>(s.width),topBar,0,.01f,.015f,.02f,.96f*opacity);
        g_Renderer->DrawSolidRect(0,-(s.height-bottomBar)*.5f,static_cast<float>(s.width),bottomBar,0,.01f,.015f,.02f,.96f*opacity);
        g_Renderer->DrawLabel(s.width*.5f,s.height-topBar*.7f,titles[scene],.9f,.77f,.5f,std::max(1.1f,1.3f*scale),opacity,true);
        const float captionAlpha=opacity*(scene==4 ? PrologueSystem::Progress(t,PrologueSystem::CampTime,PrologueSystem::FadeEnd) : 1);
        g_Renderer->DrawLabel(s.width*.5f,bottomBar*.65f,captions[scene][0],1,.95f,.84f,textScale,captionAlpha,true);
        g_Renderer->DrawLabel(s.width*.5f,bottomBar*.36f,captions[scene][1],1,.95f,.84f,textScale,captionAlpha,true);
        if (t>=PrologueSystem::FadeEnd+1.5f)
            g_Renderer->DrawLabel(s.width*.5f,bottomBar*.07f,L"미라 장로에게 E로 대화",.9f,.77f,.5f,std::max(.9f,scale),opacity,true);
        g_Renderer->DrawLabel(s.width-100*std::max(.7f,scale),s.height-topBar-28*std::max(.7f,scale),L"ESC 건너뛰기",.85f,.85f,.85f,std::max(.85f,.95f*scale),opacity,true);
        return;
    }
    const std::wstring sky=std::wstring(LivingWorld::SeasonName(s))+L" · "+LivingWorld::WeatherName(s)+L" · "+
        std::to_wstring(LivingWorld::Day(s)+1)+L"일 · J 의뢰/거점 · N 모험 · Z 무기";
    g_Renderer->DrawLabel(18*scale,s.height-83*scale,sky.c_str(),.85f,.85f,.72f,.43f*scale);
    if (!s.journalOpen) return;
    g_Renderer->DrawSolidRect(0,0,620*scale,490*scale,0,.025f,.045f,.06f,.98f);
    line(208,L"모험 일지 · 동시 의뢰와 거점",1);
    line(7,L"기존 사냥 보고 "+std::to_wstring(s.completedHunts)+L" · 상세 사냥 "+std::to_wstring(AdventureHistory::TotalHunts(s))+L" · 발견 "+std::to_wstring(AdventureHistory::Discoveries(s)),.40f);
    line(181,RegionalEquipment::Equipped(s) ? L"M 기후 부적: 장착 · 방어 +2 · 날씨 둔화 방지" : L"M 기후 부적: 미장착 · 고원에서 제작",.48f);
    for (int i=0;i<5;++i)
    {
        const auto &c=s.contracts[i];
        const std::wstring status=std::wstring(LivingWorld::ContractName(i))+L"  "+std::to_wstring(c.progress)+L"/"+
            std::to_wstring(LivingWorld::Goals[i])+(c.active ? L" 진행" : L" 미수락")+L" · 완료 "+std::to_wstring(c.completed);
        line(153.0f-i*30.0f,status,.53f);
    }
    line(-8,L"추적 "+std::to_wstring(s.trackingStep)+L"/3 · 변종 시료 "+std::to_wstring(s.variantSamples)+L"/2 · 축제 단계 "+std::to_wstring(s.festivalStage),.51f);
    line(-37,L"사건 단계 "+std::to_wstring(s.worldEventStage)+L" · 방어 처치 "+std::to_wstring(s.worldEventKills)+L"/2 · 완료 "+std::to_wstring(s.worldEventCompleted),.51f);
    line(-65,L"주화 "+std::to_wstring(s.coins)+L" · 집/농장/상점/동료 "+std::to_wstring(s.baseLevels[0])+L"/"+
        std::to_wstring(s.baseLevels[1])+L"/"+std::to_wstring(s.baseLevels[2])+L"/"+std::to_wstring(s.baseLevels[3]));
    line(-98,L"1 의뢰 · 2 보고 · 3 수확 · 4 축제/교역 · Shift+4 재연",.48f);
    line(-125,L"5 휴식 · 6 흔적 추적 · 7 변종 조사 · 8 방어 사건 재연",.50f);
    line(-151,L"9 분실 장비 회수 · G 거점 · J/ESC 닫기 · 구조: 남쪽 (76,-58)",.42f);
    line(-179,L"가방 B/V 보관 T/Y 장비 F 창/활 · M 기후 부적 · K/L 저장/복원",.43f);
    if (s.messageTime>0) line(-215,s.message.substr(0,45),.5f);
}

void DrawAdventureBook()
{
    const auto &s=g_GameState;
    if (!s.adventureOpen) return;
    const float scale=GameUiScale(s.width,s.height);
    const float width=std::min(820*scale,s.width-32.0f),height=std::min(590*scale,s.height-32.0f);
    const float font=std::max(.8f,.86f*scale),step=std::max(22.0f,26*scale);
    const float cx=s.width*.5f,cy=s.height*.5f;
    g_Renderer->DrawSolidRect(0,0,static_cast<float>(s.width),static_cast<float>(s.height),0,0,0,0,.48f);
    g_Renderer->DrawSolidRect(0,0,width,height,0,.025f,.045f,.055f,.98f);
    const auto label=[&](float y,const std::wstring &text,float size,float r=1,float g=.91f,float b=.73f) {
        g_Renderer->DrawLabel(cx,y,text.c_str(),r,g,b,size,1,true);
    };
    const wchar_t *pages[]={L"마을과 원정",L"소문과 도전",L"무기 성장",L"재난과 복구",L"사냥 도감"};
    label(cy+height*.5f-std::max(28.0f,35*scale),L"모험 수첩 · "+std::wstring(pages[s.adventurePage]),std::max(.95f,1.15f*scale));
    const size_t limit=static_cast<size_t>(std::max(8.0f,(width-32)/(18*font)));
    const auto wrap=[limit](const std::wstring &text) {
        std::vector<std::wstring> result;
        for (size_t start=0;start<text.size();)
        {
            size_t end=std::min(start+limit,text.size());
            if (end<text.size()) { const auto space=text.rfind(L' ',end); if (space!=std::wstring::npos && space>start) end=space; }
            result.push_back(text.substr(start,end-start)); start=end;
            while (start<text.size() && text[start]==L' ') ++start;
        }
        return result;
    };
    std::vector<std::wstring> lines;
    for (const auto &line:AdventureLife::Lines(s)) { const auto rows=wrap(line); lines.insert(lines.end(),rows.begin(),rows.end()); }
    const float header=std::max(66.0f,76*scale),footer=std::max(86.0f,90*scale);
    const size_t visible=static_cast<size_t>(std::max(1.0f,(height-header-footer)/step));
    const size_t start=std::min(static_cast<size_t>(s.adventureScroll),lines.size()>visible ? lines.size()-visible : size_t{0});
    for (size_t i=0;i<visible && start+i<lines.size();++i)
        label(cy+height*.5f-header-i*step,lines[start+i],font);
    const auto message=s.messageTime>0 ? wrap(s.message) : std::vector<std::wstring>{};
    for (size_t i=0;i<std::min(size_t{2},message.size());++i)
        label(cy-height*.5f+std::max(55.0f,62*scale)-i*step,message[i],font,.74f,1,.85f);
    label(cy-height*.5f+18,L"N/ESC 닫기 · ← / → 페이지 · 휠 스크롤 · K/L 저장/복원 · F8 소리",std::max(.6f,.67f*scale));
}

void DrawStoryDecision()
{
    if (g_GameState.inventoryOpen || BossIntro::Active(g_GameState)) return;
    const auto *step=StorySystem::Current(g_GameState);
    const bool choice=step && (step->action==GameContent::StoryAction::RouteChoice ||
        step->action==GameContent::StoryAction::FinalChoice);
    const float dx=step ? step->position.x-g_GameState.player.x : 0;
    const float dz=step ? step->position.z-g_GameState.player.z : 0;
    if (choice && dx*dx+dz*dz>=step->radius*step->radius) return;
    if (!choice && g_GameState.endingTime<=0) return;
    const float scale=GameUiScale(g_GameState.width,g_GameState.height);
    const float cx=g_GameState.width*.5f, cy=g_GameState.height*.5f;
    g_Renderer->DrawSolidRect(0,0,620*scale,190*scale,0,.025f,.05f,.065f,.96f);
    const auto label=[&](float y,const wchar_t *text,float size) {
        g_Renderer->DrawLabel(cx,cy+y*scale,text,1,.88f,.64f,size*scale,1,true);
    };
    if (choice)
    {
        label(54,step->objective.c_str(),.8f);
        const bool route=step->action==GameContent::StoryAction::RouteChoice;
        label(8,route ? L"1  위협 사냥: 주민 보호, 짐승 희생" : L"1  장치 복구: 기후 안정, 지속적인 관리",.65f);
        label(-34,route ? L"2  이동로 개방: 주민과 짐승 대피" : L"2  장치 정지: 자연 회복, 당분간 기후 불안",.65f);
        return;
    }
    label(60,g_GameState.endingChoice==1 ? L"장치 복구 · 균형의 계승" : L"장치 정지 · 자연의 귀환",1);
    label(15,g_GameState.migrationChoice==2 ? L"이동로를 열어 주민과 짐승을 대피시켰습니다." : L"마을을 지켰습니다. 사냥의 희생을 기억합니다.",.65f);
    const auto rescued=L"구조 완료: "+std::to_wstring(g_GameState.rescuedSurvivors)+L"명 · 별빛 골짜기 개방";
    label(-24,rescued.c_str(),.65f);
    label(-65,L"장로에게 변종 사냥 받기 · C / R 장비 강화 · K 저장",.55f);
}

void DrawBossIntro()
{
    if (!BossIntro::Active(g_GameState)) return;
    const float width = static_cast<float>(g_GameState.width), height = static_cast<float>(g_GameState.height);
    const float scale = GameUiScale(g_GameState.width, g_GameState.height);
    const float time = g_GameState.bossIntroTime, fade = BossIntro::Fade(g_GameState);
    const float bar = height * .11f * fade;
    g_Renderer->DrawSolidRect(0, height * .5f - bar * .5f, width, bar, 0, .006f, .008f, .012f, .98f);
    g_Renderer->DrawSolidRect(0, -height * .5f + bar * .5f, width, bar, 0, .006f, .008f, .012f, .98f);
    const bool defeated = g_GameState.bossDefeatIntro;
    const float titleStart = defeated ? GameConstants::Chatacabra::DefeatTitleStart : GameConstants::Chatacabra::IntroTitleStart;
    const float titleEnd = defeated ? GameConstants::Chatacabra::DefeatTitleEnd : GameConstants::Chatacabra::IntroTitleEnd;
    const float title = BossIntro::Smooth((time - titleStart) / .7f) * BossIntro::Smooth((titleEnd - time) / .8f);
    if (title > 0)
    {
        const float y = height * .23f;
        g_Renderer->DrawSolidRect(0, y - height * .5f + 35 * scale, width, 140 * scale, 0, .02f, .025f, .03f, .55f * title);
        if (defeated)
        {
            const float burst = BossIntro::Smooth((time - titleStart) / 1.2f);
            // UI-space rays and orbiting glints remain sharp at every window size.
            for (int index = 0; index < 16; ++index)
            {
                const float angle = index * 6.2831853f / 16 + .12f * burst;
                const float distance = (85 + 95 * burst) * scale;
                const float x = std::cos(angle) * distance;
                const float z = y - height * .5f + std::sin(angle) * distance * .38f;
                g_Renderer->DrawSolidRect(x, z, (26 + 70 * burst) * scale, 2 * scale, angle,
                    1, .77f, .3f, .35f * title * (1 - .5f * burst));
                const float glint = (.5f + .5f * std::sin(time * 5 + index * 2.4f)) * title;
                g_Renderer->DrawSolidRect(x * 1.6f, z, (3 + 3 * glint) * scale,
                    (3 + 3 * glint) * scale, .785398f, 1, .9f, .55f, glint);
            }
            g_Renderer->DrawSolidRect(0, y - height * .5f, width, 3 * scale, 0,
                1, .86f, .46f, .3f * title * (1 - burst));
        }
        g_Renderer->DrawLabel(width * .5f, y + 76 * scale, defeated ? L"차타카브라 토벌 성공" : L"깨어난 유적의 수호자", .84f, .76f, .55f, .75f * scale, title, true);
        const float size = (2.05f + .2f * title) * scale;
        g_Renderer->DrawLabel(width * .5f + 2 * scale, y - 2 * scale, defeated ? L"퀘스트 완료" : L"차타카브라", .03f, .02f, .01f, size, title, true);
        g_Renderer->DrawLabel(width * .5f, y, defeated ? L"퀘스트 완료" : L"차타카브라", 1, .84f, .48f, size, title, true);
        g_Renderer->DrawSolidRect(0, y - height * .5f - 12 * scale, 360 * scale * title, 2 * scale, 0, .95f, .72f, .3f, title);
    }
    g_Renderer->DrawLabel(width - 210 * scale, 24 * scale,
        defeated ? L"공백 / ESC  건너뛰기" : L"ESC  건너뛰기", .8f, .82f, .78f, .6f * scale, fade);
}

void RenderScene()
{
    static std::uint64_t fpsStartTime = ElapsedMilliseconds();
    static int frameCount = 0;

    g_WorldRenderer->BeginFrame(g_GameState.time);
    g_WorldRenderer->RenderWorld(g_GameState);
    g_WorldRenderer->EndFrame(g_GameState.time);
    DrawWeather();

    GameUiState uiState;
    uiState.windowWidth = g_GameState.width;
    uiState.windowHeight = g_GameState.height;
    uiState.level = g_GameState.level;
    uiState.attackPower = g_GameState.attackPower;
    uiState.experience = g_GameState.experience;
    uiState.experienceToNextLevel = g_GameState.experienceToNextLevel;
    uiState.potions = g_GameState.inventory.Count(ItemId::Potion);
    uiState.herbs = g_GameState.inventory.Count(ItemId::Herb);
    uiState.trophies = g_GameState.inventory.Count(ItemId::BoarTusk);
    uiState.hides = g_GameState.inventory.Count(ItemId::BoarHide);
    uiState.itemCounts = g_GameState.inventory.stacks;
    uiState.inventoryOpen = g_GameState.inventoryOpen;
    uiState.inventoryPage = g_GameState.inventoryPage;
    uiState.hunterBladeCrafted = g_GameState.hunterBladeCrafted;
    uiState.weaponTier = g_GameState.weaponTier;
    uiState.armorTier = g_GameState.armorTier;
    uiState.equippedWeapon=g_GameState.equippedWeapon; uiState.equippedArmor=g_GameState.equippedArmor;
    uiState.weaponStyle=g_GameState.weaponStyle;
    uiState.inventorySelection=g_GameState.inventorySelection; uiState.inventorySort=g_GameState.inventorySort;
    uiState.storedCounts=g_GameState.storage.stacks;
    uiState.hunterArmorCrafted = g_GameState.hunterArmorCrafted;
    uiState.armorRecipeUnlocked = g_GameState.armorRecipeUnlocked;
    uiState.defense = g_GameState.defense;
    uiState.locationName = StorySystem::RegionName(g_GameState.player);
    uiState.nearWorkbench = CraftingSystem::IsAtWorkbench(g_GameState);
    uiState.huntReported = g_GameState.quest == QuestStage::Complete;
    uiState.health = g_GameState.health;
    uiState.maxHealth = g_GameState.maxHealth;
    uiState.messageTime = g_GameState.messageTime;
    uiState.attackTime = g_GameState.attack;
    uiState.skillCooldown = CombatSkills::Cooldown(g_GameState);
    uiState.dodgeTime = g_GameState.dodge;
    uiState.dodgeCooldown = g_GameState.dodgeCooldown;
    uiState.player = g_GameState.player;
    uiState.elder = g_GameState.world.elder;
    uiState.monster = g_GameState.monster.position;
    uiState.lake = g_GameState.world.lake;
    uiState.lakeRadius = g_GameState.world.lakeRadius;
    uiState.monsterVisible = g_GameState.quest == QuestStage::Hunt || g_GameState.quest == QuestStage::Trophy ||
        StorySystem::IsHunting(g_GameState) || StorySystem::HasDrop(g_GameState);
    uiState.hasObjectiveTarget = true;
    switch (g_GameState.quest)
    {
    case QuestStage::Tracks: uiState.objectiveTarget = g_GameState.world.tracks; break;
    case QuestStage::Herb: uiState.objectiveTarget = g_GameState.world.herb; break;
    case QuestStage::Hunt:
    case QuestStage::Trophy: uiState.objectiveTarget = g_GameState.monster.position; break;
    default: uiState.objectiveTarget = g_GameState.world.elder; break;
    }
    uiState.objective = QuestSystem::GetObjective(g_GameState.quest);
    if (g_GameState.quest == QuestStage::Complete && g_GameState.hunterBladeCrafted)
        uiState.objective = GameContent::Get().quest.repeatObjective;
    if (StorySystem::Current(g_GameState) || StorySystem::CanStart(g_GameState) ||
        (g_GameState.storyFinished && g_GameState.quest == QuestStage::Complete))
    {
        uiState.objective = StorySystem::Objective(g_GameState);
        uiState.objectiveTarget = StorySystem::Target(g_GameState);
    }
    if (const wchar_t *hint = g_GameManager.GetHint())
        uiState.hint = hint;
    uiState.message = g_GameState.message;
    for (const auto &entry:g_GameState.regions)
    {
        const auto &r=entry.second;
        if (g_GameState.player.x<r.minX || g_GameState.player.x>r.maxX || g_GameState.player.z<r.minZ || g_GameState.player.z>r.maxZ) continue;
        const auto progress=g_GameState.regionProgress.find(entry.first);
        const auto *goal=progress==g_GameState.regionProgress.end() ? nullptr : RegionSystem::Goal(r,progress->second);
        if (goal) { uiState.objective=r.name+L" · "+goal->objective; uiState.objectiveTarget=RegionSystem::Target(r,*goal); }
        else for (const auto &site:r.sites) if (site.kind==0) { uiState.objective=L"고원 마을지기 유나에게 E 대화"; uiState.objectiveTarget=site.position; }
    }
    if (RepeatRescueSystem::Active(g_GameState))
    {
        const auto *rescue=RepeatRescueSystem::Find(g_GameState);
        uiState.objective=L"반복 구조 의뢰 · "+std::wstring(RepeatRescueSystem::Hint(g_GameState));
        uiState.objectiveTarget=rescue->health==1 ? rescue->position : g_GameState.world.elder;
        uiState.hasObjectiveTarget=true;
    }
    if (!RepeatRescueSystem::Active(g_GameState))
        AdventureLife::Target(g_GameState,uiState.objectiveTarget,uiState.objective);
    if (NaturalDisasters::Target(g_GameState,uiState.objectiveTarget,uiState.objective))
        uiState.hasObjectiveTarget=true;
    if (!BossIntro::Active(g_GameState) && g_GameState.prologueTime<0) DrawGameUi(*g_Renderer, uiState);
    if (!BossIntro::Active(g_GameState) && g_GameState.combo > 1 && g_GameState.comboTime > 0)
    {
        const float strength=GameConstants::Combo::Strength(g_GameState.combo);
        const std::wstring comboText = std::to_wstring(g_GameState.combo) + L" COMBO  +"+
            std::to_wstring(g_GameState.comboDamageBonus);
        const float pop = std::max(0.0f, 1.0f - (GameConstants::Combo::Window - g_GameState.comboTime) / GameConstants::Combo::PopDuration);
        const float scale = GameUiScale(g_GameState.width, g_GameState.height) * GameConstants::Combo::TextScale *
            (1+.35f*strength)*(1+(GameConstants::Combo::PopStrength+.15f*strength)*pop);
        const float alpha = std::min(1.0f, g_GameState.comboTime / GameConstants::Combo::FadeDuration);
        const float x = g_GameState.width * .5f, y = g_GameState.height * GameConstants::Combo::ScreenY + pop * GameConstants::Combo::PopRise;
        for (int trail = 1+static_cast<int>(strength*(GameConstants::Combo::TrailCount-1)); trail > 0; --trail)
            g_Renderer->DrawLabel(x - trail * GameConstants::Combo::TrailX * pop, y - trail * GameConstants::Combo::TrailY * pop, comboText.c_str(),
                1, .3f, .08f, scale, alpha * pop * GameConstants::Combo::TrailAlpha, true);
        for (int side : {-1, 1})
            g_Renderer->DrawLabel(x + side * GameConstants::Combo::OutlineOffset, y - GameConstants::Combo::OutlineOffset, comboText.c_str(), .15f, .04f, .02f, scale, alpha, true);
        g_Renderer->DrawLabel(x, y, comboText.c_str(), 1, .85f-.45f*strength, .35f-.25f*strength, scale, alpha, true);
    }
    if (!BossIntro::Active(g_GameState) && g_GameState.prologueTime<0) DrawChapterIntro();
    DrawBossIntro();
    if (g_GameState.prologueTime<0) DrawStoryDecision();
    if (!BossIntro::Active(g_GameState))
    {
        DrawJournal();
        if (g_GameState.prologueTime<0) DrawAdventureBook();
    }
    if (g_CapturePath && ++g_CaptureFrames == 5)
    {
        wchar_t filename[MAX_PATH];
        const bool pathValid = MultiByteToWideChar(CP_UTF8, 0, g_CapturePath, -1, filename, MAX_PATH) != 0;
        std::cout << (pathValid && g_Renderer->SaveScreenshot(filename) ? "GSE_CAPTURE_OK\n" : "GSE_CAPTURE_FAILED\n");
        glfwSetWindowShouldClose(g_Window, GLFW_TRUE);
        return;
    }
    glfwSwapBuffers(g_Window);

    ++frameCount;
    const auto now = ElapsedMilliseconds();
    const auto elapsed = now>=fpsStartTime ? now-fpsStartTime : 0;
    if (elapsed >= 1000)
    {
        wchar_t title[80];
        std::swprintf(title, 80, L"그린웨이크 | 초당 프레임: %.1f", frameCount * 1000.0 / elapsed);
        char utf8Title[256];
        if (WideCharToMultiByte(CP_UTF8, 0, title, -1, utf8Title, sizeof(utf8Title), nullptr, nullptr))
            glfwSetWindowTitle(g_Window, utf8Title);
        frameCount = 0;
        fpsStartTime = now;
    }
}

void UpdateFrame()
{
    // Restore held movement keys after focus changes or missed key events.
    const bool focused = glfwGetWindowAttrib(g_Window, GLFW_FOCUSED) == GLFW_TRUE;
    const auto down = [focused](int key) { return focused && (GetAsyncKeyState(key) & 0x8000) != 0; };
    g_GameState.keys['w'] = down('W') || down(VK_UP);
    g_GameState.keys['s'] = down('S') || down(VK_DOWN);
    g_GameState.keys['a'] = down('A') || down(VK_LEFT);
    g_GameState.keys['d'] = down('D') || down(VK_RIGHT);
    g_GameState.sprint = down(VK_SHIFT);
    const auto now = ElapsedMilliseconds();
    const float deltaTime = now>=g_GameState.lastTime ? static_cast<float>((now-g_GameState.lastTime)/1000.0) : 0;
    g_GameState.lastTime = now;
    const float previousTime = g_GameState.time;
    g_GameManager.UpdateElapsed(deltaTime);
    g_GameManager.UpdateSceneGraph(g_SceneRoot, g_GameState.time - previousTime);
    g_Audio.Update(g_GameState,deltaTime,focused);
    g_GameState.audioReady=g_Audio.Ready(); g_GameState.audioMuted=g_Audio.Muted();
    g_GameState.audioEvents=g_Audio.Events();
    g_GameState.audioFramesPlayed=g_Audio.FramesPlayed();
    WorldMonitor::Publish(g_GameState);
}

void ResizeWindow(GLFWwindow *, int width, int height)
{
    g_GameState.width = std::max(640, width);
    g_GameState.height = std::max(360, height);
    if (g_Renderer)
        g_Renderer->Resize(g_GameState.width, g_GameState.height);
}

void KeyInput(GLFWwindow *, int key, int, int action, int modifiers)
{
    if (g_GameState.adventureOpen && (key==GLFW_KEY_LEFT || key==GLFW_KEY_RIGHT ||
        key==GLFW_KEY_KP_4 || key==GLFW_KEY_KP_6))
    {
        if (action==GLFW_PRESS)
            g_GameManager.HandleCommand(key==GLFW_KEY_LEFT || key==GLFW_KEY_KP_4 ? GameCommand::SelectPrevious : GameCommand::SelectNext);
        return;
    }
    if (key==GLFW_KEY_F8)
    {
        if (action==GLFW_PRESS)
        {
            g_Audio.SetMuted(!g_Audio.Muted());
            g_GameState.message=g_Audio.Muted() ? L"소리 끔 · F8 켜기" : L"소리 켬 · F8 끄기";
            g_GameState.messageTime=4;
        }
        return;
    }
    // GameInput accepts ASCII; GLFW Escape is outside that range.
    if (key == GLFW_KEY_ESCAPE)
        key = 27;
    else if (key < GLFW_KEY_SPACE || key > GLFW_KEY_GRAVE_ACCENT)
        return;
    if (action == GLFW_RELEASE)
    {
        GameInput::OnKeyUp(g_GameState, static_cast<unsigned char>(key));
        return;
    }
    const GameCommand command = GameInput::OnKeyDown(g_GameState, static_cast<unsigned char>(key),
                                                    (modifiers & GLFW_MOD_SHIFT) != 0);
    if (command == GameCommand::Quit)
        glfwSetWindowShouldClose(g_Window, GLFW_TRUE);
    else
        g_GameManager.HandleCommand(command);
}

void FocusChanged(GLFWwindow *, int focused)
{
    if (!focused)
    {
        std::fill(std::begin(g_GameState.keys), std::end(g_GameState.keys), false);
        g_GameState.sprint = false;
    }
}

void MouseInput(GLFWwindow *window, int button, int action, int)
{
    double cursorX, cursorY;
    int width, height;
    glfwGetCursorPos(window, &cursorX, &cursorY);
    glfwGetWindowSize(window, &width, &height);
    if (width <= 0 || height <= 0)
        return;
    const int x = static_cast<int>(cursorX * g_GameState.width / width);
    const int y = static_cast<int>(cursorY * g_GameState.height / height);
    if (button == GLFW_MOUSE_BUTTON_LEFT && action == GLFW_PRESS)
    {
        const GameCommand command = HitTestGameUi(x, y, g_GameState.width, g_GameState.height, g_GameState.inventoryOpen);
        if (command != GameCommand::None)
        {
            g_GameManager.HandleCommand(command);
            return;
        }
        if (g_GameState.inventoryOpen || GameUiPanelContains(x, y, g_GameState.width, g_GameState.height))
            return;
    }
    g_GameManager.HandleCommand(GameInput::OnMouseButton(button == GLFW_MOUSE_BUTTON_LEFT, action == GLFW_PRESS));
}
void ScrollInput(GLFWwindow *window, double, double verticalOffset)
{
    if (glfwGetWindowAttrib(window, GLFW_FOCUSED) == GLFW_TRUE)
        GameInput::OnScroll(g_GameState, verticalOffset);
}
} // namespace

int main(int argc, char **argv)
{
    std::filesystem::path launchDirectory;
    try
    {
        launchDirectory = std::filesystem::current_path();
        wchar_t executable[32768];
        const DWORD length = GetModuleFileNameW(nullptr, executable, static_cast<DWORD>(std::size(executable)));
        if (length == 0 || length >= std::size(executable))
            throw std::runtime_error("Cannot locate executable directory.");
        std::filesystem::current_path(std::filesystem::path(executable).parent_path());
        g_GameState = CreateInitialGameState();
    }
    catch (const std::exception &error)
    {
        std::cerr << "게임 데이터 로드 실패: " << error.what() << '\n';
        return 1;
    }
    bool debugEntrySelected = false;
    for (int index = 1; index < argc; ++index)
    {
        const std::string option = argv[index];
        if (option != "--capture" && option != "--debug-chapter" && option != "--debug-step")
        {
            std::cerr << "Unknown option: " << option << '\n';
            return 1;
        }
        if (index + 1 >= argc)
        {
            std::cerr << "Missing value for " << option << '\n';
            return 1;
        }
        const std::string value = argv[++index];
        if (option == "--capture")
        {
            g_CaptureFilename = (launchDirectory / std::filesystem::u8path(value)).u8string();
            g_CapturePath = g_CaptureFilename.c_str();
        }
        else
        {
            if (debugEntrySelected)
            {
                std::cerr << "Choose only one debug chapter or step.\n";
                return 1;
            }
            const bool entered = option == "--debug-chapter"
                ? StorySystem::DebugEnterChapter(g_GameState, value)
                : StorySystem::DebugEnterStep(g_GameState, value);
            if (!entered)
            {
                std::cerr << "Cannot enter " << option << ' ' << value << '\n';
                return 1;
            }
            debugEntrySelected = true;
        }
    }
    if (!debugEntrySelected && !g_CapturePath)
    { PrologueSystem::Start(g_GameState); }
    glfwSetErrorCallback([](int code, const char *message) {
        std::cerr << "GLFW " << code << ": " << message << '\n';
    });
    if (!InitializeGlfwWindow(g_CapturePath == nullptr))
        return 1;
    g_Window = glfwCreateWindow(WindowWidth, WindowHeight, "그린웨이크 - 모험의 시작", nullptr, nullptr);
    if (!g_Window)
    {
        glfwTerminate();
        return 1;
    }
    glfwMakeContextCurrent(g_Window);
    // Preserve the previous path's driver-controlled swap interval.
    if (glewInit() != GLEW_OK || !glewIsSupported("GL_VERSION_3_3"))
    {
        std::cerr << "OpenGL 3.3 initialization failed.\n";
        glfwDestroyWindow(g_Window);
        glfwTerminate();
        return 1;
    }

    int result = 0;
    try
    {
        int width, height;
        glfwGetFramebufferSize(g_Window, &width, &height);
        ResizeWindow(g_Window, width, height);
        auto renderer = std::make_unique<Renderer>(g_GameState.width, g_GameState.height);
        if (!renderer->IsInitialized())
            throw std::runtime_error("Renderer initialization failed.");
        g_Renderer = renderer.get();
        auto world = std::make_unique<WorldRenderer>(*g_Renderer);
        g_WorldRenderer = world.get();
        if (!g_Audio.Start()) std::cerr << "Audio output unavailable; game continues silently.\n";
        g_GameState.lastTime = ElapsedMilliseconds();
        glfwSetFramebufferSizeCallback(g_Window, ResizeWindow);
        glfwSetKeyCallback(g_Window, KeyInput);
        glfwSetWindowFocusCallback(g_Window, FocusChanged);
        glfwSetMouseButtonCallback(g_Window, MouseInput);
        glfwSetScrollCallback(g_Window, ScrollInput);
        while (!glfwWindowShouldClose(g_Window))
        {
            glfwPollEvents();
            if (glfwWindowShouldClose(g_Window))
                break;
            glfwGetFramebufferSize(g_Window, &width, &height);
            if (width <= 0 || height <= 0)
            {
                glfwWaitEvents();
                continue;
            }
            UpdateFrame();
            RenderScene();
        }
        // Local owners release GPU resources before destroying the current context.
    }
    catch (const std::exception &error)
    {
        std::cerr << error.what() << '\n';
        result = 1;
    }
    g_WorldRenderer = nullptr;
    g_Audio.Stop();
    g_Renderer = nullptr;
    glfwDestroyWindow(g_Window);
    g_Window = nullptr;
    glfwTerminate();
    return result;
}
