// Exercise the actual inline script without a browser or screenshots.
const assert = require('node:assert/strict');
const fs = require('node:fs');
const path = require('node:path');
const vm = require('node:vm');
class Element {
  constructor() { this.children=[]; this.textContent=''; this.value=''; this.open=false; this.handlers={}; }
  append(...items) { this.children.push(...items); }
  replaceChildren(...items) { this.children=items; }
  addEventListener(event, callback) { this.handlers[event]=callback; }
  setAttribute(name, value) { this[name]=value; }
  set innerHTML(_) { throw new Error('Untrusted data must not enter innerHTML'); }
}
const nodes=new Map();
const get=id=>{ if(!nodes.has(id))nodes.set(id,new Element()); return nodes.get(id); };
const document={getElementById:get,createElement:()=>new Element(),createDocumentFragment:()=>new Element()};
const fixture={schema_version:1,timestamp_ms:Date.now(),pid:123,world_time:10,
  counts:{npcs:2,npcs_alive_loaded:1,npcs_unloaded:1,monsters_alive:1,monsters_loaded:2,monsters_unloaded:3},
  regions:[{id:'village',name:'그린웨이크',loaded:true,population:1,npc_present:1,injured:0,monsters_alive:1,mood:'threatened',rumors:null,disposition:null},
    {id:'frost',name:'고원',loaded:false,population:1,npc_present:1,injured:0,monsters_alive:null,mood:null,rumors:null,disposition:null}],
  npcs:[{id:'npc_00',name:'미라 <img onerror=alert(1)>',job:'장로',region:'village',home_region:'village',status:'idle',health:100,position:{x:0,z:1},disposition:null},
    {id:'frost/guide',name:'유나',job:'안내자',region:'frost',home_region:'frost',status:'unloaded',health:null,position:{x:980,z:600},disposition:null}],
  monsters:[{id:'field_0',name:'멧돼지',kind:'forest_boar',region:'village',status:'alive',health:10,max_health:20,position:{x:10,z:10}}]};
const context=vm.createContext({document,Date,JSON,Number,String,Array,Math,Error,AbortSignal,
  Option:function(text,value){this.textContent=text;this.value=value;},
  setTimeout:()=>0,fetch:async()=>({ok:true,json:async()=>({status:'live',snapshot:fixture})})});
