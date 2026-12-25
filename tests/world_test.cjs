// Run with node tests/world_test.cjs. No packages or browser are required.
const fs=require('node:fs'),vm=require('node:vm'),assert=require('node:assert/strict'),path=require('node:path');
const html=fs.readFileSync(path.join(__dirname,'../src/world.h'),'utf8');
const source=html.split('<script>')[1].split('</script>')[0];
let now=100000,posts=0;
class Element {
 constructor(){this.textContent='';this.children=[];this.value='';this.checked=true;this.classList={toggle(){}};this.attributes={};this.style={setProperty(){}};this.dataset={}}
 querySelector(){return new Element}
 setAttribute(k,v){this.attributes[k]=v}
 setPointerCapture(){}
 append(x){this.children.push(x)} prepend(x){this.children.unshift(x)}
 replaceChildren(...x){this.children=x.flatMap(n=>n.children||[n])}
 get lastChild(){return {remove:()=>this.children.pop()}}
 getBoundingClientRect(){return {width:390,height:480,left:0,top:0}}
}
const gradient={addColorStop(){}};
const context=new Proxy({measureText:s=>({width:s.length*6}),createLinearGradient:()=>gradient},{get:(o,k)=>o[k]||(()=>{}),set:(o,k,v)=>(o[k]=v,true)});
const elements=new Map;function el(id){if(!elements.has(id))elements.set(id,new Element);return elements.get(id)}
el('world').getContext=()=>context;el('packetTimeline').getContext=()=>context;el('cardArt').getContext=()=>context;el('packetTimeline').width=900;el('packetTimeline').height=150;
const scope=vm.createContext({console,Date:{now:()=>now},performance:{now:()=>now},matchMedia:()=>({matches:false}),devicePixelRatio:1,
 document:{getElementById:el,createElement:()=>new Element,createDocumentFragment:()=>new Element,hidden:false},
 ResizeObserver:class{constructor(fn){this.fn=fn}observe(){this.fn()}},requestAnimationFrame(){},setTimeout(){},clearTimeout(){},AbortController,URLSearchParams,
 fetch:(url,opts)=>{if(opts?.method==='POST')posts++;return new Promise(()=>{})}});
vm.runInContext(source,scope);
function run(code){return vm.runInContext(code,scope)}
run("ingest({wifi:[{name:'<script>bad</script>',address:'A',rssi:-45,age:0,channel:6,auth:3,history:[-80,-45]}],ble:[{name:'Tag',address:'B',rssi:-70,age:0,kind:'Battery',company:76,history:[]}]},Date.now())");
assert.equal(run('creatures.size'),2);
run("selected='wifi:A';updateUi(Date.now());frame(100000)");
assert.equal(el('creatureName').textContent,'<script>bad</script>');
assert.match(el('facts').textContent,/Channel 6/);
assert.match(el('facts').textContent,/stronger/);
const signatureChildren=el('pick').children;run('updateUi(Date.now())');assert.equal(el('pick').children,signatureChildren,'stable options preserve keyboard selection');
assert.equal(run('strength(-127)'),0);assert.equal(run('strength(0)'),1);
now+=30000;run('frame(130000)');assert.equal(run('creatures.size'),2);
assert.match(el('facts').textContent,/Fading/);
now+=31000;run('frame(161000)');assert.equal(run('creatures.size'),1,'Wi-Fi expires at 60 seconds');
now+=15000;run('frame(176000)');assert.equal(run('creatures.size'),0,'BLE expires at 75 seconds');
run("ingest({wifi:[{name:'old',address:'C',rssi:-70,age:80}]},Date.now())");assert.equal(run('creatures.size'),0,'stale cache must not resurrect arrivals');
run('setDemo(true)');assert.ok(run('creatures.size')>=8);assert.equal(posts,0,'demo never starts scans');
assert.match(el('connection').textContent,/imaginary/);
run('setDemo(false)');assert.equal(run('creatures.size'),0,'demo inhabitants never leak into live view');
run('paused=true;frame(180000)');const clock=run('clock');run('frame(181000)');assert.equal(run('clock'),clock);
assert.ok(!source.includes('innerHTML'),'untrusted radio names stay in text APIs');
console.log('Radio World checks passed: lifecycle, stale cache, signal mapping, safe labels, demo isolation, motion, stable selector, rendering at phone width.');
run("ingest({wifi:Array.from({length:48},(_,i)=>({name:'Long network name '+i,address:'dense'+i,rssi:-30-i,age:0,channel:1,auth:3}))},Date.now());frame(185000)");
assert.ok(run('labelKeys.size')<=12,'crowded gardens cap on-screen labels');
assert.ok(run('drawn.length')<48,'world culls off-screen creatures');
run("const target=creatures.get('wifi:dense0');tap(target.x,target.y)");
assert.ok(el('peekText').textContent.includes('dBm'),'touch selection exposes a nearby signal summary');
assert.equal(el('peek').hidden,false);
console.log('Phone checks passed: 48-creature label cap and touch selection summary.');

