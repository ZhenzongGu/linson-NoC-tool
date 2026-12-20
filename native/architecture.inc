(()=>{
 const entry=document.createElement("button");$("program-open").before(entry);
 function sync(){
   const r=routerAt(selected),active=r?.architecture?.enabled;
   entry.hidden=r?.kind!=="router";
   entry.textContent="内部结构 · "+(active?"自定义":r?.architecture?.parts?.length?"默认（有草稿）":"默认");
   $("program-open").disabled=false;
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
 #arch.inspecting .palette,#arch.inspecting .props,#arch.inspecting>.actions,#arch.inspecting #arch-save{display:none}
 #arch.inspecting .work{display:block}
 #arch.inspecting .part{cursor:default;opacity:.5}
 #arch .part.inspectable{cursor:pointer;opacity:1}
 #arch .part.port{cursor:default;opacity:1;padding:0;text-align:center;line-height:24px;overflow:hidden}
 #arch .port strong{display:block;background:#d6e8fc;white-space:nowrap}
 #arch .port .pin{display:block;width:100%;height:34px;border:0;border-top:1px solid #bad2eb;background:transparent;color:#173c61;padding:0;border-radius:0;font-size:13px}
 #arch .port .pin:disabled{opacity:1}
 #arch .port .pin:not(:disabled):hover{background:#c5e8ed}
 #arch .port .pin.picked{background:#12675b;color:white;outline:none}
 #arch .inspectable:hover{outline:3px solid #28a893}
 #arch .props select,#arch .props input{width:100%}
 #arch .foot{display:flex;align-items:center;justify-content:space-between;padding:12px;gap:10px}
 #arch .foot button{white-space:nowrap}
 #refresh-structures .mapping-records{max-height:48vh;overflow:auto}
 #refresh-structures td:nth-child(3){white-space:normal;min-width:170px;overflow-wrap:anywhere}
 #refresh-structures label{display:flex;align-items:center;gap:6px;cursor:pointer}
 @media(max-width:800px){#arch .work{grid-template-columns:1fr}#arch .palette{flex-direction:row;flex-wrap:wrap}#arch .sheet{height:40vh}}
 </style><div class="bar"><h2 id="arch-title"></h2><button id="arch-cancel">取消</button></div>
 <div class="actions" style="padding:10px"><select id="arch-mode"><option value="default">默认路由器</option><option value="custom">自定义内部结构</option></select>
 <button id="arch-before">先缓存再拆分</button><button id="arch-after">先拆分再缓存</button><button id="arch-clear">清空草稿</button></div>
 <div class="work"><div class="palette" id="arch-palette"><b>添加组件</b></div>
 <div class="sheet"><div id="arch-paper"></div></div>
 <div class="props" id="arch-props"></div></div>
 <div class="foot"><span class="hint" id="arch-msg" role="status"></span><button id="arch-draft">仅保存草稿</button><button class="primary" id="arch-save">保存并应用</button></div>`;
 const types=["Input","Output","FIFO","Register","DEMUX","MUX","Arbiter"];
 const help=["绑定外部输入链路的一个 VC。","绑定外部输出链路的一个 VC。","严格先进先出，每周期最多入队、出队各一次。","单槽寄存器，满时下一周期才可再写入。","按目的端点及 VC 选择可达路径，不复制数据，不额外缓存。","按输入连线添加顺序固定优先，内含一个输出寄存槽。","轮询可发送的输入，成功后轮换，内含一个输出寄存槽。"];
 let node,g,pick=-1,from=-1;
 const paper=$("arch-paper"),props=$("arch-props"),mode=$("arch-mode");
 function msg(s,error=false){
   const el=$("arch-msg");
   el.textContent=s;el.style.color=error?"#a4271c":"";
   el.setAttribute("role",error?"alert":"status");
 }
 const name=i=>fixed(g.parts[i])?g.parts[i].type+" · "+label(g.parts[i]):"#"+(i+1)+" "+g.parts[i].type;
 function channels(type,router=node){
   return model.links.filter(l=>(type==="Input"?l.to:l.from)===router.id).flatMap(l=>(isSingleChannel(l)?[null]:l.vc_ids).map(vc=>({link:l.id,vc})));
 }
 const label=p=>p.link?p.link+" / "+(p.vc??"单通道"):"未绑定";
 function button(parent,s,fn){const b=document.createElement("button");b.textContent=s;b.onclick=fn;parent.append(b);return b;}
 const fixed=p=>p.type==="Input"||p.type==="Output";
 function subset(graph,keep){
   const map=new Map(),parts=[];
   graph.parts.forEach((p,i)=>{if(keep(p,i)){map.set(i,parts.length);parts.push(p);}});
   return {enabled:graph.enabled,parts,wires:graph.wires.filter(([a,b])=>map.has(a)&&map.has(b)).map(([a,b])=>[map.get(a),map.get(b)])};
 }
 let inspecting=false,standard=false,version=0,customDraft;
 const originalIndex=new WeakMap();
 function populate(old){
   const parts=[],indices=new Map(),remap=new Map();
   const key=p=>JSON.stringify([p.type,p.link,p.vc]);
   for(const type of ["Input","Output"])channels(type).forEach((v,i)=>{
     const p={type,...v,x:type==="Input"?12:656,y:32+i*80};
     indices.set(key(p),parts.length);parts.push(p);
   });
   old.parts.forEach((p,i)=>{
     originalIndex.set(p,i);
     if(!fixed(p)){remap.set(i,parts.length);parts.push(p);}
     else if(indices.has(key(p)))remap.set(i,indices.get(key(p)));
   });
   g={enabled:old.enabled,parts,wires:old.wires.filter(([a,b])=>remap.has(a)&&remap.has(b)).map(([a,b])=>[remap.get(a),remap.get(b)])};
 }
 function lines(){
   const svg=paper.querySelector("svg");svg.querySelectorAll("path.edge").forEach(e=>e.remove());
   for(const [a,b] of g.wires){
     const x=g.parts[a].x+112,y=g.parts[a].y+29,u=g.parts[b].x,v=g.parts[b].y+29;
     const path=document.createElementNS(svg.namespaceURI,"path");path.setAttribute("class","edge");
     path.setAttribute("d","M"+x+" "+y+" C"+(x+55)+" "+y+" "+(u-55)+" "+v+" "+u+" "+v);
     path.setAttribute("stroke",a===pick||b===pick?"#12675b":"#7795ae");path.setAttribute("stroke-width","2");path.setAttribute("fill","none");path.setAttribute("marker-end","url(#arch-arrow)");svg.append(path);
   }
 }
 // One physical card per link. Its pins keep the graph's channel indices
 // so existing wires, saved graphs and simulation queue IDs stay stable.
 function portLayout(right,span){
   const cards=[],pins=new Map();
   for(const type of ["Input","Output"]){
     const input=type==="Input",groups=new Map();
     for(const l of model.links)if((input?l.to:l.from)===node.id)groups.set(l.id,[]);
     for(const p of g.parts)if(p.type===type)groups.get(p.link).push(p);
     const slots=[...groups.values()].reduce((n,a)=>n+Math.max(1,a.length),0);
     const step=Math.max(80,span/Math.max(1,slots));
     let offset=0;
     for(const [link,list] of groups){
       const n=Math.max(1,list.length),x=input?12:right,h=28+34*n;
       const top=Math.round(10+(offset+n/2)*step-h/2);
       const card={type,link,x,top,h,empty:!list.length};
       cards.push(card);offset+=n;
       list.forEach((p,j)=>{
         p.x=x;p.y=top+14+j*34;
         pins.set(p,card);
       });
     }
   }
   return {cards,pins};
 }
 function draw(){
   $("arch-draft").hidden=standard||inspecting;
   $("arch-save").textContent=standard?"使用默认结构":"保存并应用";
   paper.innerHTML='<svg width="1480" height="900"><defs><marker id="arch-arrow" refX="5" refY="3" markerWidth="6" markerHeight="6" orient="auto"><path d="M0 0 L6 3 L0 6Z" fill="#12675b"/></marker></defs></svg>';
   const right=Math.max(656,...g.parts.filter(p=>!fixed(p)).map(p=>p.x+132));
   const ni=g.parts.filter(p=>p.type==="Input").length,no=g.parts.filter(p=>p.type==="Output").length;
   const span=standard?80*Math.max(ni,no):Math.max(80*Math.max(ni,no),...g.parts.filter(p=>!fixed(p)).map(p=>p.y+48));
   const {cards,pins}=portLayout(right,span);
   const height=g.parts.reduce((h,p)=>Math.max(h,p.y+80),cards.reduce((h,c)=>Math.max(h,c.top+c.h+16),900));
   paper.style.height=height+"px";paper.style.width=Math.max(900,right+128)+"px";
   const svg=paper.querySelector("svg");svg.setAttribute("height",height);svg.setAttribute("width","100%");
   lines();props.replaceChildren();
   for(const c of cards){
     const el=c.el=document.createElement("div");
     el.className="part port";el.dataset.link=c.link;el.dataset.type=c.type;
     Object.assign(el.style,{left:c.x+"px",top:c.top+"px",height:c.h+"px"});
     const heading=document.createElement("strong");
     heading.textContent=c.type+" · "+c.link;el.append(heading);
     if(c.empty){const hint=document.createElement("small");hint.textContent="未配置 VC";el.append(hint);}
     paper.append(el);
   }
   g.parts.forEach((p,i)=>{
     const fifo=standard&&p.type==="FIFO";
     const queue=(standard?fifo:inspecting)&&window.bufferView.active()?window.bufferView.find(fifo?{...p,type:"Input"}:p,node.id,originalIndex.get(p)):-1;
     let d,moved=false;
     const card=pins.get(p);
     const b=button(card?card.el:paper,card?(p.vc===null?"单通道":"VC "+p.vc):name(i),async()=>{
       if(inspecting||standard){
         if(queue>=0){pick=i;draw();window.bufferView.inspect(queue);}
         else if(fifo&&!window.bufferView.active())window.bufferView.empty(node.id+" · FIFO · "+label(p),p.depth,depth=>{
           const link=byId(p.link);
           if(p.vc===null)link.single_depth=depth;
           else link.vc_depths[p.vc]=depth;
           p.depth=depth;persist();draw();msg("已保存 "+label(p)+" 的 FIFO 深度："+depth+" Flit");
         },byId(p.link));
         return;
       }
       if(moved)return;
       if(from>=0&&p.type==="Input"&&from!==i)return msg("输入端口只能作为连线起点。");
       if(from>=0&&from!==i&&!g.wires.some(w=>w[0]===from&&w[1]===i)){
         const ports=(start,dir,type)=>{
           const seen=new Set([start]);
           for(const v of seen)for(const w of g.wires)if(w[dir]===v)seen.add(w[1-dir]);
           return [...seen].map(j=>g.parts[j]).filter(part=>part.type===type);
         };
         const inputs=ports(from,1,"Input"),outputs=ports(i,0,"Output");
         if(inputs.length&&outputs.length){
           const rev=version,start=from,old=JSON.stringify(g);
           let paths;
           try{paths=await request("/check",{model,preview:node.id});}
           catch(e){return msg(e.message);}
           if(!dialog.open||rev!==version||start!==from||old!==JSON.stringify(g))return;
           const allowed=new Set(paths.map(path=>JSON.stringify(path)));
           for(const a of inputs)for(const b of outputs)
             if(!allowed.has(JSON.stringify([a.link,a.vc??-1,b.link,b.vc??-1])))
               return msg("无法连线，路由策略未允许 "+label(a)+" → "+label(b)+"。");
         }
         g.wires.push([from,i]);mode.value="custom";
       }
       pick=i;from=-1;draw();
     });
     if(card){
       b.className="pin"+(i===pick?" picked":"");
       b.title=name(i);b.setAttribute("aria-label",name(i));
       b.disabled=standard||(inspecting&&queue<0);
       return;
     }
     b.className="part "+(i===pick?"picked ":"")+(["FIFO","Register"].includes(p.type)?"storage":types.indexOf(p.type)>3?"logic":"");
     const small=document.createElement("small");small.textContent=types.indexOf(p.type)<2?label(p):p.type==="FIFO"?"深度 "+p.depth:({Register:"1 Flit",DEMUX:"目的选路",MUX:"固定优先",Arbiter:"轮询"})[p.type];b.append(small);
     const place=()=>{b.style.left=p.x+"px";b.style.top=p.y+"px";};place();
     if(inspecting||standard){
       if(standard){
         b.style.opacity="1";
         if(fifo){
           b.className="part storage";small.textContent=label(p)+" · 深度 "+p.depth;
         }
         if(p.type==="Switch")small.textContent="输出仲裁";
       }
       if(queue>=0||fifo){b.classList.add("inspectable");b.title="查看队列内容";}
       else b.disabled=true;
       return;
     }
     b.onpointerdown=e=>{moved=false;d=[e.clientX-p.x,e.clientY-p.y];b.setPointerCapture(e.pointerId);};
     b.onpointermove=e=>{if(!d||(!moved&&Math.hypot(e.clientX-d[0]-p.x,e.clientY-d[1]-p.y)<4))return;
       moved=true;p.x=Math.min(right-132,Math.max(140,e.clientX-d[0]));p.y=Math.min(height-65,Math.max(4,e.clientY-d[1]));place();lines();};
     b.onlostpointercapture=()=>d=null;
   });
   if(standard&&!inspecting){
     props.textContent=node.program?"按路由程序显示候选输出，运行时由数据包和状态决定。":node.strictMappings?"仅使用手动转换，未配置的输入不转发。":"已配置的输入按转换表转发，其余单通道输入自动转发到非回转输出。";
     for(const p of g.parts.filter(p=>p.type==="FIFO")){
       const row=document.createElement("div");
       const explicit=node.vc_mappings?.some(r=>r.from_link===p.link&&r.in_vc===p.vc);
       const dest=g.wires.filter(w=>g.parts[w[0]]===p).map(w=>label(g.parts[g.wires.find(e=>e[0]===w[1])[1]]));
       row.textContent=label(p)+" · "+(node.program?"程序":explicit?"手动":dest.length?"自动":"未配置")+" → "+(dest.join("、")||"无");
       props.append(row);
     }
     msg("点击 FIFO 查看输入队列。Switch 表示输出仲裁。");return;
   }
   if(inspecting){
     if(standard){msg((node.program?"连线表示程序候选输出，实际路径由程序决定。":"连线表示允许的转发路径。")+"同一物理输出的 VC 共享仲裁，Switch 不额外缓存。点击 FIFO 查看队列。");return;}
     msg(!g.enabled&&node.architecture?.parts?.length?"当前仿真使用默认路由器。图中的自定义结构仅为草稿，启用后需重新运行才能查看其队列。":"点击输入缓冲、FIFO、Register 或带寄存槽的合并组件查看内容。");return;
   }
   msg(from>=0?"点击目标组件完成连接。":"连线表示硬件通路。实际转发还需满足路由程序或 VC 转换。请使用端点定向流量。");
   const p=g.parts[pick];if(!p){props.textContent="固定端口由外部链路和 VC 生成。模板仅连接路由策略允许的通道，每个共享输出独立轮询仲裁。手动接线时未使用的端口不转发。";return;}
   const title=document.createElement("b");title.textContent=name(pick);props.append(title);
   const hint=document.createElement("p");hint.className="hint";hint.textContent=help[types.indexOf(p.type)];props.append(hint);
   if(fixed(p)){
     hint.textContent="固定端口 · "+label(p)+"。由外部链路和 VC 自动生成，仅可连接或断线。";
   }
   if(p.type==="FIFO"){
     const input=document.createElement("input");input.type="number";input.min=1;input.max=4096;input.value=p.depth;
     input.oninput=()=>{mode.value="custom";p.depth=input.valueAsNumber;paper.querySelector(".picked small").textContent="深度 "+input.value;};props.append("深度（Flit）",input);
   }
   if(p.type!=="Output")button(props,from<0?"从这里连线":"取消连线",()=>{from=from<0?pick:-1;draw();});
   for(const w of g.wires)if(w.includes(pick))button(props,"断开 "+name(w[0])+" → "+name(w[1]),()=>{g.wires=g.wires.filter(v=>v!==w);draw();});
   if(!fixed(p))button(props,"删除组件",()=>{g.parts.splice(pick,1);g.wires=g.wires.filter(w=>!w.includes(pick)).map(w=>w.map(i=>i>pick?i-1:i));pick=from=-1;draw();}).className="danger";
 }
 function add(type,x,y,port){
   const i=g.parts.length;g.parts.push({type,x,y,depth:4,...port});return i;
 }
 for(const type of types.slice(2))button($("arch-palette"),type,()=>{
   const i=g.parts.filter(p=>!fixed(p)).length;
   if(i>=64)return msg("每个节点最多 64 个已使用组件");
   pick=add(type,156+i%3*152,24+Math.floor(i/3)*70);
   from=-1;mode.value="custom";draw();paper.querySelector(".picked").scrollIntoView({block:"nearest",inline:"nearest"});
 });
 function clear(){
   const existing=standard?customDraft:g;
   if((existing.wires.length||existing.parts.some(p=>!fixed(p)))&&!confirm("替换内部组件和连线？固定端口将保留。"))return false;
   standard=false;version++;$("arch-palette").querySelectorAll("button").forEach(b=>b.disabled=false);
   $("arch-title").textContent=node.id+" 内部结构";
   populate({parts:[],wires:[]});pick=from=-1;mode.value="custom";draw();return true;
 }
 $("arch-clear").onclick=clear;
 const routeKey=(l,v)=>JSON.stringify([l,v??-1]);
 async function makeTemplate(router,before){
   const ins=channels("Input",router),outs=channels("Output",router),m=ins.length,n=outs.length;
   if(!m||!n)throw Error("模板需要至少一个输入和一个输出通道。");
   const paths=await request("/check",{model,preview:router.id});
   const g={enabled:true,parts:[],wires:[]};
   const add=(type,x,y,p)=>g.parts.push({type,x,y,depth:4,...p})-1;
   ins.forEach((p,i)=>add("Input",12,32+80*i,p));
   outs.forEach((p,i)=>add("Output",656,32+80*i,p));
   const index=list=>new Map(list.map((p,i)=>[routeKey(p.link,p.vc),i]));
   const inputs=index(ins),outputs=index(outs),routes=ins.map(()=>new Set()),degree=outs.map(()=>0);
   for(const [a,x,b,y] of paths){
     const i=inputs.get(routeKey(a,x)),j=outputs.get(routeKey(b,y));
     if(!routes[i].has(j)){routes[i].add(j);degree[j]++;}
   }
   const pairs=degree.reduce((a,b)=>a+b,0);
   if(!pairs)throw Error("没有允许的路由，请先配置路由策略。");
   const active=routes.filter(r=>r.size).length,used=degree.filter(Boolean).length;
   const fifos=before?active:pairs;
   const count=active+used+degree.filter(d=>d>1).length+routes.filter(r=>r.size>1).length+fifos;
   if(count>64||count+pairs-active-used>256)throw Error("模板超出组件或连线限制，请手动接线。");
   let branchIndex=0;
   const span=Math.max(m,n,fifos)*80;
   const row=(i,total)=>Math.round((i+.5)*span/total)-8;
   const chain=(i,type,x,y)=>{const j=add(type,x,y);g.wires.push([i,j]);return j;};
   const targets=Array.from({length:n},(_,j)=>{
     if(degree[j]<2)return m+j;
     const arb=add("Arbiter",512,row(j,n));g.wires.push([arb,m+j]);return arb;
   });
   for(let i=0;i<m;i++){
     if(!routes[i].size)continue;
     const y=row(i,m);
     let src=before?chain(i,"FIFO",176,y):i;
     if(routes[i].size>1)src=chain(src,"DEMUX",before?336:176,y);
     routes[i].forEach(j=>{
       const dest=targets[j];
       const branch=before?src:chain(src,"FIFO",336,row(branchIndex++,pairs));
       g.wires.push([branch,dest]);
     });
   }
   const inputLinks=new Set(ins.filter((p,i)=>routes[i].size).map(p=>p.link));
   const outputLinks=new Set(outs.filter((p,j)=>degree[j]).map(p=>p.link));
   return {graph:g,summary:"已连接 "+inputLinks.size+" 个物理输入和 "+outputLinks.size+" 个物理输出，共 "+pairs+" 条通道路径、"+fifos+" 个 FIFO。"};
 }
 for(const before of [true,false])$(before?"arch-before":"arch-after").onclick=async()=>{
   const rev=version;
   try{
     const result=await makeTemplate(node,before);
     if(rev!==version||!dialog.open||!clear())return;
     g=result.graph;draw();paper.parentElement.scrollTo(0,0);
     msg(result.summary+"保存后生效。");
   }catch(e){if(rev===version)msg(e.message,true);}
 };
 const refreshDialog=document.createElement("dialog");
 refreshDialog.id="refresh-structures";
 refreshDialog.style.width="min(840px,96vw)";
 refreshDialog.innerHTML=`<div class="bar"><h2>刷新内部结构</h2><form method="dialog"><button>取消</button></form></div>
 <div class="side"><p class="hint">默认结构自动跟随路由策略。仅列出已保存的自定义结构和草稿。请选择需要重建的节点。</p>
 <div class="mapping-records"><table><thead><tr><th>节点</th><th>当前状态</th><th>校验结果</th><th>重建模板</th></tr></thead><tbody></tbody></table></div>
 <p class="hint">重建会启用所选节点的新结构，替换手工布线和布局，内部 FIFO 深度设为 4。链路 VC 深度不变。应用后重置仿真。</p>
 <div role="status"></div><button id="refresh-apply" class="primary" disabled>重建并应用所选结构</button></div>`;
 document.body.append(refreshDialog);
 const list=refreshDialog.querySelector("tbody"),feedback=refreshDialog.querySelector("[role=status]"),apply=$("refresh-apply");
 let batchId=0;
 const refreshButton=button($("connect").parentElement,"刷新内部结构",async()=>{
   const id=++batchId,items=[];
   const valid=()=>id===batchId&&refreshDialog.open;
   list.replaceChildren();apply.disabled=true;feedback.textContent="正在检查…";
   refreshDialog.showModal();
   let mismatches=0;
   for(const router of model.routers){
     const graph=router.architecture;
     if(router.kind!=="router"||!graph?.parts?.length)continue;
     const row=list.insertRow(),box=document.createElement("input"),choice=document.createElement("select");
     box.type="checkbox";box.disabled=true;
     const label=document.createElement("label");label.append(box," "+router.id);row.insertCell().append(label);
     row.insertCell().textContent=graph.enabled?"自定义":"草稿";
     const status=row.insertCell();status.textContent="检查中…";
     choice.add(new Option("先缓存再拆分","before"));choice.add(new Option("先拆分再缓存","after"));
     choice.setAttribute("aria-label",router.id+" 重建模板");
     choice.value=graph.wires.some(([a,b])=>graph.parts[a].type==="DEMUX"&&graph.parts[b].type==="FIFO")?"after":"before";
     row.insertCell().append(choice);
     try{
       await request("/check",{model,id:router.id,graph});
       status.textContent="与策略一致";
     }catch(e){
       status.textContent=e.message;status.style.color="#a4271c";mismatches++;
       if(e.status!==400){feedback.textContent="检查失败，请稍后重试。";return;}
     }
     if(!valid())return;
     items.push({router,box,choice,status});
   }
   if(!valid())return;
   feedback.textContent=items.length?"已检查 "+items.length+" 个结构，"+mismatches+" 个未通过。":"所有路由器均使用默认结构，无需重建。";
   const lock=busy=>{
     for(const item of items)item.box.disabled=item.choice.disabled=busy;
     apply.disabled=busy||!items.some(t=>t.box.checked);
   };
   for(const t of items)t.box.onchange=()=>lock(false);
   lock(false);
   apply.onclick=async()=>{
     const selected=items.filter(t=>t.box.checked);
     if(!selected.length||!confirm("确认替换并启用 "+selected.map(t=>t.router.id).join("、")+" 的内部结构？"))return;
     lock(true);
     const updates=[];
     for(const {router,choice,status} of selected){
       feedback.textContent="正在生成并校验 "+router.id;
       try{
         const {graph}=await makeTemplate(router,choice.value==="before");
         if(!valid())return;
         const used=new Set(graph.wires.flat());
         const copy=subset(graph,(p,i)=>!fixed(p)||used.has(i));
         await request("/check",{model,id:router.id,graph:copy});
         if(!valid())return;
         updates.push([router,copy]);
       }catch(e){
         if(!valid())return;
         status.textContent=e.message;status.style.color="#a4271c";
         feedback.textContent=router.id+" 重建失败，所有原结构均已保留。";lock(false);return;
       }
     }
     for(const [router,graph] of updates)router.architecture=graph;
     persist();renderDetails();refreshDialog.close();
     say("已刷新并启用 "+updates.map(([r])=>r.id).join("、")+" 的内部结构。");
   };
 });
 refreshButton.id="refresh-routers";
 const edit=button($("arch-cancel").parentElement,"编辑结构",()=>{dialog.close();openGraph(node,false);});
 const enable=button($("arch-cancel").parentElement,"启用此结构",()=>{
   if(!confirm("启用后将重置当前仿真。请使用端点流量重新运行。确定启用？"))return;
   mode.value="custom";$("arch-save").onclick();
 });
 const draft=button($("arch-cancel").parentElement,"查看草稿",()=>openGraph(node,true,!standard));
 mode.onchange=()=>{
   if(!standard)customDraft=g;
   openGraph(node,false,mode.value==="default",true);
 };
 async function openGraph(router,read,showDefault=!router.architecture?.enabled,retain=false){
   const rev=++version;
   node=router;inspecting=read;standard=showDefault;
   if(read)window.bufferView.pause();
   dialog.classList.toggle("inspecting",read);edit.hidden=!read;$("arch-cancel").textContent=read?"关闭":"取消";
   if(!retain){
     populate(JSON.parse(JSON.stringify(node.architecture||{parts:[],wires:[]})));
     customDraft=g;
   }
   if(standard)populate({parts:[],wires:[]});else g=customDraft;
   $("arch-palette").querySelectorAll("button").forEach(b=>b.disabled=standard);
   draft.hidden=!(read&&!node.architecture?.enabled&&node.architecture?.parts?.length);
   draft.textContent=standard?"查看草稿":"查看默认结构";
   enable.hidden=standard||!(read&&!g.enabled&&node.architecture?.parts?.length);
   paper.parentElement.scrollTo(0,0);
   mode.value=standard?"default":"custom";pick=from=-1;$("arch-title").textContent=node.id+(standard?" 默认结构":" 内部结构");
   if(standard){
     const ports=g.parts.slice(),ni=channels("Input").length,no=ports.length-ni;
     const span=Math.max(ni,no)*80,inputs=new Map(),outputs=new Map();
     const key=(l,v)=>JSON.stringify([l,v??-1]);
     ports.forEach((p,i)=>{
       const input=i<ni;
       const j=add(input?"FIFO":"Switch",input?182:480,Math.round(((input?i:i-ni)+.5)*span/(input?ni:no))-8);
       if(input){
         Object.assign(g.parts[j],{link:p.link,vc:p.vc,depth:p.vc===null?(byId(p.link).single_depth??1):byId(p.link).vc_depths[p.vc]});
         inputs.set(key(p.link,p.vc),j);g.wires.push([i,j]);
       }else{outputs.set(key(p.link,p.vc),j);g.wires.push([j,i]);}
     });
     draw();if(!dialog.open)dialog.showModal();
     try{
       const paths=await request("/check",{model,preview:node.id});
       if(rev!==version||!dialog.open)return;
       for(const [a,x,b,y] of paths)g.wires.push([inputs.get(key(a,x)),outputs.get(key(b,y))]);
       draw();
       if(!paths.length)msg("暂无可用转发路径，请检查外部链路、VC 和转换表。");
     }catch(e){if(rev===version)msg(e.message);}
     return;
   }
   draw();if(!dialog.open)dialog.showModal();
 }
 window.openStorage=router=>openGraph(router,window.bufferView.active());
 window.editRouterStructure=router=>openGraph(router,false,false);
 entry.onclick=()=>window.openStorage(routerAt(selected));
 $("arch-cancel").onclick=()=>dialog.close();
 $("arch-save").onclick=()=>saveGraph(false);
 $("arch-draft").onclick=()=>saveGraph(true);
 async function saveGraph(draftOnly){
   const graph=standard?customDraft:g;
   const rev=version;
   const used=new Set(graph.wires.flat());
   const target=node,copy=JSON.parse(JSON.stringify(subset(graph,(p,i)=>!fixed(p)||used.has(i))));
   copy.enabled=!draftOnly&&!standard;
   if(draftOnly&&target.architecture?.enabled&&!confirm("仅保存草稿会停用当前自定义结构，仿真改用默认结构。继续吗？"))return;
   if(standard&&copy.parts.length&&!confirm("使用默认结构并保留自定义草稿？"))return;
   if(copy.parts.length>64)return msg("已接线端口与内部组件合计不能超过 64 个");
   if(copy.wires.length>256)return msg("内部连线不能超过 256 条",true);
   const snapshot=JSON.stringify(graph);
   let reason="";
   try{
     if(!standard||copy.parts.length)await request("/check",{model,id:target.id,graph:copy});
   }catch(e){
     if(e.status!==400)return msg("无法校验，尚未保存。"+e.message,true);
     reason=e.message;copy.enabled=false;
   }
   if(node!==target||!dialog.open||rev!==version)return;
   if(snapshot!==JSON.stringify(graph))return msg("结构已变化，请重新保存。",true);
   graph.enabled=copy.enabled;
   target.architecture=copy;persist();renderDetails();
   if(reason){
     const warning="已保存为草稿，未应用。当前使用默认结构。"+reason;
     msg(warning,true);say(warning);$("arch-cancel").textContent="关闭";return;
   }
   dialog.close();say(target.id+(copy.enabled?" 已启用自定义结构，请按端点流量运行":" 使用默认结构，自定义结构未启用"));
 }
})();
