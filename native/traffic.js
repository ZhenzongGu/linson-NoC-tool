function flowFields(t){
  return t.fields??(t.flag_program!==undefined?{flag:t.flag_program}:t.flag!==undefined?{flag:t.flag}:{});
}
function fieldSummary(fields){
  return Object.entries(fields||{}).map(([k,v])=>k+"="+(typeof v==="string"?"程序":v)).join(" · ")||"—";
}
const directed="@traffic";
const portName=(l,v)=>l.id+" / "+(v??"单通道");
function trafficRows(topology){
  return topology.routers.flatMap(l=>(l.traffic||[]).map(t=>({l,t})));
}
(()=>{
  const msg=text=>$("traffic-msg").textContent=text;
  const fieldKey=t=>JSON.stringify(Object.entries(flowFields(t)).sort(([a],[b])=>a.localeCompare(b)));
  const fieldRows=$("field-rows");
  function appendField(name="",value=0){
    if(fieldRows.children.length>=8)return msg("每条流最多 8 个自定义变量");
    const row=document.createElement("div");
    row.style.cssText="display:flex;gap:6px;align-items:start;flex-wrap:wrap;margin:8px 0";
    row.innerHTML='<input aria-label="变量名" maxlength="32" placeholder="变量名" style="width:8em"><select aria-label="赋值方式"><option>固定值</option><option>程序</option></select><input aria-label="变量值" type="number" min="0" max="2147483647" required style="flex:1;min-width:7em"><button>删除</button><textarea aria-label="变量程序" spellcheck="false" rows="3" maxlength="4096" style="width:100%;padding:10px;color:white;background:#10283b;font-family:monospace"></textarea>';
    const [key,mode,num,del,code]=row.children;
    key.value=name;mode.selectedIndex=typeof value==="string"?1:0;
    num.value=mode.selectedIndex?0:value;
    code.value=mode.selectedIndex?value:"if (pkt.id % 2 == 1) return 1;\nreturn 0;";
    mode.onchange=()=>{num.hidden=!!mode.selectedIndex;code.hidden=!mode.selectedIndex;};
    mode.onchange();del.onclick=()=>row.remove();fieldRows.append(row);
    if(!name)key.focus();
  }
  $("field-add").onclick=()=>appendField();
  function loadFields(t){
    fieldRows.replaceChildren();
    for(const [k,v] of Object.entries(flowFields(t)))appendField(k,v);
  }
  function readFields(){
    const fields=Object.create(null);
    for(const row of fieldRows.children){
      const [key,mode,num,,code]=row.children,name=key.value.trim();
      if(!validFieldName(name))throw Error("变量名无效。请用英文、数字和下划线，不可用数字开头或使用 id、src、dst、length。");
      if(Object.hasOwn(fields,name))throw Error("变量名重复："+name);
      if(mode.selectedIndex?!code.value.trim():!num.checkValidity())throw Error("请检查 "+name+" 的变量值或程序。");
      fields[name]=mode.selectedIndex?code.value.trim():num.valueAsNumber;
    }
    return fields;
  }
  let editing=null;
  function selectFlow(t){
    editing=t;$("traffic-add").textContent=t?"保存修改":"添加流量";
    cancel.hidden=!t;
  }
  const cancel=document.createElement("button");
  cancel.textContent="改为新增";cancel.hidden=true;cancel.onclick=()=>{selectFlow(null);draw()};
  $("traffic-add").after(cancel);
  $("src-port").addEventListener("change",()=>selectFlow(null));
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
      for(const value of [portName(l,t.source_vc),portName(routerAt(t.destination),t.destination_vc),fieldSummary(flowFields(t)),type,t.packets,t.length])row.insertCell().textContent=value;
      row.cells[2].style.whiteSpace="normal";row.cells[2].title=JSON.stringify(flowFields(t));
      const ops=row.insertCell();
      row.ondblclick=e=>{if(!e.target.closest("button"))ops.firstChild.click();};
      if(editing===t)row.style.background="#d9f5ed";
      for(const op of ["编辑","删除"]){
        const b=document.createElement("button");b.textContent=op;ops.append(b);
        b.onclick=()=>{
          if(op==="删除"){if(editing===t)selectFlow(null);l.traffic=l.traffic.filter(x=>x!==t);persist();draw();msg("已删除流量");return;}
          for(const [side,id,vc] of [["src",l.id,t.source_vc],["dst",t.destination,t.destination_vc]]){
            $(side+"-port").value=id;channels(side);$(side+"-vc").value=vc??"single";
          }
          selectFlow(t);loadFields(t);$("pattern").value=t.pattern;$("pattern").onchange();
          $("pace").value=t.pace;$("burst-size").value=t.burst;$("packets").value=t.packets;$("packet-size").value=t.length;
          draw();$("packets").focus();msg("保存修改会更新当前记录。要复制为另一条流，请点击「改为新增」。");
        };
      }
    }
  }
  function openTraffic(preferred){
    selectFlow(null);loadFields({});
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
    msg(!port("dst")?"请先连接到接收端点。":"源、目的端点及 VC 和自定义变量 全部相同时会更新原记录。");
    draw();$("traffic").showModal();
  }
  $("traffic-open").onclick=()=>openTraffic(routerAt(selected)?.kind==="endpoint"?selected:null);
  $("traffic-add").onclick=async()=>{
    const l=port("src"),dst=port("dst");
    if(!l||!dst||!$("src-vc").value||!$("dst-vc").value)return msg("请先配置并选择源和目的通道。");
    const t={source_vc:selectedChannel($("src-vc")),destination:dst.id,destination_vc:selectedChannel($("dst-vc")),
      pattern:$("pattern").value,pace:$("pace").valueAsNumber,burst:$("pattern").value==="burst"?$("burst-size").valueAsNumber:1,
      packets:$("packets").valueAsNumber,length:$("packet-size").valueAsNumber};
    const entry=editing;
    try{
      t.fields=readFields();
      if(Object.keys(t.fields).length)await request("/check",{checkFields:t.fields});
      if(!$("traffic").open||port("src")!==l||entry!==editing||fieldKey(t)!==fieldKey({fields:readFields()}))return;
    }catch(e){return msg(e.message);}
    if(!validEndpointFlow(l,t,model))return msg("请输入正整数，随机概率最高 100%，包长最高 4096，其余最高 1000000。");
    const rows=l.traffic??=[];
    const match=rows.find(r=>fieldKey(r)===fieldKey(t)&&r.source_vc===t.source_vc&&r.destination===t.destination&&r.destination_vc===t.destination_vc);
    if(entry&&match&&entry!==match)return msg("已存在相同端点、VC 和自定义变量的流量。");
    const old=entry||match;
    if(old){delete old.flag;delete old.flag_program;Object.assign(old,t);}else rows.push(t);
    selectFlow(null);
    persist();draw();msg(old?"已更新流量":"已添加流量");
  };
})();