assert.equal(run('new Set([...creatures.values()].map(c=>c.wx+","+c.wy)).size'),48,'world slots never overlap');
const stable=run('JSON.stringify([...creatures.values()].map(c=>[c.key,c.wx,c.wy]))');
run('setZoom(.3);camera.x=400;camera.y=200;frame(186000)');assert.equal(run('JSON.stringify([...creatures.values()].map(c=>[c.key,c.wx,c.wy]))'),stable,'camera never relocates creatures');
run("$('radio').value='ble';updateUi(Date.now())");assert.equal(run('visible().length'),0);
run("$('radio').value='wifi';$('quality').value='strong'");assert.equal(run('visible().length'),36);
run("$('quality').value='all';$('search').value='name 47'");assert.equal(run('visible().length'),1);
run("$('search').value='';$('quality').value='changing'");assert.equal(run('visible().length'),0);
run("$('quality').value='all';travel('new')");assert.ok(run('selected.startsWith("wifi:dense")'));
assert.equal(run('camera.x'),run('creatures.get(selected).wx'));
run("canvas.onpointerdown({pointerId:1,clientX:150,clientY:200,button:0});canvas.onpointermove({pointerId:1,clientX:210,clientY:200});canvas.onpointerup({pointerId:1,clientX:210,clientY:200})");assert.notEqual(run('camera.x'),run('creatures.get(selected).wx'),'drag pans world');
const beforeZoom=run('zoom');
run("canvas.onpointerdown({pointerId:1,clientX:100,clientY:200,button:0});canvas.onpointerdown({pointerId:2,clientX:200,clientY:200,button:0});canvas.onpointermove({pointerId:2,clientX:260,clientY:200});canvas.onpointerup({pointerId:2,clientX:260,clientY:200});canvas.onpointerup({pointerId:1,clientX:100,clientY:200})");assert.ok(run('zoom')>beforeZoom,'pinch zooms');
run("$('overview').onclick();frame(187000)");assert.ok(run('zoom')<.85,'overview fits the wider world');
run("$('roam').onclick()");assert.equal(run('autoWander'),true);assert.equal(el('roam').attributes['aria-pressed'],'true');
run("$('roam').onclick()");assert.equal(run('autoWander'),false);
assert.equal(run('traits({row:{history:[-80,-60]},born:Date.now()-1000,lastSeen:Date.now()}).range'),20);
console.log('Exploration checks passed: stable unique slots, culling, filters, focus, pan, pinch, overview, auto-wander toggle and visual traits.');
now+=76000;run('ingest({wifi:[],ble:[]},Date.now())');assert.equal(run('creatures.size'),0,'polling prunes old inhabitants even while drawing is suspended');
console.log('Background aging check passed.');
// Exercise the tour at a realistic frame cadence; camera phases must be smooth.
run("ingest({wifi:[{name:'First',address:'tourA',rssi:-50,age:0,channel:1,auth:3,history:[-70,-50]},{name:'Second',address:'tourB',rssi:-60,age:0,channel:6,auth:0,history:[-62,-60]}]},Date.now());paused=false;camera={x:0,y:0};zoom=1.15;autoWander=true;tour=null;wanderAt=clock");
const phases=new Set,zooms=[];let lastCamera=JSON.parse(run('JSON.stringify(camera)'));
for(let i=0;i<420;i++){
 now+=33;run('clock+=.033;stepCreatures(.033);stepTour(.033,Date.now())');
 const phase=run('tour?.phase');if(phase!==undefined)phases.add(phase);
 const cam=JSON.parse(run('JSON.stringify(camera)'));assert.ok(Number.isFinite(cam.x)&&Number.isFinite(cam.y));
 assert.ok(Math.hypot(cam.x-lastCamera.x,cam.y-lastCamera.y)<30,'tour camera moves continuously');lastCamera=cam;
 zooms.push(run('zoom'));
}
assert.equal(phases.size,5,'tour pulls back, surveys, pans, zooms in and watches');
assert.ok(Math.min(...zooms)<.5&&Math.max(...zooms)>1.1,'tour varies zoom');
const beforePause=run('JSON.stringify({camera,zoom,tour})');run('paused=true;stepTour(1,Date.now())');assert.equal(run('JSON.stringify({camera,zoom,tour})'),beforePause);
run('paused=false;manualView()');assert.equal(run('tour'),null);assert.ok(run('wanderAt>clock'),'manual controls defer the tour');
run('stepTour(.1,Date.now())');assert.equal(run('tour'),null);
const homes=run('JSON.stringify([...creatures.values()].map(c=>[c.wx,c.wy]))');
assert.ok(run('[...creatures.values()].some(c=>Math.hypot(position(c).x-c.wx,position(c).y-c.wy)>10)'),'creatures mingle outside their home slots');
run("$('formation').onclick()");assert.equal(run('mingling'),false);
for(let i=0;i<180;i++)run('stepCreatures(.033)');
assert.ok(run('[...creatures.values()].every(c=>position(c).x===c.wx&&position(c).y===c.wy)'),'formation returns every creature exactly home');
assert.equal(run('JSON.stringify([...creatures.values()].map(c=>[c.wx,c.wy]))'),homes,'mingling never changes assigned homes');
run("$('mingle').onclick()");assert.equal(run('mingling'),true);
run('paused=true;stepCreatures(1)');run("$('formation').onclick()");assert.ok(run('[...creatures.values()].every(c=>position(c).x===c.wx&&position(c).y===c.wy)'),'formation remains usable while motion is paused');
console.log('Camera/mingle checks passed: five continuous phases, zoom range, pause, manual override, roaming, exact formation return and fixed homes.');
const postsBeforeDemo=posts;
run("setDemo(true);selected=[...creatures.values()].find(c=>c.type==='ble').key;updateUi(Date.now());$('listen').onclick()");
assert.match(el('radioNotice').textContent,/no receiver command/);assert.equal(posts,postsBeforeDemo);
now+=8000;run('simulateRadio(Date.now())');assert.ok(run('radioData.events.length')>0);assert.ok(run('creatures.get(selected).pulses.length')>0);
run("$('sendPing').onclick()");assert.equal(posts,postsBeforeDemo,'demo ping never sends a request');assert.ok(run('pingAnimation'));
run('setDemo(false)');assert.equal(run('radioData'),null,'leaving demo clears synthetic receiver state');
run("ingest({wifi:[{name:'Traffic',address:'AA:BB:CC:DD:EE:01',rssi:-50,age:0,channel:1,auth:3}]},Date.now());selected='wifi:AA:BB:CC:DD:EE:01'");
const baseline={session:'test-receiver',generation:1,wifiMs:1000,bleMs:0,focus:'',records:[{key:'wifi:AA:BB:CC:DD:EE:01',id:1,n:10,bytes:1000,changes:0,size:100,rssi:-50,ageMs:0,gapMs:100,channel:1,type:2,subtype:0,mgmt:4,data:6,control:0,beacons:4,protected:6,retries:0}],ping:{targets:[],replies:[]},events:[]};
scope.receiverFixture=baseline;run('applyRadio(receiverFixture)');assert.ok(!run('creatures.get(selected).pulses?.length'),'initial historical counters make no fake pulses');
const updated=JSON.parse(JSON.stringify(baseline));Object.assign(updated.records[0],{n:15,bytes:1800,mgmt:7,data:8});scope.receiverFixture=updated;run('applyRadio(receiverFixture)');assert.equal(run('creatures.get(selected).pulses.length'),5);assert.equal(run('creatures.get(selected).pulses[0].size'),160);assert.equal(run('new Set(creatures.get(selected).pulses.map(p=>p.type)).size'),2,'mixed batches preserve category colors');
const reset=JSON.parse(JSON.stringify(updated));Object.assign(reset.records[0],{id:2,n:1,bytes:100});scope.receiverFixture=reset;run('applyRadio(receiverFixture)');assert.equal(run('creatures.get(selected).pulses.length'),5,'cache generation resets create no false burst');
scope.receiverFixture={...baseline,records:[]};run('applyRadio(receiverFixture)');assert.equal(run('creatures.get(selected).packet'),null,'evicted counters never appear fresh');
assert.match(run("decodeAd('020106020AEC').join(' ')") , /-20 dBm/);assert.match(run("decodeAd('020106').join(' ')") , /general discoverable/);assert.match(run("decodeAd('101601').join(' ')") , /Truncated/);
console.log('Receiver UI checks passed: demo isolation, focused events, packet pulses, ping simulation, counter baselines/resets, category colors, average size, eviction and AD decoding.');
scope.receiverFixture=baseline;run('applyRadio(receiverFixture)');now+=7000;run('renderPacketInfo()');assert.match(el('sampling').textContent,/stale/);assert.match(el('packetStats').textContent,/7.0s old/);
console.log('Stale receiver and packet-age checks passed.');

