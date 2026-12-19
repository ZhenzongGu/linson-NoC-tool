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
  let revision=0;
  const panel=document.createElement("section");
  panel.innerHTML='<h2>候选转发表</h2><div class="mapping-records" style="max-height:38vh;overflow:auto"><table><thead><tr><th>输入链路</th><th>输入 VC</th><th>输出链路</th><th>输出 VC</th><th>来源</th></tr></thead><tbody></tbody></table></div><p class="hint">每行是一条允许的转发路径。实际下一跳取决于目的端点和 VC。</p>';
  $("route-table").before(panel);
  const body=panel.querySelector("tbody");
  function message(s){
    body.replaceChildren();const cell=body.insertRow().insertCell();cell.colSpan=5;cell.textContent=s;
  }
  async function preview(){
    const rev=++revision;
    if(mode.value==="custom")return;
    message("正在计算…");
    try{
      const routers=model.routers.map(r=>r===node?{...r,program:"",strictMappings:mode.value==="strict"}:r);
      const paths=await request("/check",{model:{...model,routers},preview:node.id,effective:true});
      if(rev!==revision)return;
      body.replaceChildren();
      const showVC=v=>v===-1?"单通道":String(v);
      const groups=new Map();
      for(const [a,x,b,y] of paths){
        const key=a+":"+x;
        if(!groups.has(key))groups.set(key,[]);
        groups.get(key).push([b,y]);
      }
      for(const {link,vc} of queues.filter(q=>q.link.to===node.id)){
        const outs=groups.get(link.id+":"+(vc??-1))||[[null,null]];
        for(const [id,y] of outs){
          const manual=node.vc_mappings?.some(r=>r.from_link===link.id&&r.in_vc===vc&&r.to_link===id&&r.out_vc===(y===-1?null:y));
          const row=body.insertRow();
          for(const text of [link.id+" · 来自 "+link.from,showVC(vc??-1),id?id+" · 至 "+byId(id).to:"—",id?showVC(y):"—",!id?"无路径":manual?"手动":"自动"])
            row.insertCell().textContent=text;
        }
      }
      if(!body.rows.length)message("暂无输入通道，请先配置输入链路及 VC。");
    }catch(e){if(rev===revision)message(e.message);}
  }
  $("mappings").addEventListener("close",()=>{if($("program").open)preview();});
  mode.onchange=()=>{
    panel.hidden=mode.value==="custom";
    $("program-ports").hidden=!panel.hidden;
    preview();
    $("route-code").hidden=mode.value!=="custom";
    $("route-table").hidden=mode.value==="custom";error.textContent="";
  };
  $("route-table").onclick=()=>openMappings(node);
  $("program-open").onclick=()=>{
    node=routerAt(selected);
    queues=model.links.flatMap(link=>(isSingleChannel(link)?[null]:link.vc_ids).map(vc=>({link,vc})));
    const label=q=>'"'+q.link.id+'", '+(q.vc??"single");
    const outs=queues.filter(q=>q.link.from===node.id);
    ports=outs.map(label);
    const other=outs.findIndex(q=>q.link!==outs[0].link);
    if(other>1)[ports[1],ports[other]]=[ports[other],ports[1]];
    $("program-title").textContent=node.id+" 的路由策略";
    $("program-ports").textContent="输入："+queues.filter(q=>q.link.to===node.id).map(label).join(" | ")+"　输出："+outs.map(q=>label(q)+" → "+q.link.to).join(" | ");
    $("program-ping").disabled=$("program-credit").disabled=ports.length<2;
    editor.value=node.program||node.savedProgram||sample(false);mode.value=node.program?"custom":node.strictMappings?"strict":"table";mode.onchange();
    $("program").showModal();
  };
  for(const id of ["program-ping","program-credit"])$(id).onclick=()=>{
    mode.value="custom";mode.onchange();editor.value=sample(id==="program-credit");
  };
  $("program-save").onclick=async()=>{
    if(mode.value==="custom"){
      const program=editor.value.trim();
      if(!program){error.textContent="请输入路由程序";return;}
      try{await request("/check",{model,id:node.id,program});}
      catch(e){error.textContent=e.message;return;}
      node.program=program;node.scopeVersion=2;delete node.savedProgram;
    }else{
      if(node.program)node.savedProgram=node.program;
      delete node.program;node.strictMappings=mode.value==="strict";
    }
    persist();renderDetails();$("program").close();
  };
})();
