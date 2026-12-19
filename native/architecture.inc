(()=>{
 const entry=document.createElement("button");$("program-open").before(entry);
 function sync(){
   const r=routerAt(selected),active=r?.architecture?.enabled;
   entry.hidden=r?.kind!=="router";
   entry.textContent="内部结构 · "+(active?"自定义":"默认");
   $("program-open").disabled=!!active;$("edit-mappings").disabled=!!active;
 }
 window.addEventListener("node-selection",sync);sync();
 const dialog=document.createElement("dialog");
 dialog.id="arch";document.body.append(dialog);
 dialog.innerHTML=`<style>
 #arch{width:min(1360px,97vw)}#arch .work{display:grid;grid-template-columns:130px minmax(0,1fr) 220px;gap:10px;padding:12px}
 #arch .palette,#arch .props{display:flex;flex-direction:column;gap:8px;min-width:0}
 #arch .sheet{overflow:auto;border:1px solid var(--line);border-radius:8px;max-height:60vh}
 #arch-paper{position:relative;width:1480px;height:900px;background:radial-gradient(#b8c9da 1px,transparent 1px) 0 0/16px 16px #f8fbfe}
 #arch-paper svg{position:absolute;inset:0}
 #arch .part{position:absolute;width:112px;height:58px;padding:3px;touch-action:none;cursor:move;font-size:13px;border:2px solid #5885b1;background:#eaf4ff}
 #arch .part small{display:block;overflow:hidden;text-overflow:ellipsis;white-space:nowrap}
 #arch .storage{background:#ddf5ee;border-color:#298572}
 #arch .logic{background:#fff3da;border-color:#b0873e}
 #arch .picked{outline:3px solid #173c61;outline-offset:3px}
 #arch .props select,#arch .props input{width:100%}
 #arch .foot{display:flex;align-items:center;justify-content:space-between;padding:12px;gap:10px}
 #arch .foot button{white-space:nowrap}
 @media(max-width:800px){#arch .work{grid-template-columns:1fr}#arch .palette{flex-direction:row;flex-wrap:wrap}#arch .sheet{height:40vh}}
 </style><div class="bar"><h2 id="arch-title"></h2><button id="arch-cancel">取消</button></div>
 <div class="actions" style="padding:10px"><select id="arch-mode"><option value="default">默认路由器</option><option value="custom">自定义内部结构</option></select>
 <button id="arch-before">先缓存再拆分</button><button id="arch-after">先拆分再缓存</button><button id="arch-clear">清空草稿</button></div>
 <div class="work"><div class="palette" id="arch-palette"><b>添加组件</b></div>
 <div class="sheet"><div id="arch-paper"></div></div>
 <div class="props" id="arch-props"></div></div>
 <div class="foot"><span class="hint" id="arch-msg" role="status"></span><button class="primary" id="arch-save">保存结构</button></div>`;
 const types=["Input","Output","FIFO","Register","DEMUX","MUX","Arbiter"];
 const help=["绑定外部输入链路的一个 VC。","绑定外部输出链路的一个 VC。","严格先进先出，每周期最多入队、出队各一次。","单槽寄存器，满时下一周期才可再写入。","按目的端点及 VC 选择可达路径，不复制数据，不额外缓存。","按输入连线添加顺序固定优先，内含一个输出寄存槽。","轮询可发送的输入，成功后轮换，内含一个输出寄存槽。"];
 let node,g,pick=-1,from=-1;
 const paper=$("arch-paper"),props=$("arch-props"),mode=$("arch-mode");
 const msg=s=>$("arch-msg").textContent=s;
 const name=i=>"#"+(i+1)+" "+g.parts[i].type;
 function channels(type){
   return model.links.filter(l=>(type==="Input"?l.to:l.from)===node.id).flatMap(l=>(isSingleChannel(l)?[null]:l.vc_ids).map(vc=>({link:l.id,vc})));
 }
 const label=p=>p.link?p.link+" / "+(p.vc??"单通道"):"未绑定";
 function button(parent,s,fn){const b=document.createElement("button");b.textContent=s;b.onclick=fn;parent.append(b);return b;}
 function lines(){
   const svg=paper.querySelector("svg");svg.querySelectorAll("path.edge").forEach(e=>e.remove());
   for(const [a,b] of g.wires){
     const x=g.parts[a].x+112,y=g.parts[a].y+29,u=g.parts[b].x,v=g.parts[b].y+29;
     const path=document.createElementNS(svg.namespaceURI,"path");path.setAttribute("class","edge");
     path.setAttribute("d","M"+x+" "+y+" C"+(x+55)+" "+y+" "+(u-55)+" "+v+" "+u+" "+v);
     path.setAttribute("stroke",a===pick||b===pick?"#12675b":"#7795ae");path.setAttribute("stroke-width","2");path.setAttribute("fill","none");path.setAttribute("marker-end","url(#arch-arrow)");svg.append(path);
   }
 }
 function draw(){
   paper.innerHTML='<svg width="1480" height="900"><defs><marker id="arch-arrow" refX="5" refY="3" markerWidth="6" markerHeight="6" orient="auto"><path d="M0 0 L6 3 L0 6Z" fill="#12675b"/></marker></defs></svg>';
   lines();props.replaceChildren();
   g.parts.forEach((p,i)=>{
     const b=button(paper,name(i),()=>{
       if(moved)return;
       if(from>=0&&from!==i&&!g.wires.some(w=>w[0]===from&&w[1]===i)){g.wires.push([from,i]);mode.value="custom";}
       pick=i;from=-1;draw();
     });
     b.className="part "+(i===pick?"picked ":"")+(["FIFO","Register"].includes(p.type)?"storage":types.indexOf(p.type)>3?"logic":"");
     const small=document.createElement("small");small.textContent=types.indexOf(p.type)<2?label(p):p.type==="FIFO"?"深度 "+p.depth:({Register:"1 Flit",DEMUX:"目的选路",MUX:"固定优先",Arbiter:"轮询"})[p.type];b.append(small);
     const place=()=>{b.style.left=p.x+"px";b.style.top=p.y+"px";};place();
     let d,moved=false;
     b.onpointerdown=e=>{moved=false;d=[e.clientX-p.x,e.clientY-p.y];b.setPointerCapture(e.pointerId);};
     b.onpointermove=e=>{if(!d||(!moved&&Math.hypot(e.clientX-d[0]-p.x,e.clientY-d[1]-p.y)<4))return;
       moved=true;p.x=Math.min(1360,Math.max(4,e.clientX-d[0]));p.y=Math.min(835,Math.max(4,e.clientY-d[1]));place();lines();};
     b.onlostpointercapture=()=>d=null;
   });
   msg(from>=0?"点击目标组件完成连接。":"拖动组件布局，选中后点击「从这里连线」。自定义模式使用定向端点流量，替代该节点的路由程序及转换表。");
   const p=g.parts[pick];if(!p){props.textContent="选择组件编辑属性。两个模板使用第一条输入通道及最多 10 条输出通道。";return;}
   const title=document.createElement("b");title.textContent=name(pick);props.append(title);
   const hint=document.createElement("p");hint.className="hint";hint.textContent=help[types.indexOf(p.type)];props.append(hint);
   if(["Input","Output"].includes(p.type)){
     const s=document.createElement("select"),list=channels(p.type);s.add(new Option("选择通道",""));
     list.forEach((v,i)=>s.add(new Option(label(v),i)));s.selectedIndex=1+list.findIndex(v=>v.link===p.link&&v.vc===p.vc);
     s.onchange=()=>{if(s.value!=="")Object.assign(p,list[s.value]);else delete p.link;draw();};props.append(s);
   }
   if(p.type==="FIFO"){
     const input=document.createElement("input");input.type="number";input.min=1;input.max=4096;input.value=p.depth;
     input.oninput=()=>{p.depth=input.valueAsNumber;paper.querySelector(".picked small").textContent="深度 "+input.value;};props.append("深度（Flit）",input);
   }
   if(p.type!=="Output")button(props,from<0?"从这里连线":"取消连线",()=>{from=from<0?pick:-1;draw();});
   for(const w of g.wires)if(w.includes(pick))button(props,"断开 #"+(w[0]+1)+" → #"+(w[1]+1),()=>{g.wires=g.wires.filter(v=>v!==w);draw();});
   button(props,"删除组件",()=>{g.parts.splice(pick,1);g.wires=g.wires.filter(w=>!w.includes(pick)).map(w=>w.map(i=>i>pick?i-1:i));pick=from=-1;draw();}).className="danger";
 }
 function add(type,x,y,port){
   const i=g.parts.length;g.parts.push({type,x,y,depth:4,...port});return i;
 }
 for(const type of types)button($("arch-palette"),type,()=>{
   if(g.parts.length>=64)return msg("每个节点最多 64 个组件");
   const i=g.parts.length;
   const port=channels(type).find(v=>!g.parts.some(p=>p.type===type&&p.link===v.link&&p.vc===v.vc));
   pick=add(type,24+i%5*144,24+Math.floor(i/5)*66,types.indexOf(type)<2?port:null);
   from=-1;mode.value="custom";draw();paper.querySelector(".picked").scrollIntoView({block:"nearest",inline:"nearest"});
 });
 function clear(){
   if(g.parts.length&&!confirm("替换当前内部结构草稿？"))return false;
   g={parts:[],wires:[]};pick=from=-1;mode.value="custom";draw();return true;
 }
 $("arch-clear").onclick=clear;
 for(const before of [true,false])$(before?"arch-before":"arch-after").onclick=()=>{
   const ins=channels("Input"),outs=channels("Output").slice(0,10);
   if(!ins.length||outs.length<2)return msg("模板需要至少一个输入通道和两个输出通道，请先配置链路。");
   if(!clear())return;
   const y=32+(outs.length-1)*40;
   let prev=add("Input",16,y,ins[0]);
   const chain=(i,type,x,y,v)=>{const j=add(type,x,y,v);g.wires.push([i,j]);return j;};
   if(before)prev=chain(prev,"FIFO",176,y);
   const split=chain(prev,"DEMUX",before?336:176,y);
   outs.forEach((v,i)=>{const h=32+i*80;chain(before?split:chain(split,"FIFO",336,h),"Output",496,h,v);});
   pick=0;draw();paper.parentElement.scrollTo(0,0);
 };
 entry.onclick=()=>{
   node=routerAt(selected);g=JSON.parse(JSON.stringify(node.architecture||{parts:[],wires:[]}));
   mode.value=g.enabled?"custom":"default";pick=from=-1;$("arch-title").textContent=node.id+" 内部结构";draw();dialog.showModal();
 };
 $("arch-cancel").onclick=()=>dialog.close();
 $("arch-save").onclick=async()=>{
   g.enabled=mode.value==="custom";
   const target=node,copy=JSON.parse(JSON.stringify(g));
   try{
     if(copy.enabled)await request("/check",{model,id:target.id,graph:copy});
     if(node!==target||!dialog.open)return;
     target.architecture=copy;persist();renderDetails();dialog.close();say("已保存 "+target.id+" 内部结构");
   }catch(e){msg(e.message);}
 };
})();