// Shared selection accepts only a new revision with an observed identity.
run("sharingSelection=0;sharedRevision=-1;selected='';receiveSelection({worldSelection:'wifi:AA:BB:CC:DD:EE:01',worldSelectionRevision:8})");
assert.equal(run('selected'),'wifi:AA:BB:CC:DD:EE:01');assert.equal(run('sharedRevision'),8);
run("selected='manual';receiveSelection({worldSelection:'wifi:AA:BB:CC:DD:EE:01',worldSelectionRevision:8})");assert.equal(run('selected'),'manual','unchanged poll cannot steal manual camera selection');
run("receiveSelection({worldSelection:'wifi:gone',worldSelectionRevision:9})");assert.equal(run('selected'),'manual','missing observations do not force a phantom character');
run("sharingSelection=1;receiveSelection({worldSelection:'wifi:AA:BB:CC:DD:EE:01',worldSelectionRevision:10})");assert.equal(run('selected'),'manual','pending manual POST wins over older polls');
run('sharingSelection=0');const priorSharedPosts=posts;run("setDemo(true);focusCreature([...creatures.values()][0])");assert.equal(posts,priorSharedPosts,'demo character selection never reaches board');
console.log('Shared selection checks passed: revision deduplication, absent signal, pending request and demo isolation.');

