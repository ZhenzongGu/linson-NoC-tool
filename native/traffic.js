const directed="@traffic";
const portName=(l,v)=>l.id+" / "+(v??"单通道");
function trafficRows(topology){
  return topology.routers.flatMap(l=>(l.traffic||[]).map(t=>({l,t})));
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
