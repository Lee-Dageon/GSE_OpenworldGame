#include "stdafx.h"
#include "GameConstants.h"
#include "GameUI.h"
#include "Renderer.h"
#include "InventoryActions.h"

#include <cassert>
#include <chrono>
#include <cmath>
#include <cwchar>
#include <vector>

static void DrawInventoryPanel(Renderer &renderer, const GameUiState &state);

void DrawGameUi(Renderer &renderer, const GameUiState &state)
{
    const float s = GameUiScale(state.windowWidth, state.windowHeight);
    const float left = -state.windowWidth * .5f, top = state.windowHeight * .5f;
    const auto rect = [&](float x, float y, float w, float h, float r, float g, float b, float a) {
        renderer.DrawSolidRect(left + x + w * .5f, top - y - h * .5f, w, h, 0, r, g, b, a);
    };
    const auto effect = [&](float x, float y, float radius, float r, float g, float b, float a, int type) {
        renderer.DrawEffectRect(left + x, top - y, radius * 2, radius * 2, 0, r, g, b, a, type);
    };
    const auto label = [&](float x, float y, const wchar_t *text, float size, float r, float g, float b) {
        // The cached font is 18 px. Do not shrink it below readable size on small windows.
        const float textScale = std::max(1.0f, size * 2.0f * s);
        const float baseline = state.windowHeight - y - 32 * textScale;
        for (const Vec2 offset : {Vec2{-1,0}, Vec2{1,0}, Vec2{0,-1}, Vec2{0,1}})
            renderer.DrawLabel(x + offset.x, baseline + offset.z, text, 0, 0, 0, textScale);
        renderer.DrawLabel(x, baseline, text, r, g, b, textScale);
    };
    const auto panel = [&](float x, float y, float w, float h, float alpha) {
        rect(x, y, w, h, .48f, .36f, .16f, alpha);
        rect(x + s, y + s, w - 2*s, h - 2*s, .025f, .030f, .032f, alpha);
        rect(x + 7*s, y + 2*s, w - 14*s, s, .78f, .64f, .33f, .72f);
    };
    const auto wrap = [](const std::wstring &text, size_t limit) {
        std::vector<std::wstring> result;
        for (size_t start = 0; start < text.size();)
        {
            size_t end = std::min(start + limit, text.size());
            const size_t newline = text.find(L'\n', start);
            if (newline < end) end = newline;
            else if (end < text.size())
            {
                const size_t space = text.rfind(L' ', end);
                if (space != std::wstring::npos && space > start) end = space;
            }
            result.push_back(text.substr(start, end-start));
            start = end;
            while (start < text.size() && (text[start] == L' ' || text[start] == L'\n')) ++start;
        }
        return result;
    };
    const float hp = std::max(0.0f, std::min(1.0f, state.health / std::max(1.0f, state.maxHealth)));
    const float xp = std::max(0.0f, std::min(1.0f, state.experience / static_cast<float>(std::max(1, state.experienceToNextLevel))));

    // Compact status sits directly over the world instead of a large opaque window.
    effect(34*s, 42*s, 19*s, .68f, .52f, .25f, .85f, 7);
    effect(34*s, 42*s, 16*s, .035f, .055f, .045f, .85f, 7);
    wchar_t text[100];
    std::swprintf(text, 100, L"%d", state.level);
    label(28*s, 31*s, text, .60f, 1, .86f, .51f);
    rect(62*s, 27*s, 164*s, 9*s, .09f, .025f, .02f, .80f);
    rect(64*s, 29*s, 160*s*hp, 5*s, .76f, .10f, .055f, .95f);
    std::swprintf(text, 100, L"체력 %.0f / %.0f   공격력 %d", state.health, state.maxHealth, state.attackPower);
    label(63*s, 39*s, text, .42f, .91f, .88f, .76f);
    const float questWidth = std::min(340*s, state.windowWidth - 660*s);
    const float questX = (state.windowWidth - questWidth)*.5f;
    const float questLine = std::max(28.0f, 28*s);
    const size_t questLimit = static_cast<size_t>(std::max(6.0f, (questWidth-20*s)/(18*std::max(1.0f,1.04f*s))));
    const auto objective = wrap(state.objective, questLimit);
    panel(questX, 16*s, questWidth, 12*s + objective.size()*questLine, .80f);

    for (size_t i=0; i<objective.size(); ++i)
        label(questX+10*s, 20*s+i*questLine, objective[i].c_str(), .52f, 1, .97f, .87f);

    // Rotate world coordinates to match the quarter-view camera; UI y grows downward.
    const float mx = state.windowWidth - 93*s, my = 94*s, mr = 65*s;
    effect(mx, my, mr+2*s, .57f, .44f, .23f, 1, 7);
    const float mapScale = mr / 35.0f;
    const auto mapOffset = [&](Vec2 position) {
        const float x = position.x - state.player.x, z = position.z - state.player.z;
        return Vec2{(x-z)*.70710678f*mapScale, -(x+z)*.70710678f*mapScale};
    };
    const Vec2 lake = mapOffset(state.lake);
    // The shader uses upward-positive local coordinates, unlike the UI.
    effect(mx, my, mr, lake.x/mr, -lake.z/mr, state.lakeRadius/35.0f, 1, 8);
    const auto marker = [&](Vec2 position, float size, float r, float g, float b, bool clampToEdge) {
        const Vec2 offset = mapOffset(position);
        float dx = offset.x, dy = offset.z;
        const float limit = mr-size-3*s, distance = std::sqrt(dx*dx+dy*dy);
        if (distance >= limit && clampToEdge && distance > 0)
        {
            dx *= limit/distance; dy *= limit/distance;
        }
        if (clampToEdge || distance < limit)
        {
            effect(mx+dx, my+dy, size+s, .03f, .035f, .025f, 1, 7);
            effect(mx+dx, my+dy, size, r, g, b, 1, 7);
        }
    };
    marker(state.elder, 4*s, 1, .78f, .24f, false);
    if (state.monsterVisible) marker(state.monster, 6*s, .92f, .14f, .045f, false);
    if (state.hasObjectiveTarget) marker(state.objectiveTarget, 5*s, .90f, .74f, .27f, true);
    effect(mx, my, 5*s, .41f, .84f, 1, 1, 7);
    label(mx-(mr+16*s)*.70710678f-5*s, my-(mr+16*s)*.70710678f-12*s,
          L"북", .57f, .93f, .88f, .66f);
    label(mx-45*s, my+mr+7*s, state.locationName.c_str(), .56f, .88f, .87f, .76f);
    if (state.hasObjectiveTarget)
    {
        const float dx=state.objectiveTarget.x-state.player.x, dz=state.objectiveTarget.z-state.player.z;
        std::swprintf(text,100,L"목표 거리 %.0f",std::sqrt(dx*dx+dz*dz));
        label(mx-45*s,my+mr+23*s,text,.48f,1,.84f,.5f);
    }

    // Existing gameplay commands, with the same circles used by HitTestGameUi.
    const auto controls = GameUiControls(state.windowWidth, state.windowHeight);
    const wchar_t *keys[] = {L"좌클릭", L"공백", L"Q", L"E"};
    wchar_t dodgeLabel[24];
    std::swprintf(dodgeLabel,24,L"%.1f초",state.dodgeCooldown);
    const wchar_t *names[] = {L"공격", state.dodgeCooldown>0 ? dodgeLabel : L"구르기", L"물약", L"상호작용"};
    for (size_t i=0; i<controls.size(); ++i)
    {
        const GameUiControl &control = controls[i];
        const bool enabled = i==1 ? state.dodgeCooldown<=0 : (i==2 ? state.potions>0 && hp<1 : (i==3 ? !state.hint.empty() : true));
        effect(control.x, control.y+3*s, control.radius+2*s, .015f, .017f, .02f, .7f, 7);
        effect(control.x, control.y, control.radius, enabled ? .77f : .30f, enabled ? .59f : .29f, enabled ? .28f : .26f, .98f, 7);
        effect(control.x, control.y, control.radius-3*s, .065f, .075f, .082f, .78f, 7);
        effect(control.x, control.y-control.radius*.25f, control.radius*.45f, i==2 ? .90f : 1.0f, i==2 ? .15f : .78f, i==2 ? .08f : .35f,
               enabled ? 1.0f : .4f, 10+static_cast<int>(i));
        const float progress = i==0 ? state.attackTime/.32f : (i==1 ? state.dodgeCooldown/GameConstants::Player::DodgeCooldown : 0);
        if (progress>0) effect(control.x, control.y, control.radius-3*s, std::min(1.0f, progress), 0, 0, .72f, 9);
        const float keyScale=std::max(1.0f,.84f*s);
        label(control.x-std::wcslen(keys[i])*(i<2 ? 9.0f : 5.2f)*keyScale, control.y+control.radius*.30f,
              keys[i], .42f, 1, .96f, .81f);
        if (s >= .75f)
            label(control.x-std::wcslen(names[i])*9.0f*std::max(1.0f,.86f*s), control.y-control.radius-27*s,
                  names[i], .43f, .96f, .91f, .77f);
    }
    std::swprintf(text, 100, L"%d", state.potions);
    label(controls[2].x+16*s, controls[2].y-27*s, text, .50f, 1, .93f, .72f);


    std::swprintf(text, 100, L"약초 %d    전리품 %d    물약 %d", state.herbs, state.trophies, state.potions);
    label(30*s, state.windowHeight-76*s, text, .53f, .88f, .84f, .69f);
    std::swprintf(text,100,L"U 무기 기술 · %ls · 대기 %.1f초",
        state.weaponStyle==2 ? L"집중 사격" : state.weaponStyle==1 ? L"관통 찌르기" : L"강격",state.skillCooldown);
    label(30*s,state.windowHeight-106*s,text,.43f,.88f,.78f,.52f);
    label(25*s, state.windowHeight-35*s, L"WASD 이동   시프트 달리기   H 말 호출/하차   V 야영지 이동", .44f, .70f, .73f, .66f);
    rect(0, state.windowHeight-6*s, static_cast<float>(state.windowWidth), 6*s, .035f, .03f, .025f, .9f);
    rect(0, state.windowHeight-5*s, state.windowWidth*xp, 3*s, .75f, .56f, .20f, 1);
    std::swprintf(text, 100, L"경험치 %d / %d", state.experience, state.experienceToNextLevel);
    label(state.windowWidth*.5f-55*s, state.windowHeight-26*s, text, .42f, .80f, .74f, .57f);

    const float toastWidth=std::min(600*s, state.windowWidth-620*s);
    const float toastX=(state.windowWidth-toastWidth)*.5f;
    const float toastLine=std::max(28.0f,28*s);
    const size_t toastLimit=static_cast<size_t>(std::max(6.0f,(toastWidth-20*s)/(18*std::max(1.0f,1.14f*s))));
    std::wstring prompt=state.hint.substr(0,state.hint.find(L" · "));
    if (prompt.size()>toastLimit) prompt=prompt.substr(0,toastLimit-1)+L"…";
    const bool timedCaption=state.messageTime>0 && !state.message.empty();
    const std::wstring caption=timedCaption ? state.message :
        (prompt!=state.hint ? state.hint : L"");
    const auto lines=wrap(caption,toastLimit);
    const size_t pageCount=(lines.size()+1)/2;
    static std::wstring previousCaption;
    static bool previousTimedCaption=false;
    static float previousMessageTime=0,captionDuration=0;
    static auto captionStarted=std::chrono::steady_clock::now();
    if (caption!=previousCaption || timedCaption!=previousTimedCaption ||
        (timedCaption && state.messageTime>previousMessageTime))
    {
        previousCaption=caption;
        previousTimedCaption=timedCaption;
        captionDuration=state.messageTime;
        captionStarted=std::chrono::steady_clock::now();
    }
    previousMessageTime=state.messageTime;
    size_t firstLine=0;
    if (pageCount>1)
    {
        // Game messages follow their existing lifetime; persistent hints cycle every four seconds.
        const double elapsed=timedCaption ? std::max(0.0f,captionDuration-state.messageTime) :
            std::chrono::duration<double>(std::chrono::steady_clock::now()-captionStarted).count();
        const double pageDuration=timedCaption ? std::max(.01,static_cast<double>(captionDuration)/pageCount) : 4.0;
        const size_t page=timedCaption ? std::min(pageCount-1,static_cast<size_t>(elapsed/pageDuration)) :
            static_cast<size_t>(std::fmod(elapsed/pageDuration,static_cast<double>(pageCount)));
        firstLine=page*2;
        assert(firstLine<lines.size());
    }
    const size_t visibleLines=std::min(size_t{2},lines.size()-firstLine);
    const float captionHeight=lines.empty() ? 0 : 14*s+visibleLines*toastLine;
    const float captionY=state.windowHeight-std::max(38.0f,38*s)-captionHeight;
    if (!prompt.empty())
    {
        const float promptWidth=std::min(toastWidth,20*s+prompt.size()*18*std::max(1.0f,1.14f*s));
        const float promptX=(state.windowWidth-promptWidth)*.5f;
        const float promptY=captionY-(lines.empty() ? 0 : 10*s)-(14*s+toastLine);
        rect(promptX,promptY,promptWidth,14*s+toastLine,.015f,.02f,.02f,.55f);
        label(promptX+10*s,promptY+5*s,prompt.c_str(),.57f,1,.97f,.88f);
    }
    if (!lines.empty())
    {
        rect(toastX,captionY,toastWidth,captionHeight,.015f,.02f,.02f,
             timedCaption ? std::min(.65f,state.messageTime) : .65f);
        for (size_t i=0;i<visibleLines;++i)
            label(toastX+10*s,captionY+5*s+i*toastLine,lines[firstLine+i].c_str(),.57f,1,1,1);
    }
    const auto entry = InventoryEntry(state.windowWidth, state.windowHeight);
    panel(entry.x, entry.y, entry.width, entry.height, .88f);
    label(entry.x+9*s, entry.y+2*s, L"I  가방 / 제작", .46f, 1, .88f, .60f);
    if (state.inventoryOpen)
        DrawInventoryPanel(renderer, state);
}