const html=fs.readFileSync(path.join(__dirname,'../monitor/index.html'),'utf8');
const script=html.match(/<script>([\s\S]*?)<\/script>/)[1];
vm.runInContext(script,context);
const text=node=>node.textContent+' '+node.children.map(text).join(' ');
async function main() {
  await vm.runInContext('poll()',context);
  assert.equal(get('npc-count').textContent,'2');
  assert.equal(get('monster-alive').textContent,'1');
  assert.match(text(get('npcs')),/미라 <img onerror=alert\(1\)>/);
  assert.match(text(get('regions')),/알 수 없음/);
  fixture.regions[0].rumors=['버려진 수레 <script> 보물'];
  fixture.regions[0].disposition='채굴 3 · 채집 2 · 사냥 1';
  await vm.runInContext('poll()',context);
  assert.match(text(get('regions')),/버려진 수레 <script> 보물/);
  assert.match(text(get('regions')),/채굴 3 · 채집 2 · 사냥 1/);
  fixture.regions[0].rumors=[];
  await vm.runInContext('poll()',context);
  assert.match(text(get('regions')),/현재 소문 없음/);
  fixture.npcs[0].status='mining';
  fixture.npcs[0].target='구리 광석';
  fixture.npcs[0].remaining_seconds=2.5;
  fixture.npcs[0].inventory=[{name:'구리 광석',count:3}];
  fixture.npcs[0].completed={mining:1,gathering:2,hunting:3};
  fixture.npcs[0].last_result='구리 광석 3개 획득';
  fixture.npcs[0].coins=18;
  fixture.adventure={expedition_stage:2,solution:'함께 호위',village_trust:2,doran_friendship:1,market_level:1,expeditions_completed:1,rumors_completed:2,elites_completed:1,mastery_levels:[1,2,0],selected_mastery:1};
  fixture.counts.npcs_working=1; fixture.counts.animals_alive=1;
  fixture.animals=[{id:'animal/0',name:'양',region:'village',status:'alive',health:20,hunter:'미라',position:{x:3,z:4}}];
  fixture.activity_events=[{sequence:7,time:15,name:'미라',region:'village',message:'광석 <script> 3개 획득'}];
  fixture.regions[0].workers=1; fixture.regions[0].items_held=3;
  await vm.runInContext('poll()',context);
  assert.match(text(get('npcs')),/채굴 중/);
  assert.match(text(get('npcs')),/구리 광석 ×3/);
  assert.match(text(get('npcs')),/2.5초/);
  assert.match(text(get('npcs')),/1 \/ 2 \/ 3/);
  assert.equal(get('npc-working').textContent,'1');
  assert.equal(get('animal-alive').textContent,'1');
  assert.match(text(get('animals')),/양 \/ animal\/0/);
  assert.match(text(get('adventure')),/채굴 중/);
  assert.match(text(get('adventure')),/함께 호위/);
  assert.match(text(get('adventure')),/1 \/ 2 \/ 0/);
  fixture.natural_disaster={kind:'홍수',phase:'경보·대피',phase_id:1,remaining_seconds:12,center:{x:45,z:39},shelter:{x:0,z:-2.5},radius:34,evacuating:3,sheltered:2,village_damage:15,resources_affected:4,npcs_injured:1,animals_lost:0,aid_supplied:true,completed:2,repairs:1};
  fixture.npcs[0].status='evacuating';
  await vm.runInContext('poll()',context);
  assert.match(text(get('disaster')),/홍수 \/ 경보·대피/);
  assert.match(text(get('disaster')),/12.0초/);
  assert.match(text(get('disaster')),/3 \/ 2/);
  assert.match(text(get('disaster')),/지원 완료/);
  assert.match(text(get('npcs')),/재난 대피 중/);
  fixture.npcs[0].status='sheltered';
  await vm.runInContext('poll()',context);
  assert.match(text(get('npcs')),/대피 완료/);
  assert.match(text(get('activity-events')),/광석 <script> 3개 획득/);
  get('search').value='장로'; get('search').handlers.input();
  assert.equal(get('npc-shown').textContent,'1명');
  get('search').value=''; get('region').value='frost'; get('region').handlers.change();
  assert.equal(get('npc-shown').textContent,'1명');
  assert.match(text(get('npcs')),/유나/);
  assert.equal(get('monster-shown').textContent,'0마리');
  assert.doesNotMatch(text(get('activity-events')),/광석 <script>/);
  assert.doesNotMatch(text(get('animals')),/양 \/ animal\/0/);
  fixture.timestamp_ms=Date.now()-20000;
  await vm.runInContext('poll()',context);
  assert.equal(get('connection').textContent,'갱신 중단');
  get('pause').handlers.click();
  fixture.counts.npcs=999;
  await vm.runInContext('poll()',context);
  assert.equal(get('npc-count').textContent,'2');
  assert.equal(get('pause')['aria-pressed'],'true');
  get('pause').handlers.click();
  await vm.runInContext('poll()',context);
  assert.equal(get('npc-count').textContent,'999');
  context.fetch=async()=>{throw new Error('offline');};
  await vm.runInContext('poll()',context);
  assert.equal(get('connection').textContent,'서버 연결 끊김');
  assert.equal(get('npc-count').textContent,'999');
  console.log('PASS: JSON rendering, NPC work/inventory/events, safe text, filters, stale state, pause/resume, disconnect');
}
main().catch(error=>{console.error(error);process.exitCode=1;});
