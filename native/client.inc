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
        const data=await request("/run",{...(sim?{session:sim.id}:{model:validate(model),source:$("sim-source").value,settings}),single});
        if(version!==revision){request("/close",{session:data.session}).catch(()=>{});return;}
        if(data.plan)plan=data.plan;
        sim={id:data.session,statValue:(i,j)=>data.stats[i+1][j],flowValue:(i,j)=>data.flows[i][j],stateValue:i=>data.states[i]};
        show();
        if(timer&&data.stats[0][0]<settings[0])timer=setTimeout(advance,80);
      }catch(e){if(version===revision){pause();sim=null;report(e.message);}}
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
  if(!res.ok)throw Error(data.error||"仿真请求失败");
  return data;
}
