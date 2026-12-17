// Line-oriented, bounded routing language. All identifiers are resolved here.
function compileRoutes(topology,queues){
  const programs=new Map(),ops=[],states=[];
  const nodeId=id=>topology.routers.findIndex(n=>n.id===id);
  for(const [index,node] of topology.routers.entries()){
    if(!node.program?.trim())continue;
    const n=index+1,vars=new Map(),outputs=new Set();
    const emit=(kind,a,b=0,c=0,d=0)=>ops.push([n,kind,a,b,c,d]);
    function port(str){
      const m=str.match(/^"([\w-]+)"\s*,\s*(single|null|\d+)$/);
      if(!m)throw Error('输出格式为 "L1", 0 或 "L1", single');
      const i=queues.findIndex(q=>q.link.from===node.id&&q.link.id===m[1]&&q.vc===(/\d/.test(m[2])?Number(m[2]):null));
      if(i<0)throw Error("节点没有此输出通道 "+str);
      return i;
    }
    function number(s){
      if(!/^(0x[\da-f]+|\d+)$/i.test(s)||Number(s)>2147483647)throw Error("需要 0 到 2147483647 的整数");
      return Number(s);
    }
    const fields=["","pkt.flag","pkt.src","pkt.dst","pkt.id","pkt.length","input.link","input.vc","cycle"];
    function arg(s,left){
      s=s.trim();
      if(fields.indexOf(s)>0)return [fields.indexOf(s),0];
      if(s==="single"||s==="null")return [0,-1];
      if(s.startsWith("state.")){
        if(!vars.has(s.slice(6)))throw Error("未声明 "+s);
        return [9,vars.get(s.slice(6))];
      }
      const call=s.match(/^(credit|ready)\((.*)\)$/);
      if(call)return [call[1]==="credit"?10:11,port(call[2].trim())];
      if(/^"[\w-]+"$/.test(s)){
        const id=s.slice(1,-1);
        const k=left===6?topology.links.findIndex(l=>l.id===id&&l.to===node.id):nodeId(id);
        if(k<0||![2,3,6].includes(left))throw Error("未知节点或输入链路 "+id);
        return [0,k];
      }
      return [0,number(s)];
    }
    for(const [line,raw] of node.program.split("\n").entries()){
      let s=raw.split("//")[0].trim().replace(/;$/,"").trim();
      if(!s)continue;
      try{
        const decl=s.match(/^state\s+(?:int\s+)?(\w+)\s*=\s*(\w+)$/);
        if(decl){
          if(vars.has(decl[1])||vars.size>=8)throw Error("状态名重复或超过 8 个");
          const id=states.length;
          vars.set(decl[1],id);states.push(node.id+"."+decl[1]);emit(0,id,number(decl[2]));continue;
        }
        const grant=/^on_grant\s+/.test(s);
        if(grant)s=s.replace(/^on_grant\s+/,"");
        const cond=s.match(/^if\s*\((.*)\)\s*(?=return\b|state\.)/);
        if(cond){
          for(const test of cond[1].split("&&")){
            const m=test.match(/^(.+?)(==|!=|<=|>=|<|>|&)(.+)$/);
            if(!m)throw Error("条件需要比较符");
            const x=arg(m[1]),y=arg(m[3],x[0]);
            emit(10+["==","!=","<","<=",">",">=","&"].indexOf(m[2]),...x,...y);
          }
          s=s.slice(cond[0].length);
        }
        if(grant){
          const m=s.match(/^state\.(\w+)\s*(=|\^=|\+=)\s*(\w+)$/);
          if(!m||!vars.has(m[1]))throw Error("需要已声明的状态变量和 =、^= 或 +=");
          emit(2+["=","^=","+="].indexOf(m[2]),vars.get(m[1]),number(m[3]));
        }else{
          const m=s.match(/^return\s+Route\((.*)\)$/);
          if(!m)throw Error('需要 return Route("链路", VC);');
          const out=port(m[1].trim());outputs.add(out);emit(1,out);
        }
      }catch(e){throw Error(node.id+" 第 "+(line+1)+" 行："+e.message);}
    }
    if(!outputs.size)throw Error(node.id+" 至少需要一个 return Route");
    programs.set(node.id,{n,outputs});
  }
  if(ops.length>16384)throw Error("路由指令超过 16384 条");
  return {programs,ops,states,nodeId};
}
function routeInstructions(compiled,queues,flows){
  const {programs,ops,nodeId}=compiled;
  if(!programs.size||!flows.length)return [];
  const result=ops.slice();
  queues.forEach((q,i)=>result.push([programs.get(q.link.to)?.n??0,-1,i,q.vc??-1,0,0]));
  flows.forEach((f,k)=>{
    result.push([0,-2,k,f.flag,nodeId(f.src),nodeId(f.dst)]);
    for(const [i,j] of f.next)result.push([0,-3,k,i,j,0]);
  });
  return result;
}
(()=>{
  let node,queues,ports;
  const editor=$("program-text"),mode=$("program-mode"),error=$("program-error");
  function sample(credit){
    const [a,b]=ports;
    if(!a)return "";
    if(!b)return 'return Route('+a+');';
    if(credit)return 'if (credit('+a+') >= credit('+b+')) return Route('+a+');\nreturn Route('+b+');';
    return ['state turn = 0;',
      'if (pkt.flag == 1 && state.turn == 0) return Route('+a+');',
      'if (pkt.flag == 1) return Route('+b+');',
      'return Route('+a+');',
      'on_grant if (pkt.flag == 1) state.turn ^= 1;'].join("\n");
  }
  mode.onchange=()=>{editor.disabled=mode.value==="table";error.textContent="";};
  $("program-open").onclick=()=>{
    node=routerAt(selected);
    queues=model.links.flatMap(link=>(isSingleChannel(link)?[null]:link.vc_ids).map(vc=>({link,vc})));
    const label=q=>'"'+q.link.id+'", '+(q.vc??"single");
    const outs=queues.filter(q=>q.link.from===node.id);
    ports=outs.map(label);
    const other=outs.findIndex(q=>q.link!==outs[0].link);
    if(other>1)[ports[1],ports[other]]=[ports[other],ports[1]];
    $("program-title").textContent=node.id+" 的路由程序";
    $("program-ports").textContent="输入："+queues.filter(q=>q.link.to===node.id).map(label).join(" | ")+"　输出："+outs.map(q=>label(q)+" → "+q.link.to).join(" | ");
    $("program-ping").disabled=$("program-credit").disabled=ports.length<2;
    editor.value=node.program||sample(false);mode.value=node.program?"custom":"table";mode.onchange();
    $("program").showModal();
  };
  for(const id of ["program-ping","program-credit"])$(id).onclick=()=>{
    mode.value="custom";mode.onchange();editor.value=sample(id==="program-credit");
  };
  $("program-save").onclick=()=>{
    if(mode.value==="custom"){
      const program=editor.value.trim();
      if(!program){error.textContent="请输入路由程序";return;}
      try{compileRoutes({...model,routers:model.routers.map(r=>({...r,program:r===node?program:""}))},queues);}
      catch(e){error.textContent=e.message;return;}
      node.program=program;
    }else delete node.program;
    persist();renderDetails();$("program").close();
  };
})();
