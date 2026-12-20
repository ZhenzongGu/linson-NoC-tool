(()=>{
  let sim,plan,timer,revision=0,settings;
  let watch=-1,snapshot,inspectVersion=0;
  const viewer=$("fifo-view"),picker=$("fifo-name");
  function queueName(q){return q.internal?q.link:linkLabel(byId(q.link))+" / "+(q.vc===null?"单通道":"VC "+q.vc);}
  function drawBuffer(){
    const items=$("fifo-items"),q=plan.queues[watch],t=snapshot.stats[0][0];
    items.replaceChildren();
    $("fifo-step").disabled=t>=settings[0];
    const raw=snapshot.buffers[watch]||[];
    $("fifo-summary").textContent="周期 "+t+"　占用 "+snapshot.stats[watch+1][0]+" / "+q.cap+" Flit";
    const link=q.internal?null:byId(q.link);
    if(link?.flow_control==="credit")$("fifo-summary").textContent+=" · 下游总深度 "+creditDepth(link)+" Flit";
    $("fifo-hint").textContent=plan.flows.length?"按队头到队尾排列。F 为流编号，P 为流内包编号，均从 1 开始。":"全局注入为单 Flit，不指定目的端点或 Flag。";
    if(!raw.length){
      const cell=items.insertRow().insertCell();cell.colSpan=6;
      cell.textContent=snapshot.traceable?"队列为空":"总缓冲深度超过 1048576，无法追踪内容";return;
    }
    const rows=document.createDocumentFragment();
    for(let j=0;j<raw.length;j+=2){
      const id=raw[j],seq=raw[j+1],f=plan.flows[id],len=f?.length||1;
      const row=document.createElement("tr");
      const location=j===0?(raw.length===2?"队头 / 队尾":"队头"):j===raw.length-2?"队尾":j/2+1;
      const packet=(f?"F"+(id+1)+" · ":"")+"P"+(Math.floor(seq/len)+1);
      const src=f?f.origin:queueName(plan.queues[id]);
      for(const value of [location,packet,src,f?.destination??"—",f?.flag??"—",(seq%len+1)+" / "+len])row.insertCell().textContent=value;
      rows.append(row);
    }
    items.append(rows);items.closest(".mapping-records").scrollTop=0;
  }
  async function inspect(i){
    $("fifo-error").textContent="";
    $("fifo-config").hidden=true;
    if(!sim)return;
    pause();watch=i;const ver=++inspectVersion;
    if(!viewer.open)viewer.showModal();
    picker.textContent=queueName(plan.queues[i]);$("fifo-step").disabled=true;
    $("fifo-summary").textContent="正在读取…";$("fifo-items").replaceChildren();
    while(busy&&ver===inspectVersion)await new Promise(resolve=>setTimeout(resolve,25));
    if(ver!==inspectVersion||!sim)return;
    try{
      if(sim.statValue(-1,0)<settings[0]){
        const data=await request("/run",{session:sim.id,inspect:true,watch:i});
        if(ver!==inspectVersion)return;
        snapshot=data;
      }
      drawBuffer();
    }catch(e){$("fifo-summary").textContent=e.message;}
  }
  viewer.onclose=()=>{watch=-1;inspectVersion++;};
  $("fifo-step").onclick=()=>{if(!busy)start(true);};
  window.bufferView={
    empty(name,depth,save,link){
      const locked=link?.flow_control==="credit",input=$("fifo-depth");
      const warn=()=>{$("fifo-error").textContent="不能直接修改 Credit 下游深度。请双击链路 "+link.id+"，在 VC 表中调整各通道深度。";};
      $("fifo-error").textContent="";
      input.readOnly=locked;
      input.onkeydown=locked?e=>{if(e.key.length===1||["Backspace","Delete","ArrowUp","ArrowDown"].includes(e.key))warn();}:null;
      input.onpaste=locked?warn:null;
      input.onclick=locked?warn:null;
      $("fifo-config").querySelector("button").hidden=locked;
      $("fifo-config").hidden=!save;
      $("fifo-depth").value=depth;
      $("fifo-config").onsubmit=e=>{
        e.preventDefault();if(locked){warn();return;}save(input.valueAsNumber);viewer.close();
      };
      picker.textContent=name;
      $("fifo-summary").textContent="尚未仿真 · 占用 0 / "+depth+" Flit";
      if(locked)$("fifo-summary").textContent+=" · "+link.id+" 下游总深度 "+creditDepth(link)+" Flit（只读）";
      $("fifo-items").replaceChildren();
      $("fifo-hint").textContent="队列为空。运行或单步后可查看实际数据。";
      $("fifo-step").disabled=true;viewer.showModal();
    },
    active:()=>!!sim,pause,inspect,
    find:(p,id,index)=>plan.queues.findIndex(q=>p.type==="Input"?
      !q.internal&&q.link===p.link&&q.vc===p.vc:
      q.internal===id&&q.link===id+" / "+p.type+" #"+(index+1))
  };
  const fields=["sim-source","sim-cycles","sim-period","sim-duration"];
  const report=s=>$("sim-status").textContent=s;
  const info=document.createElement("div");
  info.id="load-info";$("details").prepend(info);
  let loads=new Map();
  function paintLoad(){
    const focus=loads.get(selected);
    info.hidden=!focus;info.replaceChildren();
    if(focus){
      const title=document.createElement("strong");
      title.textContent="输入缓冲 "+focus.label+" · "+focus.used+" / "+focus.cap+" Flit";
      info.append(title);
    }
    for(const el of $("nodes").children){
      const a=loads.get(el.dataset.router);
      if(!a){delete el.dataset.load;continue;}
      el.dataset.load=a.label;
      el.style.setProperty("--load",!a.cap?"#879ab1":a.ratio>=.8?"#c83528":a.ratio>=.5?"#d97706":"#27aa81");
    }
  }
  window.addEventListener("node-selection",paintLoad);
  function updateLoad(v,t){
    loads=new Map(model.routers.filter(n=>n.kind==="router").map(n=>[n.id,{used:0,cap:0,blocked:0,sent:0,ports:new Set(),items:[]}]));
    plan.queues.forEach((q,i)=>{
      const link=q.internal?{id:q.link,to:q.internal}:byId(q.link),a=loads.get(link.to),b=loads.get(link.from);
      if(a){
        a.used+=v(i,0);a.cap+=q.cap;a.blocked+=v(i,5);
      }
      if(b){b.ports.add(link.id);b.sent+=v(i,2);}
    });
    const list=$("router-load");list.replaceChildren();
    for(const [id,a] of loads){
      a.ratio=a.cap?a.used/a.cap:0;
      a.label=a.cap?Math.floor(a.ratio*100)+"%":"—";
      const row=list.insertRow();row.insertCell().textContent=id;
      const cell=row.insertCell();
      if(a.cap){
        const meter=document.createElement("meter");meter.low=.5;meter.high=.8;meter.optimum=0;meter.value=a.ratio;cell.append(meter);
      }
      cell.append(a.label);
      for(const text of [a.cap?a.used+" / "+a.cap:"—",a.blocked,a.sent,a.ports.size&&t?(100*a.sent/t/a.ports.size).toFixed(1)+"%":"—"])row.insertCell().textContent=text;
    }
    $("load-panel").hidden=!loads.size;paintLoad();
  }
  function pause(){
    clearTimeout(timer);timer=null;
    $("sim-run").textContent="运行";
  }
  function reset(){
    $("dump-status").textContent="";
    watch=-1;snapshot=null;inspectVersion++;viewer.close();
    loads.clear();$("load-panel").hidden=true;paintLoad();
    $("route-state").textContent="";
    if(sim)request("/close",{session:sim.id}).catch(()=>{});
    pause();revision++;sim=null;blockedLinks.clear();drawWires();
    $("sim-data").replaceChildren();$("packet-panel").hidden=true;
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
  }
  function show(){
    $("route-state").textContent=plan.states.map((s,i)=>s+" = "+sim.stateValue(i)).join("  ·  ");
    const v=sim.statValue,t=v(-1,0),sent=v(-1,1),done=v(-1,2),idle=v(-1,3);
    $("sim-stats").textContent="周期 "+t+" / "+settings[0]+"　注入 "+sent+" Flit　送达 "+done+" Flit　在途 "+(sent-done)+" Flit　连续无进展 "+idle+" 周期";
    const rows=document.createDocumentFragment();blockedLinks.clear();
    const held=new Set();
    plan.queues.forEach((q,i)=>{
      if(v(i,7))held.add(byId(q.link).to);
      const row=document.createElement("tr");
      if(v(i,5)){blockedLinks.add(q.link);row.className="stalled";}
      for(const value of [q.internal?q.link:linkLabel(byId(q.link)),q.internal?"内部":q.vc??"单通道",v(i,0)+" / "+q.cap,q.internal?"空余 "+v(i,1):q.ready?(v(i,6)?"Ready":"等待"):v(i,1),v(i,2),v(i,4)]){
        row.insertCell().textContent=value;
      }
      if(!q.internal)rows.append(row);
    });
    $("sim-data").replaceChildren(rows);updateLoad(v,t);drawWires();
    if(plan.flows.length){
      $("packet-panel").hidden=false;$("packet-data").replaceChildren();
      plan.flows.forEach((f,i)=>{
        const row=$("packet-data").insertRow();
        for(const value of [f.source,f.destination,f.args[3],sim.flowValue(i,0),sim.flowValue(i,1)])row.insertCell().textContent=value;
      });
      if(t>=settings[0]&&plan.flows.some((f,i)=>sim.flowValue(i,1)<f.args[3]))plan.warnings.push("尚有数据包未送达，请检查阻塞或增加仿真周期");
    }
    report([...plan.warnings,...(held.size?["接收策略暂停消费："+[...held].join("、")]:[]),...(sent>done&&idle>=16&&!held.size?["连续 16 周期以上无传输，可能死锁，请检查红色链路和未配置的转换"]:[])].join("；")||"红色表示上一周期有输入未能释放");
    if(t>=settings[0])pause();
  }
