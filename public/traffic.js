const directed="@traffic";
const portName=(l,v)=>l.id+" / "+(v??"单通道");
function trafficRows(topology){
  return topology.routers.flatMap(l=>(l.traffic||[]).map(t=>({l,t})));
}
function routeIssue(topology,queues,visited,t){
  // Work backwards from the target to find the closest reachable frontier.
  const routers=new Set(topology.routers.filter(n=>n.kind!=="endpoint").map(n=>n.id));
  const dist=new Map([[t.destination,0]]),todo=[t.destination];
  for(let j=0;j<todo.length;j++){
    for(const l of topology.links){
      if(l.to!==todo[j]||!routers.has(l.from)||dist.has(l.from))continue;
      dist.set(l.from,dist.get(l.to)+1);todo.push(l.from);
    }
  }
  const seen=[...visited.keys()].map(i=>queues[i]);
  const candidates=seen.filter(q=>routers.has(q.link.to)&&dist.has(q.link.to));
  candidates.sort((a,b)=>dist.get(a.link.to)-dist.get(b.link.to));
  const at=candidates[0];
  if(!at){
    const last=seen.find(q=>q.link.to===t.destination)||seen.at(-1);
    if(!last)return "源端点没有匹配的输出通道";
    return last.link.to===t.destination?last.link.id+" 到达目的端点，但目的 VC 不匹配":
      "已到达 "+last.link.to+"（"+last.link.id+"），请检查通往 "+t.destination+" 的有向链路及源 VC";
  }
  const node=at.link.to;
  const outs=topology.links.filter(l=>l.from===node&&dist.get(l.to)===dist.get(node)-1);
  const hint=outs.map(l=>{
    const vcs=isSingleChannel(l)?[null]:l.vc_ids;
    const reason=!vcs.length?"缺少 VC":l.to===t.destination&&!vcs.includes(t.destination_vc)?"目的 VC 不匹配":
      l.to===at.link.from?"需显式配置回转":"检查转换";
    return l.id+"（至 "+l.to+"，"+reason+"）";
  });
  return "请检查 "+node+" 的输入 "+portName(at.link,at.vc)+" 与输出 "+hint.join("、");
}
function planTraffic(topology,queues,rules,ids,key,programs){
  const edges=queues.map(()=>[]);
  for(const [a,b,kind] of rules)if(kind===0)edges[a].push(b);
  const reverse=queues.map(()=>[]);
  let total=0,nextCount=0;
  if(programs.size)queues.forEach((q,i)=>{
    const p=programs.get(q.link.to);
    if(p)edges[i]=[...p.outputs];
    total+=edges[i].length;
    if(total>262144)throw Error("程序候选路径过多");
    for(const j of edges[i])reverse[j].push(i);
  });
  const flows=[];
  let hops=0;
  for(const {l,t} of trafficRows(topology)){
    if(flows.length>=4096)throw Error("最多支持 4096 条流");
    const source=portName(l,t.source_vc),destination=portName({id:t.destination},t.destination_vc);
    const todo=[],prev=new Map();
    queues.forEach((q,i)=>{
      if(q.link.from===l.id&&q.vc===t.source_vc){todo.push(i);prev.set(i,-1);}
    });
    let end=-1;
    for(let j=0;j<todo.length;j++){
      const i=todo[j],q=queues[i];
      if(q.link.to===t.destination&&q.vc===t.destination_vc){end=i;break;}
      if(q.args[3])continue;
      for(const next of edges[i])if(!prev.has(next)){prev.set(next,i);todo.push(next);}
    }
    if(end<0)throw Error(source+" 到 "+destination+" 不可达。"+routeIssue(topology,queues,prev,t));
    const path=[];
    for(let i=end;i!==-1;i=prev.get(i))path.push(i);
    hops+=path.length;
    if(hops>262144)throw Error("路径总长度超过 262144");
    const next=[];
    if(programs.size){
      const seen=new Set(),work=[];
      queues.forEach((q,i)=>{
        if(q.link.to===t.destination&&q.vc===t.destination_vc){work.push(i);seen.add(i);next.push([i,-2]);}
      });
      for(let j=0;j<work.length;j++)for(const i of reverse[work[j]])if(!seen.has(i)){
        seen.add(i);work.push(i);
        if(!programs.has(queues[i].link.to))next.push([i,work[j]]);
      }
      nextCount+=next.length;
      if(nextCount>262144)throw Error("默认下一跳表过大");
    }
    flows.push({source:source+" · Flag "+(t.flag??0),destination,flag:t.flag??0,src:l.id,dst:t.destination,next,path:path.reverse(),args:[["periodic","random","burst"].indexOf(t.pattern),t.pace,t.burst,t.packets,t.length]});
  }
  if(queues.reduce((n,q)=>n+q.cap,0)>1048576)throw Error("定向仿真缓冲总深度上限为 1048576");
  return flows;
}
(()=>{
  const msg=text=>$("traffic-msg").textContent=text;
  const port=side=>routerAt($(side+"-port").value);
  function channels(side){
    const l=port(side),s=$(side+"-vc");
    const vcs=l?endpointVCs(model,l.id,side==="src"):[];
    s.replaceChildren(...vcs.map(v=>new Option(v??"单通道",v??"single")));
    s.disabled=!vcs.length;
    if(!vcs.length)s.add(new Option("暂无通道",""));
    if(side==="src")draw();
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
      if(l!==port("src"))continue;
      const row=list.insertRow();
      const type=t.pattern==="random"?"随机 "+t.pace+"%":t.pattern==="burst"?"突发 "+t.burst+" 包，空闲 "+t.pace+" 周期":"周期 "+t.pace;
      for(const value of [portName(l,t.source_vc),portName(routerAt(t.destination),t.destination_vc),t.flag??0,type,t.packets,t.length])row.insertCell().textContent=value;
      const ops=row.insertCell();
      for(const op of ["载入","删除"]){
        const b=document.createElement("button");b.textContent=op;ops.append(b);
        b.onclick=()=>{
          if(op==="删除"){l.traffic=l.traffic.filter(x=>x!==t);persist();draw();msg("已删除流量");return;}
          for(const [side,id,vc] of [["src",l.id,t.source_vc],["dst",t.destination,t.destination_vc]]){
            $(side+"-port").value=id;channels(side);$(side+"-vc").value=vc??"single";
          }
          $("flag").value=t.flag??0;$("pattern").value=t.pattern;$("pattern").onchange();
          $("pace").value=t.pace;$("burst-size").value=t.burst;$("packets").value=t.packets;$("packet-size").value=t.length;
          msg("更换端点、VC 或 Flag 可新增流量，否则更新原记录。");
        };
      }
    }
  }
  function openTraffic(preferred){
    for(const side of ["src","dst"]){
      const links=model.routers.filter(n=>n.kind==="endpoint");
      const s=$(side+"-port");
      s.replaceChildren(...links.map(l=>new Option(l.id,l.id)));
      if(side==="src"&&preferred)s.value=preferred;
      else if(side==="dst"){
        const other=links.find(n=>n!==port("src")&&endpointVCs(model,n.id,false).length);
        if(other)s.value=other.id;
      }
      channels(side);
    }
    msg(!port("dst")?"请先连接到接收端点。":"源、目的端点及 VC 和 Flag 全部相同时会更新原记录。");
    draw();$("traffic").showModal();
  }
  $("traffic-open").onclick=()=>openTraffic(routerAt(selected)?.kind==="endpoint"?selected:null);
  $("endpoint-flow").onclick=()=>openTraffic(selected);
  $("traffic-add").onclick=()=>{
    const l=port("src"),dst=port("dst");
    if(!l||!dst||!$("src-vc").value||!$("dst-vc").value)return msg("请先配置并选择源和目的通道。");
    const t={source_vc:selectedChannel($("src-vc")),destination:dst.id,destination_vc:selectedChannel($("dst-vc")),
      pattern:$("pattern").value,pace:$("pace").valueAsNumber,burst:$("pattern").value==="burst"?$("burst-size").valueAsNumber:1,
      flag:$("flag").valueAsNumber,packets:$("packets").valueAsNumber,length:$("packet-size").valueAsNumber};
    if(!int(t.flag,0,255))return msg("Flag 须为 0–255 的整数");
    if(!validEndpointFlow(l,t,model))return msg("请输入正整数，随机概率最高 100%，包长最高 4096，其余最高 1000000。");
    const rows=l.traffic??=[];
    const old=rows.find(r=>(r.flag??0)===t.flag&&r.source_vc===t.source_vc&&r.destination===t.destination&&r.destination_vc===t.destination_vc);
    if(old)Object.assign(old,t);else rows.push(t);
    persist();draw();msg(old?"已更新流量":"已添加流量");
  };
})();
