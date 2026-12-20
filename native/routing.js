(()=>{
  let node,queues,ports;
  const editor=$("program-text"),mode=$("program-mode"),error=$("program-error");
  function sample(credit){
    const [a,b]=ports;
    if(!a)return "";
    if(!b)return 'return Route('+a+');';
    if(credit)return 'if (credit('+a+') >= credit('+b+')) return Route('+a+');\nreturn Route('+b+');';
    return ['state turn = 0;',
      'if (state.turn == 0) return Route('+a+');',
      'return Route('+b+');',
      'on_grant state.turn ^= 1;'].join("\n");
  }
  let revision=0;
  const panel=document.createElement("section");
  panel.innerHTML='<h2>候选转发表</h2><div class="mapping-records" style="max-height:38vh;overflow:auto"><table><thead><tr><th>输入链路</th><th>输入 VC</th><th>输出链路</th><th>输出 VC</th><th>来源</th></tr></thead><tbody></tbody></table></div><p class="hint">每行是一条允许的转发路径。实际下一跳取决于目的端点和 VC。</p>';
  $("route-table").before(panel);
  const body=panel.querySelector("tbody");
  const hint=panel.querySelector(".hint");
  const status=document.createElement("th");status.textContent="内部通路";
  panel.querySelector("thead tr").append(status);
  const edit=document.createElement("button");
  edit.textContent="保存策略并编辑内部结构";edit.hidden=true;
  panel.append(edit);
  edit.onclick=async()=>{
    await $("program-save").onclick();
    if(!$("program").open)window.editRouterStructure(node);
  };
  function message(s){
    body.replaceChildren();const cell=body.insertRow().insertCell();cell.colSpan=6;cell.textContent=s;
  }
  async function preview(){
    const rev=++revision;
    edit.hidden=true;hint.textContent="";
    if(mode.value==="custom")return;
    message("正在计算…");
    try{
      const routers=model.routers.map(r=>r===node?{...r,program:"",strictMappings:mode.value==="strict"}:r);
      const query={model:{...model,routers},preview:node.id};
      const paths=await request("/check",query);
      if(rev!==revision)return;
      const custom=node.architecture?.enabled;
      let effective,conflict="";
      if(custom){
        try{
          const connected=await request("/check",{...query,effective:true});
          effective=new Set(connected.map(p=>JSON.stringify(p)));
        }catch(e){conflict=e.message;}
      }
      if(rev!==revision)return;
      edit.hidden=!custom;
      hint.textContent=custom?(conflict?conflict+"。":"")+"静态表不会覆盖自定义布线。请补接缺失的路径，或在内部结构中重新使用模板。":"默认结构按候选表生成。单通道与编号 VC 之间需要显式映射。";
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
          const state=!id?"—":!custom?"默认":!effective?"待校验":effective.has(JSON.stringify([link.id,vc??-1,id,y]))?"已接通":"未接线";
          for(const text of [link.id+" · 来自 "+link.from,showVC(vc??-1),id?id+" · 至 "+byId(id).to:"—",id?showVC(y):"—",!id?"无规则":manual?"手动":"自动",state])
            row.insertCell().textContent=text;
          if(state==="未接线"||state==="待校验")row.lastElementChild.style.color="#a43c16";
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
    const names=new Set(trafficRows(model).flatMap(({t})=>Object.keys(flowFields(t))));
    $("field-names").textContent=names.size?"当前可用："+[...names].map(n=>"pkt."+n).join("、"):"当前没有自定义变量。";
    const pair=ports.length>1;
    $("route-example-title").textContent=pair?"示例 · 按输入端口交替分配标志为 1 的包":"示例 · 固定输出";
    $("route-example").textContent=ports.length?sample(false):'return Route("L2", 1);';
    $("route-example-note").textContent=pair
      ?"每个输入端口从 0 开始。数据包依次选 "+ports[0]+"、"+ports[1]+"，包头成功转发后用 ^= 1 翻转状态。请确认两个方向都能到达目标端点。"
      :ports.length?"所有包都从上面的唯一输出通道发出。":"这里使用假设的输出。请先添加输出链路并配置通道，再替换示例参数。";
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
    const target=node,next={...node};
    let warning="";
    if(mode.value==="custom"){
      const program=editor.value.trim();
      if(!program){error.textContent="请输入路由程序";return;}
      try{await request("/check",{model,id:node.id,program});}
      catch(e){error.textContent=e.message;return;}
      next.program=program;next.scopeVersion=2;delete next.savedProgram;
    }else{
      if(node.program)next.savedProgram=node.program;
      delete next.program;next.strictMappings=mode.value==="strict";
    }
    if(next.architecture?.enabled){
      const routers=model.routers.map(r=>r===target?next:r);
      try{await request("/check",{model:{...model,routers},id:target.id,graph:next.architecture});}
      catch(e){
        if(e.status!==400){error.textContent=e.message;return;}
        next.architecture={...next.architecture,enabled:false};
        warning=e.message+" 路由策略已保存，自定义结构已转为草稿，当前使用默认结构。";
      }
    }
    if(node!==target||!$("program").open)return;
    delete target.program;delete target.savedProgram;
    Object.assign(target,next);
    persist();renderDetails();$("program").close();
    if(warning){say(warning);alert(warning);}
  };
})();
