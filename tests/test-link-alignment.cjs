const assert=require('node:assert/strict');
const html=require('fs').readFileSync(__dirname+'/../native/index.html','utf8');
const layout=Function('nodeBox',html.slice(html.indexOf('function layoutLinks('),html.indexOf('let wireLayout'))+';return layoutLinks')(box=>box);
for(const rotate of [false,true])for(const side of [-1,1])for(const dir of [-1,1])for(const reverse of [false,true]){
  const box=(id,x,y)=>({id,x:rotate?y:x,y:rotate?x:y,w:90,h:72});
  const nodes=[box('R0',0,0),box('R2',0,300*dir),box('E4',78*side,118*dir)];
  const a={id:'L0',from:reverse?'R0':'E4',to:reverse?'E4':'R0'};
  const b={id:'L2',from:'R0',to:'R2'};
  const m=layout(nodes,[a,b]),axis=rotate?'y':'x';
  assert.equal(m.get(b)[axis+1],0);
  assert.equal(m.get(b)[axis+2],0);
  for(const end of [1,2])assert.ok(m.get(a)[axis+end]*side>0);
}
console.log('16 link alignment cases passed');
