#include "../SimpleGame/GameManager.h"
#include "../SimpleGame/StorySystem.h"
#include "../SimpleGame/PrologueSystem.h"
#include "../SimpleGame/PlayerController.h"
#include "../SimpleGame/BossIntro.h"
#include "../SimpleGame/AdventureLife.h"
#include "../SimpleGame/RegionSystem.h"
#include "../SimpleGame/SaveGame.h"
#include "../SimpleGame/WorldMonitor.h"
#include <iostream>
#include <fstream>
#include <queue>
#include <limits>
#include <algorithm>

float Dist(Vec2 a,Vec2 b){return std::hypot(a.x-b.x,a.z-b.z);}
bool Allowed(const GameState&s,Vec2 p){return !((p.x>=790&&p.z>=620||p.x>=940)&&s.endingChoice==0)&&!RegionSystem::Blocked(s,p)&&WorldLayout::CanMove(s.world,p,p);}
std::vector<Vec2> Path(const GameState&s,Vec2 start,Vec2 target)
{
 if(WorldLayout::CanTravel(s.world,start,target)&&Allowed(s,target))return{target};
 const float cell=1.5f,bx=std::min(start.x,target.x)-60,bz=std::min(start.z,target.z)-60;
 const int width=static_cast<int>(std::ceil((std::max(start.x,target.x)+60-bx)/cell))+1;
 const int height=static_cast<int>(std::ceil((std::max(start.z,target.z)+60-bz)/cell))+1;
 if(target.x<bx)return{};
 const int size=width*height; if(size<=0||size>2000000)return{};
 const int origin=static_cast<int>(std::lround((start.x-bx)/cell))+static_cast<int>(std::lround((start.z-bz)/cell))*width;
 auto point=[&](int id){return id==origin?start:Vec2{bx+(id%width)*cell,bz+(id/width)*cell};};
 std::vector<float>cost(size,std::numeric_limits<float>::infinity());std::vector<int>parent(size,-1);std::vector<signed char>valid(size,-1),closed(size,0);
 using Entry=std::pair<float,int>;std::priority_queue<Entry,std::vector<Entry>,std::greater<Entry>>open;
 cost[origin]=0;open.push({Dist(start,target),origin});int found=-1,visits=0;
 while(!open.empty()&&visits<30000){int id=open.top().second;open.pop();if(closed[id])continue;closed[id]=1;++visits;Vec2 p=point(id);
  if(Dist(p,target)<3&&WorldLayout::CanTravel(s.world,p,target)&&Allowed(s,target)){found=id;break;}
  for(int dz=-1;dz<=1;++dz)for(int dx=-1;dx<=1;++dx){if(!dx&&!dz)continue;int x=id%width+dx,z=id/width+dz;if(x<0||z<0||x>=width||z>=height)continue;int next=x+z*width;if(closed[next])continue;Vec2 q=point(next);
   if(valid[next]<0)valid[next]=Allowed(s,q)?1:0;if(!valid[next])continue;float candidate=cost[id]+Dist(p,q);if(candidate>=cost[next])continue;
   if(!WorldLayout::CanTravel(s.world,p,q))continue;cost[next]=candidate;parent[next]=id;open.push({candidate+Dist(q,target),next});
  }
 }
 if(found<0){float nearest=1e9f;for(int id=0;id<size;++id)if(closed[id])nearest=std::min(nearest,Dist(point(id),target));std::cout<<"PLANNER_LIMIT visits="<<visits<<" nearest="<<nearest<<" start_allowed="<<Allowed(s,start)<<" target_allowed="<<Allowed(s,target)<<std::endl;return{};}std::vector<Vec2>result{target};for(int id=found;id!=origin&&id>=0;id=parent[id])result.push_back(point(id));std::reverse(result.begin(),result.end());return result;
}
struct Bot{
 GameState s=CreateInitialGameState();GameManager game{s};int deaths=0;float walkSeconds=0,combatSeconds=0;int frames=0;
 void Command(unsigned char key){auto c=GameInput::OnKeyDown(s,key,false);game.HandleCommand(c);GameInput::OnKeyUp(s,key);}
 void Frame(){const Vec2 before=s.player;game.UpdateGame(.05f);++frames;if(Dist(before,s.player)>20&&Dist(s.player,s.world.spawn)<.1f){++deaths;std::cout<<"DEATH "<<deaths<<" boss_hp="<<s.monster.health<<std::endl;}if(s.health<s.maxHealth*.4f)Command('q');}
 void Clear(){for(auto& k:s.keys)k=false;s.sprint=false;}
 void Direction(Vec2 goal){Clear();const float angle=std::atan2(goal.z-s.player.z,goal.x-s.player.x);int sector=(static_cast<int>(std::lround(angle/.785398163f))+8)%8;
  const char*keys[]={"wd","w","wa","a","sa","s","sd","d"};for(const char*k=keys[sector];*k;++k)s.keys[static_cast<unsigned char>(*k)]=true;s.sprint=true;}
 bool Walk(Vec2 target,float tolerance=.65f){const float begin=s.time;
 const auto* current=StorySystem::Current(s);const bool escorting=current&&current->action==GameContent::StoryAction::Rescue;
 if(Dist(s.player,target)>60&&!escorting&&!s.horse.mounted){Command('h');for(int wait=0;wait<120&&!s.horse.mounted;++wait)Frame();std::cout<<"HORSE mounted="<<s.horse.mounted<<std::endl;}
 for(int retry=0;retry<3;++retry){auto path=Path(s,s.player,target);
 if(path.empty()&&Dist(target,s.world.elder)<2){auto first=Path(s,s.player,{0,-20});auto last=Path(s,{0,-20},target);if(!first.empty()&&!last.empty()){path=first;path.insert(path.end(),last.begin(),last.end());}}
 if(path.empty()&&Dist(target,s.world.elder)<2&&s.storyStep>0){
 Vec2 back=s.player;std::vector<Vec2>known;bool connected=true;
 for(int step=s.storyStep-1;step>=0;--step){Vec2 goal=GameContent::Get().story.steps[step].position;if(Dist(back,goal)<.2f)continue;
 auto reversed=Path(s,goal,back);if(reversed.empty()){connected=false;break;}std::reverse(reversed.begin(),reversed.end());reversed.push_back(goal);known.insert(known.end(),reversed.begin(),reversed.end());back=goal;if(Dist(goal,s.world.elder)<1){break;}}
 if(connected&&Dist(back,s.world.elder)<1){path=known;std::cout<<"RETURN_ALONG_VISITED_ROUTE waypoints="<<path.size()<<std::endl;}}
 if(path.empty()){std::cout<<"NO_PATH "<<target.x<<","<<target.z<<" from="<<s.player.x<<","<<s.player.z<<std::endl;return false;}bool reset=false;
  for(Vec2 p:path){int stalled=0;for(int i=0;i<18000&&Dist(s.player,p)>(s.horse.mounted?.8f:.3f);++i){Vec2 before=s.player;if(s.horse.mounted&&Dist(s.player,target)<5)Command('h');Direction(p);Frame();if(Dist(before,s.player)<.001f&&!BossIntro::Active(s))++stalled;else stalled=0;if(stalled>60||Dist(before,s.player)>20){reset=true;break;}}if(reset)break;}
  Clear();if(Dist(s.player,target)<tolerance){walkSeconds+=s.time-begin;return true;}}
  std::cout<<"WALK_STALLED "<<target.x<<","<<target.z<<" at="<<s.player.x<<","<<s.player.z<<std::endl;return false;}
 bool Fight(MonsterState &enemy){const float begin=s.time;for(int i=0;i<12000&&enemy.health>0;++i){const auto&m=enemy;
 if(BossIntro::Active(s)){Frame();continue;}
 const bool caution=m.definition.id=="ancient_guardian"&&((m.chatPattern==0&&m.chatElapsed<.95f)||(m.chatPattern==1&&m.chatElapsed<1.7f)||(m.chatPattern==3&&m.chatElapsed<1.95f)||(m.chatPattern==4&&m.chatElapsed<.65f));
 if(caution){const Vec2 away={s.player.x-m.animationFacing.z*8,s.player.z+m.animationFacing.x*8};Direction(away);if(m.chatElapsed>.6f&&s.dodgeCooldown<=0)Command(' ');Frame();continue;}
 float distance=Dist(s.player,m.position);if(distance>24){if(!Walk(m.position,2))return false;continue;}Direction(m.position);if(distance<1.45f)Clear();s.facing={m.position.x-s.player.x,m.position.z-s.player.z};
  if(m.attackAnimation>0&&distance<4&&s.dodgeCooldown<=0){Direction({s.player.x+(s.player.x-m.position.x),s.player.z+(s.player.z-m.position.z)});Command(' ');}else{Command('u');}
  // Melee uses GameCommand because the native attack control is mouse input.
  game.HandleCommand(GameCommand::Attack);Frame();}
  Clear();combatSeconds+=s.time-begin;std::cout<<"FIGHT "<<enemy.definition.id<<" hp="<<s.health<<" enemy="<<enemy.health<<" seconds="<<s.time-begin<<" deaths="<<deaths<<std::endl;return enemy.health<=0;}
 void Interact(){Clear();for(int j=0;j<4;++j){Command('e');for(int i=0;i<65;++i)Frame();}}
};
int main(int argc,char**argv){Bot b;if(argc>1){std::ifstream in(argv[1],std::ios::binary);std::string bytes((std::istreambuf_iterator<char>(in)),{});GameState loaded;if(!SaveGame::Decode(bytes,b.s,loaded))return 20;b.s=std::move(loaded);}else PrologueSystem::Start(b.s);for(int i=0;i<static_cast<int>(PrologueSystem::Duration/.05f)+2;++i)b.Frame();std::cout<<"NEW_GAME prologue="<<b.s.prologueSeen<<" equipment_lost="<<b.s.prologueLossApplied<<std::endl;
 for(int stage=0;stage<7&&b.s.quest!=QuestStage::Complete;++stage){int before=static_cast<int>(b.s.quest);Vec2 target=b.s.quest==QuestStage::Elder||b.s.quest==QuestStage::Return?b.s.world.elder:b.s.quest==QuestStage::Tracks?b.s.world.tracks:b.s.quest==QuestStage::Herb?b.s.world.herb:b.s.monster.position;
  std::cout<<"TUTORIAL_BEGIN "<<before<<" at="<<b.s.player.x<<","<<b.s.player.z<<" target="<<target.x<<","<<target.z<<std::endl;
  if(!b.Walk(target))return 2;if(b.s.quest==QuestStage::Hunt){if(!b.Fight(b.s.monster))return 3;}else b.Interact();
  std::cout<<"TUTORIAL_END "<<before<<" after="<<static_cast<int>(b.s.quest)<<" time="<<b.s.time<<" hp="<<b.s.health<<std::endl;
  if(static_cast<int>(b.s.quest)==before)return 4;
 }
 if(b.s.storyStep<0){if(!b.Walk(b.s.world.elder))return 5;b.Command('c');b.Interact();}
 for(int stage=0;stage<45&&!b.s.storyFinished;++stage){const auto*step=StorySystem::Current(b.s);if(!step){std::cout<<"NO_STORY blade="<<b.s.hunterBladeCrafted<<" quest="<<static_cast<int>(b.s.quest)<<std::endl;return 6;}const auto id=step->id;int before=b.s.storyStep;float start=b.s.time;Vec2 target=StorySystem::Target(b.s);
  std::ofstream("../build/gameplay-upgrade-verification/playthrough-checkpoint.gse",std::ios::binary)<<SaveGame::Encode(b.s);std::cout<<"STORY_BEGIN "<<id<<" target="<<target.x<<","<<target.z<<std::endl;
  if(step->action==GameContent::StoryAction::Hunt){if(!b.Walk(target,2)||!b.Fight(b.s.monster))return 7;}
  else if(step->action==GameContent::StoryAction::CraftArmor){if(!b.Walk(b.s.world.elder))return 8;for(int gather=0;gather<4&&(b.s.inventory.Count(ItemId::BoarHide)<2||b.s.inventory.Count(ItemId::BoarTusk)<1);++gather){
 int chosen=-1;float best=100;for(size_t i=0;i<b.s.fieldMonsters.size();++i){auto&f=b.s.fieldMonsters[i];if(f.monster.health>0&&f.monster.definition.hideDrop>0&&Dist(b.s.player,f.monster.position)<best){best=Dist(b.s.player,f.monster.position);chosen=static_cast<int>(i);}}
 if(chosen<0)break;auto&f=b.s.fieldMonsters[chosen];std::cout<<"ARMOR_SUPPLY_HUNT "<<chosen<<std::endl;if(!b.Walk(f.monster.position,2)||!b.Fight(f.monster))break;b.Interact();}
 if(!b.Walk(b.s.world.elder))return 8;b.Command('r');b.Frame();}
  else if(step->action==GameContent::StoryAction::Rescue){if(!b.Walk(target))return 9;b.Interact();const Vec2 end=StorySystem::Target(b.s);for(int i=0;i<12000&&b.s.storyStep==before;++i){auto&escort=b.s.escorts[id=="rescue_scout"?1:0];int threat=-1;for(size_t f=0;f<b.s.fieldMonsters.size();++f){auto&m=b.s.fieldMonsters[f].monster;if(m.health>0&&(Dist(m.position,escort.position)<8||Dist(m.position,b.s.player)<8)&&WorldLayout::ClearLine(m.position,b.s.player)){threat=static_cast<int>(f);break;}}
 if(threat>=0){auto&m=b.s.fieldMonsters[threat].monster;b.Fight(m);if(!b.Walk(escort.position,2))break;}
 else if(Dist(b.s.player,escort.position)>5)b.Clear();else b.Direction(end);b.Frame();}b.Clear();}
  else {if(!b.Walk(target))return 10;if(step->action==GameContent::StoryAction::RouteChoice||step->action==GameContent::StoryAction::FinalChoice)b.Command('1');else if(step->action!=GameContent::StoryAction::Travel)b.Interact();else b.Frame();}
  std::cout<<"STORY_END "<<id<<" before="<<before<<" after="<<b.s.storyStep<<" seconds="<<b.s.time-start<<" hp="<<b.s.health<<" deaths="<<b.deaths<<std::endl;
  if(b.s.storyStep==before){std::cout<<"FLOW_STOP message="<<WorldMonitor::Text(b.s.message)<<std::endl;return 11;}
 }
 std::cout<<"RESULT finished="<<b.s.storyFinished<<" walking="<<b.walkSeconds<<" combat="<<b.combatSeconds<<" deaths="<<b.deaths<<" simulation="<<b.s.time<<std::endl;return 0;
}
