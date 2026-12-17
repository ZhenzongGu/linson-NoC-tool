const directed="@traffic";
const portName=(l,v)=>l.id+" · "+l.from+" → "+l.to+" / "+(v??"单通道");
function trafficRows(topology){
  return topology.links.flatMap(l=>(l.traffic||[]).map(t=>({l,t})));
}
function planTraffic(topology,queues,rules,ids,key){
  const edges=queues.map(()=>[]);
  for(const [a,b,kind] of rules)if(kind===0)edges[a].push(b);
  const flows=[];
  let hops=0;
  for(const {l,t} of trafficRows(topology)){
    if(flows.length>=4096)throw Error("最多支持 4096 条流");
    const start=ids.get(key(l.id,t.source_vc)),end=ids.get(key(t.destination,t.destination_vc));
    const source=portName(l,t.source_vc),destination=portName(queues[end].link,t.destination_vc);
    const prev=new Map([[start,-1]]),todo=[start];
    for(let j=0;j<todo.length&&!prev.has(end);j++){
      const i=todo[j];
      if(queues[i].args[3])continue;
      for(const next of edges[i])if(!prev.has(next)){prev.set(next,i);todo.push(next);}
    }
    if(!prev.has(end))throw Error(source+" 到 "+destination+" 不可达，请检查沿途 VC 转换");
    const path=[];
    for(let i=end;i!==-1;i=prev.get(i))path.push(i);
    hops+=path.length;
    if(hops>262144)throw Error("路径总长度超过 262144");
    flows.push({source,destination,path:path.reverse(),args:[["periodic","random","burst"].indexOf(t.pattern),t.pace,t.burst,t.packets,t.length]});
  }
  if(queues.reduce((n,q)=>n+q.cap,0)>1048576)throw Error("定向仿真缓冲总深度上限为 1048576");
  return flows;
}
(()=>{
  const msg=text=>$("traffic-msg").textContent=text;
  const port=side=>byId($(side+"-port").value);
  function channels(side){
    const l=port(side),s=$(side+"-vc");
    vcChoices(s,l);
    if(!s.disabled)s.selectedIndex=1;
  }
  for(const side of ["src","dst"])$(side+"-port").onchange=()=>channels(side);
  $("pattern").onchange=()=>{
    const p=$("pattern").value;
    $("pace-label").textContent=p==="random"?"每周期概率 (%)":p==="burst"?"突发间空闲周期":"包间隔（周期）";
    $("pace").max=p==="random"?100:1000000;
    $("burst-box").hidden=p!=="burst";
  };
  function draw(){
    const list=$("traffic-list");list.replaceChildren();
    for(const {l,t} of trafficRows(model)){
      const row=list.insertRow();
      const type=t.pattern==="random"?"随机 "+t.pace+"%":t.pattern==="burst"?"突发 "+t.burst+" 包，空闲 "+t.pace+" 周期":"周期 "+t.pace;
      for(const value of [portName(l,t.source_vc),portName(byId(t.destination),t.destination_vc),type,t.packets,t.length])row.insertCell().textContent=value;
      const ops=row.insertCell();
      for(const op of ["载入","删除"]){
        const b=document.createElement("button");b.textContent=op;ops.append(b);
        b.onclick=()=>{
          if(op==="删除"){l.traffic=l.traffic.filter(x=>x!==t);persist();draw();msg("已删除流量");return;}
          for(const [side,id,vc] of [["src",l.id,t.source_vc],["dst",t.destination,t.destination_vc]]){
            $(side+"-port").value=id;channels(side);$(side+"-vc").value=vc??"single";
          }
          $("pattern").value=t.pattern;$("pattern").onchange();
          $("pace").value=t.pace;$("burst-size").value=t.burst;$("packets").value=t.packets;$("packet-size").value=t.length;
          msg("相同源和目的 VC 会更新原记录，更换端口或 VC 可新增。");
        };
      }
    }
  }
  function openTraffic(preferred){
    for(const side of ["src","dst"]){
      const links=model.links.filter(l=>side==="src"||routerAt(l.to).kind==="endpoint");
      const s=$(side+"-port");
      s.replaceChildren(...links.map(l=>new Option(linkLabel(l),l.id)));
      if(side==="src"&&preferred)s.value=preferred;
      channels(side);
    }
    msg(!port("dst")?"请先连接到接收端点。":"同一对源和目的 VC 再次添加会更新配置。");
    draw();$("traffic").showModal();
  }
  $("traffic-open").onclick=()=>openTraffic();
  const button=document.createElement("button");
  button.textContent="配置此端口流量";button.onclick=()=>openTraffic(editingLink.id);
  $("link-status").before(button);
  $("traffic-add").onclick=()=>{
    const l=port("src"),dst=port("dst");
    if(!l||!dst||!$("src-vc").value||!$("dst-vc").value)return msg("请先配置并选择源和目的通道。");
    const t={source_vc:selectedChannel($("src-vc")),destination:dst.id,destination_vc:selectedChannel($("dst-vc")),
      pattern:$("pattern").value,pace:$("pace").valueAsNumber,burst:$("pattern").value==="burst"?$("burst-size").valueAsNumber:1,
      packets:$("packets").valueAsNumber,length:$("packet-size").valueAsNumber};
    if(!validTraffic(l,t,new Map([[dst.id,dst]]),model.routers))return msg("请输入正整数，随机概率最高 100%，包长最高 4096，其余最高 1000000。");
    const rows=l.traffic??=[];
    const old=rows.find(r=>r.source_vc===t.source_vc&&r.destination===t.destination&&r.destination_vc===t.destination_vc);
    if(old)Object.assign(old,t);else rows.push(t);
    persist();draw();msg(old?"已更新流量":"已添加流量");
  };
})();
