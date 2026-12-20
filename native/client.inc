  let busy=false;
  async function start(single){
    if(timer){pause();if(!single)return;}
    if(busy||sim&&sim.statValue(-1,0)>=settings[0])return;
    const version=revision;
    if(!single)$("sim-run").textContent="暂停";
    async function advance(){
      busy=true;
      try{
        if(!sim)configure();
        const data=await request("/run",{...(sim?{session:sim.id}:{model:validate(model),source:$("sim-source").value,settings}),single,watch});
        if(version!==revision){request("/close",{session:data.session}).catch(()=>{});return;}
        if(data.plan)plan=data.plan;
        sim={id:data.session,statValue:(i,j)=>data.stats[i+1][j],flowValue:(i,j)=>data.flows[i][j],stateValue:i=>data.states[i]};
        show();
        snapshot=data;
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
  $("endpoint-flow").after(button);
  let node;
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
  button.onclick=()=>{
    node=routerAt(selected);const cfg=node.receive||{};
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
    const target=node;
    try{
      await request("/check",{checkReceive:true,model:{routers:[{...target,receive:cfg}],links:[]}});
      if(!$("rx").open||node!==target)return;
      target.receive=cfg;persist();update();$("rx").close();
    }catch(e){$("rx-error").textContent=e.message;}
  };
})();
