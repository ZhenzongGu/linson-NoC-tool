  let busy=false;
  const dumpStatus=s=>$("dump-status").textContent=s;
  function downloadSnapshot(data,reason){
    const [cycle,injected,delivered,idle]=data.stats[0];
    const queues=plan.queues.map((q,i)=>{
      const [used,free,enqueued,dequeued,blockedCycles,stalled,ready,receiverHeld]=data.stats[i+1];
      return {...q,index:i,used,free,enqueued,dequeued,blockedCycles,stalled,readyNow:ready,
        receiverHeld,headValid:used>0,flits:data.traceable?(data.buffers[i]||[]):null,fields:data.bufferFields?.[i]||[]};
    });
    const doc={format:"noc-diagnostic-v1",reason,cycle,injected,delivered,idle,
      model,source:directed,settings,traceable:data.traceable,
      notes:["Queue and flow indices start at 0. -1 means none. Snapshot after commit; lastStep describes the preceding transfer attempt.",
        "flits: FIFO head first, flat pairs [flow index (or source queue without flows), zero-based flit serial]. Divide by flow length for zero-based packet index.",
        "candidates: [input queue, output queue indices]. reservations: [queue, owner]; positive = queue+1, negative = -(flow+1).",
        "ready is protocol type; readyNow is queue availability; headValid means nonempty. No RTL waveform.",
        "history lists changed or stalled queues per cycle. Totals are Flits."],
      queues,warnings:plan.warnings,states:plan.states.map((name,i)=>({name,value:data.states[i]})),
      flows:plan.flows.map((f,i)=>({...f,counts:data.flows[i]})),...data.diagnostic};
    const url=URL.createObjectURL(new Blob([JSON.stringify(doc)],{type:"application/json"}));
    const a=document.createElement("a");a.href=url;a.download="noc-snapshot-"+cycle+"-"+reason+".json";
    a.click();setTimeout(()=>URL.revokeObjectURL(url),30000);
    dumpStatus("周期 "+cycle+" · "+({manual:"手动",cycle:"指定周期",stall:"连续无进展"}[reason])+"快照已生成"+(data.traceable?"":"（超过追踪容量，未含 Flit 明细）"));
  }
  $("dump-now").onclick=async()=>{
    pause();const ver=revision;
    while(busy&&ver===revision)await new Promise(resolve=>setTimeout(resolve,20));
    if(ver!==revision)return;
    if(!sim||!snapshot)return dumpStatus("请先运行或单步。");
    busy=true;
    try{
      const data=snapshot.diagnostic?snapshot:await request("/run",{session:sim.id,inspect:true,dump:true});
      if(ver===revision)downloadSnapshot(data,"manual");
    }catch(e){dumpStatus(e.message);}finally{busy=false;}
  };
  async function start(single){
    if(timer){pause();if(!single)return;}
    if(busy||sim&&sim.statValue(-1,0)>=settings[0])return;
    for(const id of ["dump-cycle","dump-stall"])if(!$(id).reportValidity())return;
    if(+$("dump-cycle").value>+$("sim-cycles").value)return dumpStatus("指定周期超过仿真周期。");
    dumpStatus("");
    const version=revision;
    if(!single)$("sim-run").textContent="暂停";
    async function advance(){
      busy=true;
      try{
        if(!sim)configure();
        const data=await request("/run",{...(sim?{session:sim.id}:{model:validate(model),source:directed,settings}),single,watch,
          stopAt:$("dump-cycle").valueAsNumber||0,stall:$("dump-stall").valueAsNumber||0});
        if(version!==revision){request("/close",{session:data.session}).catch(()=>{});return;}
        if(data.plan)plan=data.plan;
        sim={id:data.session,statValue:(i,j)=>data.stats[i+1][j],flowValue:(i,j)=>data.flows[i][j],stateValue:i=>data.states[i]};
        show();
        snapshot=data;
        if(data.trigger){
          pause();
          try{downloadSnapshot(data,data.trigger);}catch(e){dumpStatus(e.message);}
        }
        if($("fifo-view").open)drawBuffer();
        if(timer&&data.stats[0][0]<settings[0])timer=setTimeout(advance,80);
      }catch(e){if(version===revision){pause();sim=null;report(e.message);$("fifo-view").close();}}
      finally{busy=false;}
    }
    if(!single)timer=-1;
    await advance();
  }
  $("sim-run").onclick=()=>start(false);
  $("sim-step").onclick=()=>start(true);
  window.addEventListener("pagehide",()=>{
    pause();revision++;
    if(sim)fetch("/close",{method:"POST",headers:{"Content-Type":"application/json"},body:JSON.stringify({session:sim.id}),keepalive:true}).catch(()=>{});
    sim=null;
  });
  refresh();
})();
async function request(path,body){
  const res=await fetch(path,{method:"POST",headers:{"Content-Type":"application/json"},body:JSON.stringify(body)});
  const data=await res.json();
  if(!res.ok)throw Object.assign(Error(data.error||"仿真请求失败"),{status:res.status});
  return data;
}
(()=>{
  const button=document.createElement("button"),mode=$("rx-mode"),value=$("rx-value");
  $("program-open").after(button);
  let node,draft;
  function update(){
    const n=routerAt(selected);
    button.hidden=n?.kind!=="endpoint";
    const opt=Array.from(mode.options).find(o=>o.value===(n?.receive?.mode||"always"));
    button.textContent="接收与反压 · "+(opt?.textContent||"待配置");
  }
  window.addEventListener("node-selection",update);update();
  mode.onchange=()=>{
    const m=mode.value;
    $("rx-param").hidden=!["periodic","random","burst"].includes(m);
    $("rx-gap").hidden=m!=="burst";$("rx-script").hidden=m!=="program";
    $("rx-label").textContent=m==="periodic"?"接收间隔（周期）":m==="random"?"每周期允许接收的概率（%）":"连续接收数量（Flit）";
    value.min=m==="random"?0:1;value.max=m==="random"?100:1000000;
    value.value=m==="random"?50:4;
    $("rx-error").textContent="";
    $("rx-note").textContent=m==="periodic"?"从周期 0 开始，每隔指定周期允许消费一次。":m==="random"?"同一链路的所有 VC 共用一次随机判定，使用固定种子。":m==="burst"?"仅成功消费时计数，达到指定数量后暂停。":"";
  };
  button.onclick=()=>window.openReceiver(routerAt(selected));
  window.openReceiver=target=>{
    node=target;const cfg=node.receive||{};
    draft={...node,dependencies:[...(node.dependencies||[])]};
    openMappings(draft,true);
    $("rx-title").textContent=node.id+" 的接收与反压";
    mode.value=cfg.mode||"always";mode.onchange();
    value.value=cfg.value??value.value;$("rx-pause").value=cfg.pause??10;
    $("rx-code").value=cfg.code??"if (input.vc == 0) return true;\nif (input.vc == 1) return cycle % 5 == 0;\nreturn false;";
    $("rx").showModal();
  };
  $("rx-save").onclick=async()=>{
    const cfg={mode:mode.value};
    if(!$("rx-param").hidden){if(!value.reportValidity())return;cfg.value=value.valueAsNumber;}
    if(cfg.mode==="burst"){if(!$("rx-pause").reportValidity())return;cfg.pause=$("rx-pause").valueAsNumber;}
    if(cfg.mode==="program")cfg.code=$("rx-code").value;
    const target=node,editing=draft,dependencies=draft.dependencies.slice();
    try{
      await request("/check",{checkReceive:true,model:{routers:[{...target,receive:cfg}],links:[]}});
      if(!$("rx").open||node!==target)return;
      if(editing!==draft||!$("rx").open)return;
      target.receive=cfg;target.dependencies=dependencies;persist();update();$("rx").close();
    }catch(e){$("rx-error").textContent=e.message;}
  };
})();
