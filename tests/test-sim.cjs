const assert=require("node:assert/strict");
const kernel=new WebAssembly.Module(require("node:fs").readFileSync(__dirname+"/../public/simulator.wasm"));
function run(channels,rules,cycles,period=1,duration=0){
  const s=new WebAssembly.Instance(kernel).exports;
  channels.forEach((a,i)=>assert.equal(s.channel(...a),i));
  for(const r of rules)assert.equal(s.relation(...r),0);
  const v=s.statValue;
  for(let t=0;t<cycles;t++){
    const before=channels.map((_,i)=>v(i,2));
    s.step(period,duration);
    let used=0;
    const sent=new Set();
    channels.forEach(([link,depth],i)=>{
      assert(v(i,0)>=0 && v(i,0)<=depth);
      assert.equal(v(i,0)+v(i,1),depth);
      used+=v(i,0);
      if(v(i,2)>before[i]){assert(!sent.has(link));sent.add(link);}
    });
    assert.equal(v(-1,1)-v(-1,2),used);
  }
  return v;
}
const src=[0,4,1,0,0],sink=[1,1,0,1,1];
let v=run([src,sink],[[0,1,0]],12,2,6);
assert.equal(v(-1,2),3);
assert.equal(v(-1,3),5);
v=run([src],[],30);
assert.equal(v(0,0),4);assert.equal(v(0,4),29);
// A response cannot be injected without receiving a request.
v=run([[0,2,0,1,0],[1,1,1,1,0]],[[0,1,2]],10);
assert.equal(v(-1,1),0);
v=run([[0,2,1,1,0],[1,1,1,1,0]],[[0,1,2]],10,1,1);
assert.equal(v(-1,2),1);assert.equal(v(1,2),1);
// Full output gates consumption even if input is at a sink.
v=run([[0,2,1,1,0],[1,1,1,0,0]],[[0,1,1]],10);
assert.equal(v(0,0),2);assert.equal(v(-1,2),0);
for(const shared of [0,1]){
  v=run([[0,1,1,0,shared],[0,4,1,1,shared]],[],20);
  assert.equal(v(1,2)>0,!shared);
}
v=run([[0,2,1,1,0],[0,2,1,1,0],[1,2,1,1,0]],[],20,2);
assert(v(0,2)&&v(1,2));assert.equal(v(-1,1),20);
const s=new WebAssembly.Instance(kernel).exports;
s.channel(0,4,0,0,0);
s.channel(1,1,0,1,1);
s.channel(2,2,0,1,0);
s.channel(2,4,0,1,0);
for(let i=0;i<3;i++){
  s.relation(0,i+1,0);
  assert.equal(s.flow(i,i===1?60:3,i===2?4:1,i+3,3),i);
  s.hop(0);s.hop(i+1);
}
for(let i=0;i<100;i++)s.step(1,0);
assert.deepEqual([0,1,2].map(i=>s.flowValue(i,1)),[3,4,5]);
assert.deepEqual([1,2,3].map(i=>s.statValue(i,2)),[9,12,15]);
console.log("Simulation checks passed");