(async()=>{
 const requests=[];scope.fetch=(url,opts)=>new Promise(resolve=>requests.push({url,key:opts.body.get('key'),resolve}));
 run("demo=false;sharingSelection=0;queuedSelection=null;selectionRequest=0");
 const first=run("shareSelection({key:'wifi:first'})");run("shareSelection({key:'wifi:middle'});shareSelection({key:'ble:last'})");
 assert.equal(requests.length,1,'only one selection POST is in flight');
 requests[0].resolve({ok:true,json:async()=>({revision:20})});await new Promise(setImmediate);
 assert.equal(requests.length,2);assert.equal(requests[1].key,'ble:last','rapid presses coalesce to the latest intent');
 requests[1].resolve({ok:true,json:async()=>({revision:21})});await first;
 assert.equal(run('sharedRevision'),21);assert.equal(run('sharingSelection'),0);
 const old=run("shareSelection({key:'wifi:old'})");run('setDemo(true)');requests[2].resolve({ok:true,json:async()=>({revision:22})});await old;
 assert.equal(run('sharedRevision'),-1,'late pre-demo response cannot alter demo');assert.match(el('selectionState').textContent,/Demo selections/);
 console.log('Shared POST checks passed: serialized requests, latest intent, acknowledgement and late-response demo isolation.');
})().catch(error=>{console.error(error);process.exitCode=1});
