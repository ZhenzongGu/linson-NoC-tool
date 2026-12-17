// Both targets use this exact sequence of channel and relation calls.
function buildSimulation(topology, source){
  const queues=[], rules=[], ids=new Map(), warnings=[];
  const endpoints=new Set(topology.routers.filter(n=>n.kind==="endpoint").map(n=>n.id));
  const key=(link,vc)=>JSON.stringify([link,vc]);
  topology.links.forEach((l,i)=>{
    const vcs=isSingleChannel(l)?[null]:l.vc_ids;
    if(!vcs.length)warnings.push(l.id+" 未配置 VC");
    for(const vc of vcs){
      const ready=l.flow_control==="ready_valid";
      const cap=vc===null?1:l.vc_depths[vc];
      ids.set(key(l.id,vc),queues.length);
      queues.push({link:l,vc,ready,cap,args:[i,cap,Number(source?source===l.from:endpoints.has(l.from)),Number(endpoints.has(l.to)),Number(ready&&l.ready_scope==="shared")]});
    }
  });
  for(const n of topology.routers){
    for(const r of [...(n.vc_mappings||[]),...(n.dependencies||[])]){
      const kind=n.dependencies?.includes(r)?(r.direction==="input_waits_output"?1:2):0;
      const a=ids.get(key(r.from_link,r.in_vc)),b=ids.get(key(r.to_link,r.out_vc));
      rules.push([a,b,kind]);
      if(kind===2)queues[b].response=true;
      if(kind!==1)queues[a].route=true;
    }
  }
  // Explicit mappings override fallback for that input only. Never infer U-turns.
  const singles=queues.map((q,i)=>q.vc===null?i:-1).filter(i=>i>=0);
  for(const a of singles){
    const input=queues[a];
    if(input.args[3]||input.route)continue;
    for(const b of singles){
      const out=queues[b].link;
      if(out.from!==input.link.to||out.to===input.link.from)continue;
      rules.push([a,b,0]);
      input.route=true;
    }
  }
  if(rules.length>65536)throw Error("转换和依赖总数超过 65536");
  if(!queues.some(q=>q.args[2]&&!q.response))warnings.push("没有可注入通道，请选择源端点或连接端点");
  const missing=queues.filter(q=>!q.args[3]&&!q.route);
  if(missing.length)warnings.push(missing.length+" 个路由器输入通道没有转换，收到数据后将阻塞");
  const compiled=compileRoutes(topology,queues);
  const flows=source===directed?planTraffic(topology,queues,rules,ids,key,compiled.programs):[];
  if(compiled.programs.size&&!flows.length)throw Error("自定义程序需要在端点流量中添加数据包并选择按端点流量配置");
  if(flows.length){
    warnings.length=0;
    if(rules.some(r=>r[2]===2))warnings.push("定向包到达目的端点即结束，不自动生成响应包");
  }
  return {queues,rules,warnings,flows,ops:routeInstructions(compiled,queues,flows),states:compiled.states};
}
function simulationCode(core,plan,cycles,period,duration){
  const lines=[core,"","int main() {"];
  for(const [i,q] of plan.queues.entries()){
    lines.push("    // "+i+"  "+q.link.id+"  "+q.link.from+" -> "+q.link.to+"  "+(q.ready?"Valid/Ready":"Credit")+"  VC "+(q.vc??"single"));
    lines.push("    channel("+q.args.join(", ")+");");
  }
  for(const r of plan.rules)lines.push("    relation("+r.join(", ")+");");
  for(const f of plan.flows){
    lines.push("    // "+f.source+" => "+f.destination,"    flow("+f.args.join(", ")+");");
    for(const i of f.path)lines.push("    hop("+i+");");
  }
  for(const op of plan.ops)lines.push("    instruction("+op.join(", ")+");");
  lines.push("    for(int t=0;t<"+cycles+";t++) step("+period+", "+duration+");",
    '    std::printf("cycles=%d injected=%d delivered=%d idle=%d\\n",tick,injected,delivered,idle);',
    '    std::puts("link,vc,used,free,transfers,released,blocked_cycles");');
  plan.queues.forEach((q,i)=>lines.push('    std::printf("'+q.link.id+','+(q.vc??"single")+',%d,%d,%d,%d,%d\\n",'+[0,1,2,3,4].map(k=>"statValue("+i+","+k+")").join(", ")+');'));
  if(plan.flows.length)lines.push('    std::puts("flow,target_packets,injected_packets,delivered_packets");',
    '    for(int i=0;i<nf;i++) std::printf("%d,%d,%d,%d\\n",i,flows[i].target,flowValue(i,0),flowValue(i,1));');
  plan.states.forEach((s,i)=>lines.push('    std::printf("'+s+'=%d\\n",stateValue('+i+'));'));
  return lines.concat("}","").join("\n");
}
(()=>{
  let sim,plan,timer,revision=0,settings;
  const fields=["sim-source","sim-cycles","sim-period","sim-duration"];
  const report=s=>$("sim-status").textContent=s;
  function pause(){
    clearInterval(timer);timer=null;
    $("sim-run").textContent="运行";
  }
  function reset(){
    $("route-state").textContent="";
    pause();revision++;sim=null;blockedLinks.clear();drawWires();
    $("sim-data").replaceChildren();$("sim-code").value="";$("packet-panel").hidden=true;
    for(const id of ["sim-period","sim-duration"])$(id).parentElement.hidden=$("sim-source").value===directed;
    $("sim-stats").textContent="尚未运行";
    report("单通道 Valid/Ready 默认转发到其他单通道链路。涉及 VC 时请双击路由器配置转换。");
  }
  function refresh(){
    reset();
    const s=$("sim-source"),v=s.value;
    s.replaceChildren(new Option("所有端点输出",""),...model.routers.filter(n=>n.kind==="endpoint").map(n=>new Option(n.id,n.id)));
    if(trafficRows(model).length){
      s.prepend(new Option("按端点流量配置",directed));s.value=directed;
    }else if(routerAt(v)?.kind==="endpoint")s.value=v;
    reset();
    if(model.legacy_link_traffic?.length)report("旧版路由器注入规则已保留在 JSON 中，请改用源端点重新配置。");
  }
  window.addEventListener("topology-change",refresh);
  fields.forEach(id=>$(id).oninput=reset);
  $("sim-reset").onclick=reset;
  $("sim-example").onclick=()=>{
    if(!confirm("示例将替换并保存当前拓扑。请先导出需要保留的 JSON。继续？"))return;
    const demo={schema_version:3,routers:[
      {id:"E0",kind:"endpoint",x:.14,y:.5},
      {id:"R0",kind:"router",x:.5,y:.5,vc_mappings:[{from_link:"L0",in_vc:0,to_link:"L1",out_vc:null}]},
      {id:"E1",kind:"endpoint",x:.86,y:.5}
    ],links:[
      {id:"L0",from:"E0",to:"R0",flow_control:"credit",vc_ids:[0],vc_depths:{0:4}},
      {id:"L1",from:"R0",to:"E1",flow_control:"ready_valid",vc_ids:[],vc_depths:{}}
    ]};
    $("sim-source").value="";
    replace(validate(demo));
  };
  function configure(){
    const nums=fields.slice(1).map(id=>{
      if($("sim-source").value===directed&&id!=="sim-cycles")return id==="sim-period"?1:0;
      if(!$(id).checkValidity()||!$(id).value)throw Error("请检查周期参数，仿真周期和注入间隔至少为 1");
      return $(id).valueAsNumber;
    });
    settings=nums;
    plan=buildSimulation(validate(model),$("sim-source").value);
    report(plan.warnings.join("；")||"已加载当前拓扑");
  }
  async function asset(path){
    const response=await fetch(path,{cache:"no-store"});
    if(!response.ok)throw Error("无法加载 "+path);
    return response;
  }
  function show(){
    $("route-state").textContent=plan.states.map((s,i)=>s+" = "+sim.stateValue(i)).join("  ·  ");
    const v=sim.statValue,t=v(-1,0),sent=v(-1,1),done=v(-1,2),idle=v(-1,3);
    $("sim-stats").textContent="周期 "+t+" / "+settings[0]+"　注入 "+sent+"　送达 "+done+"　在途 "+(sent-done)+"　连续无进展 "+idle;
    const rows=document.createDocumentFragment();blockedLinks.clear();
    plan.queues.forEach((q,i)=>{
      const row=document.createElement("tr");
      if(v(i,5)){blockedLinks.add(q.link.id);row.className="stalled";}
      for(const value of [linkLabel(q.link),q.vc??"单通道",v(i,0)+" / "+q.cap,q.ready?(v(i,6)?"Ready":"等待"):v(i,1),v(i,2),v(i,4)]){
        row.insertCell().textContent=value;
      }
      rows.append(row);
    });
    $("sim-data").replaceChildren(rows);drawWires();
    if(plan.flows.length){
      $("packet-panel").hidden=false;$("packet-data").replaceChildren();
      plan.flows.forEach((f,i)=>{
        const row=$("packet-data").insertRow();
        for(const value of [f.source,f.destination,f.args[3],sim.flowValue(i,0),sim.flowValue(i,1)])row.insertCell().textContent=value;
      });
      $("sim-stats").textContent+="（Flit）";
      if(t>=settings[0]&&plan.flows.some((f,i)=>sim.flowValue(i,1)<f.args[3]))plan.warnings.push("尚有数据包未送达，请检查阻塞或增加仿真周期");
    }
    report([...plan.warnings,...(sent>done&&idle>=16?["连续 16 周期以上无传输，可能死锁，请检查红色链路和未配置的转换"]:[])].join("；")||"红色表示上一周期有输入未能释放");
    if(t>=settings[0])pause();
  }
  async function start(single){
    if(timer){pause();if(!single)return;}
    const version=++revision;
    try{
      if(!sim){
        configure();
        const {instance}=await WebAssembly.instantiate(await (await asset("simulator.wasm")).arrayBuffer());
        if(version!==revision)return;
        sim=instance.exports;
        for(const q of plan.queues)if(sim.channel(...q.args)<0)throw Error("通道参数无效");
        for(const r of plan.rules)if(sim.relation(...r)<0)throw Error("依赖参数无效");
        for(const op of plan.ops)if(sim.instruction(...op)<0)throw Error("路由指令超限");
        for(const f of plan.flows){
          if(sim.flow(...f.args)<0)throw Error("流量配置超限");
          for(const i of f.path)if(sim.hop(i)<0)throw Error("路径配置超限");
        }
      }
      if(sim.statValue(-1,0)>=settings[0]){report("仿真已结束，点击重置后可重新运行");return;}
      function advance(){
        const n=Math.min(single?1:Math.ceil(settings[0]/100),settings[0]-sim.statValue(-1,0),Math.max(1,Math.floor(100000/(plan.queues.length+plan.rules.length+1))));
        for(let j=0;j<n;j++)sim.step(settings[1],settings[2]);
        show();
      }
      if(!single){timer=setInterval(advance,80);$("sim-run").textContent="暂停";}
      advance();
    }catch(e){pause();sim=null;report(e.message);}
  }
  $("sim-run").onclick=()=>start(false);
  $("sim-step").onclick=()=>start(true);
  $("sim-generate").onclick=async()=>{
    pause();
    const version=++revision;
    try{
      configure();
      const core=await (await asset("simulator.cpp")).text();
      if(version!==revision)return;
      $("sim-code").value=simulationCode(core,plan,...settings);
      $("sim-preview").showModal();
    }catch(e){report(e.message);}
  };
  $("sim-download").onclick=()=>{
    const a=document.createElement("a");
    a.href=URL.createObjectURL(new Blob([$("sim-code").value],{type:"text/plain"}));
    a.download="topology.cpp";a.click();setTimeout(()=>URL.revokeObjectURL(a.href),1000);
  };
  refresh();
})();