static void DrawInventoryPanel(Renderer &renderer, const GameUiState &state)
{
    const float s = GameUiScale(state.windowWidth, state.windowHeight);
    const auto panel = InventoryPanel(state.windowWidth, state.windowHeight);
    const auto rect = [&](float x, float y, float w, float h, float r, float g, float b, float a = 1.0f) {
        renderer.DrawSolidRect(panel.x+(x+w*.5f)*s-state.windowWidth*.5f,
            state.windowHeight*.5f-panel.y-(y+h*.5f)*s, w*s, h*s, 0, r,g,b,a);
    };
    const auto text = [&](float x, float y, const wchar_t *value, float size = .85f,
                          float r = .88f, float g = .90f, float b = .86f) {
        const float textScale = std::max(GameConstants::Ui::MinimumFontScale, size*s);
        renderer.DrawLabel(panel.x+x*s, state.windowHeight-panel.y-y*s-28*textScale,
            value, r,g,b, textScale);
    };
    const GLuint icons = renderer.UiTexture(L"./Assets/PixelArt/Items/inventory-icons-v1.png");
    const GLuint loot = renderer.UiTexture(L"./Assets/PixelArt/Items/boar-loot-v1.png");
    const auto icon = [&](float x, float y, float size, int item) {
        const bool material = item >= 4;
        const GLuint texture = material ? loot : icons;
        if (texture == 0) { text(x+8,y+8,L"◇",1.4f, .8f,.65f,.35f); return; }
        renderer.DrawSprite(texture, panel.x+(x+size*.5f)*s-state.windowWidth*.5f,
            state.windowHeight*.5f-panel.y-(y+size*.5f)*s, size*s,size*s,
            material ? item-4 : item%2, material ? 0 : item/2, 2, material ? 1 : 2,
            1,1,1,1,0,0,0,1,1,.5f);
    };
    renderer.DrawSolidRect(0,0,static_cast<float>(state.windowWidth),static_cast<float>(state.windowHeight),
        0, .005f,.008f,.012f,.78f);
    rect(0,0,GameConstants::Ui::InventoryWidth,GameConstants::Ui::InventoryHeight,.42f,.34f,.20f);
    rect(2,2,GameConstants::Ui::InventoryWidth-4,GameConstants::Ui::InventoryHeight-4,.035f,.05f,.065f);
    rect(2,2,GameConstants::Ui::InventoryWidth-4,54,.065f,.085f,.10f);
    text(24,12,L"가방",1.2f,1,.88f,.59f);
    text(110,20,L"O 정렬 · K 저장 · L 불러오기 · I/ESC 닫기",.53f,.57f,.65f,.67f);
    rect(24,70,712,66,.065f,.09f,.105f);
    text(38,78,state.weaponStyle==1 ? L"사냥 창" : state.weaponStyle==2 ? L"사냥 활" : state.equippedWeapon == 2 ? L"고대 결정 검" : state.equippedWeapon == 1 ? L"철 이빨 검" : state.equippedWeapon==0 ? L"이빨 검" : L"기본 검",.75f);
    text(190,78,state.equippedArmor == 2 ? L"고대 갑각 방어구" : state.equippedArmor == 1 ? L"철 보강 방어구" : state.equippedArmor==0 ? L"가죽 방어구" : L"기본 의상",.75f);
    text(38,109,L"장착 장비",.55f,.52f,.63f,.63f);
    wchar_t line[120];
    std::swprintf(line,120,L"피해 %d   방어 %d",std::max(GameConstants::Player::MinimumDamage,state.attackPower/GameConstants::Player::DamageDivisor),state.defense);
    text(490,88,line,.95f,1,.84f,.48f);
    text(24,148,L"보유 재료",.8f,1,.87f,.58f);
    text(318,148,L"야영지 제작",.8f,1,.87f,.58f);
    const int itemIcons[] = {0,1,5,4};
    const int basicCounts[] = {state.potions,state.herbs,state.hides,state.trophies};
    const int pageSize = GameConstants::Inventory::ItemsPerPage;
    const int pageCount = (static_cast<int>(ItemId::Count)+pageSize-1)/pageSize;
    const int page = std::max(0,std::min(pageCount-1,state.inventoryPage));
    const int first = page*pageSize;
    Inventory listing; listing.stacks=state.itemCounts;
    const auto order=InventoryActions::Order(listing,state.inventorySort);
    for (int slot=first;slot<std::min(first+pageSize,static_cast<int>(ItemId::Count));++slot)
    {
        const int item=order[slot];
        const auto id = static_cast<ItemId>(item);
        const int count = item < 4 ? basicCounts[item] : state.itemCounts[item];
        const int cell = slot-first;
        const float x=24+(cell%2)*136.0f, y=174+(cell/2)*54.0f;
        rect(x,y,124,48,slot==state.inventorySelection ? .8f : .14f,.40f,.23f);
        rect(x+1,y+1,122,46,.055f,.085f,.105f);
        if (item < 4) icon(x+3,y+4,36,itemIcons[item]);
        else
        {
            const auto texture = renderer.UiTexture(ItemTexture(id));
            if (texture) renderer.DrawSprite(texture,
                panel.x+(x+21)*s-state.windowWidth*.5f,
                state.windowHeight*.5f-panel.y-(y+22)*s,36*s,36*s,
                item >= 10 && item < 30 ? 1 : 0,item >= 10 && item < 30 ? 1 : 0,item >= 10 && item < 30 ? 5 : 1,item >= 10 && item < 30 ? 5 : 1,
                1,1,1,1,0,0,0,1,1,.5f);
        }
        const wchar_t *name = id == ItemId::GuardianScale ? L"갑각" :
            id == ItemId::BeastBone ? L"짐승 뼈" : ItemName(id);
        text(x+43,y+4,name,.52f);
        std::swprintf(line,120,L"%d",count);
        text(x+43,y+23,line,.65f,1,.87f,.5f);
        rect(x+43,y+43,72,2,.025f,.04f,.05f);
        rect(x+43,y+43,72*std::min(1.0f,count/static_cast<float>(GameConstants::Inventory::MaxStack)),2,.48f,.65f,.38f);
    }
    const std::wstring stackLimit = L"아이템별 최대 " + std::to_wstring(GameConstants::Inventory::MaxStack) + L"개";
    text(24,449,stackLimit.c_str(),.6f,.52f,.63f,.65f);
    const auto selected=order[std::clamp(state.inventorySelection,0,static_cast<int>(ItemId::Count)-1)];
    const auto pageHint = L"휠 페이지 "+std::to_wstring(page+1)+L"/"+std::to_wstring(pageCount)+L" · 보관 "+std::to_wstring(state.storedCounts[selected]);
    text(24,464,pageHint.c_str(),.46f,.85f,.78f,.55f);
    const auto buttons=InventoryButtons(state.windowWidth,state.windowHeight);
    const wchar_t *titles[]={L"이빨 검",L"회복 물약",L"가죽 방어구"};
    const wchar_t *costs[]={L"가죽 1 + 이빨 1",L"약초 1",L"가죽 2 + 이빨 1"};
    const wchar_t *keys[]={L"C",L"P",L"R"};
    const int recipeIcons[]={2,0,3};
    for (int recipe=0;recipe<3;++recipe)
    {
        const auto &button=buttons[recipe];
        const float x=(button.x-panel.x)/s, y=(button.y-panel.y)/s;
        const bool upgrading = recipe==0 ? state.hunterBladeCrafted : (recipe==2 && state.hunterArmorCrafted);
        const int tier = recipe==0 ? state.weaponTier : state.armorTier;
        const bool equipped = upgrading && tier >= 2;
        const bool unlocked=recipe==0 ? state.huntReported : (recipe==1 || state.armorRecipeUnlocked);
        const bool enough=upgrading ?
            (state.itemCounts[static_cast<size_t>(tier==0 ? ItemId::IronOre : ItemId::GuardianScale)] >= (tier==0 ? 3 : 4) &&
             state.itemCounts[static_cast<size_t>(tier==0 ? ItemId::Coal : ItemId::AncientCrystal)] >= 2) : recipe==0 ? state.hides>=1 && state.trophies>=1 :
            (recipe==1 ? state.herbs>=1 : state.hides>=2 && state.trophies>=1);
        const bool full=recipe==1 && state.potions>=GameConstants::Inventory::MaxStack;
        const bool enabled=state.nearWorkbench && !equipped && unlocked && enough && !full;
        rect(x,y,418,78,enabled ? .46f : .16f,enabled ? .48f : .22f,enabled ? .27f : .25f);
        rect(x+1,y+1,416,76,enabled ? .10f : .05f,enabled ? .17f : .075f,.09f);
        icon(x+9,y+9,60,recipeIcons[recipe]);
        text(x+82,y+8,upgrading ? (tier==0 ? L"철 장비 강화" : L"고대 장비 강화") : titles[recipe],.95f,enabled ? 1 : .72f,.88f,.65f);
        text(x+82,y+42,upgrading ? (tier==0 ? L"철광석 3 + 석탄 2" : L"갑각 4 + 고대 결정 2") : costs[recipe],.65f,.61f,.72f,.7f);
        const wchar_t *status=equipped ? L"장착 중" : (!unlocked ? L"의뢰 잠김" :
            (!state.nearWorkbench ? L"마을 제작" : (full ? L"보관 가득" : (!enough ? L"재료 부족" : L"제작"))));
        text(x+324,y+11,status,.65f,enabled ? .85f : .53f,enabled ? 1 : .61f,.63f);
        text(x+350,y+43,keys[recipe],.75f,.72f,.8f,.72f);
    }
    rect(24,475,712,1,.18f,.24f,.25f);
    std::wstring status=state.messageTime>0 ? state.message :
        L"엄니 검: 기술 대기 4초 · 가죽 방어구: 걷기 +12% · 제작은 마을에서";
    const size_t statusLimit = static_cast<size_t>(712*s/(18*std::max(GameConstants::Ui::MinimumFontScale,.65f*s)));
    if (status.size()>statusLimit) status=status.substr(0,statusLimit-1)+L"…";
    text(24,486,status.c_str(),.65f,.74f,.79f,.72f);
    text(24,516,L"[ ] 선택 · X 폐기 · B/V 보관/꺼내기 · Shift 전체 · T/Y 장착 · F 창/활 · Z 전환",.40f,.68f,.73f,.75f);
    text(614,516,L"일시정지",.55f,.70f,.65f,.47f);
    const auto &close=buttons[3];
    rect((close.x-panel.x)/s,(close.y-panel.y)/s,close.width/s,close.height/s,.16f,.21f,.22f);
    text((close.x-panel.x)/s+9,(close.y-panel.y)/s+1,L"×",1.0f);
}
