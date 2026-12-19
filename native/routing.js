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
  mode.onchange=()=>{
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
