#include <bits/stdc++.h>
#include <nlohmann/json.hpp>
#include "kernel.hpp"
using namespace std;
using J=nlohmann::json;
void require(bool ok,string msg="配置参数无效"){if(!ok)throw runtime_error(msg);}
int num(const J& v,int lo=0,int hi=1000000){
    require(v.is_number_integer()&&v>=lo&&v<=hi);
    return v.get<int>();
}
int vc(const J& v){return v.is_null()?-1:num(v,0,65535);}
struct Channel {string id,a,b;int v;};
struct Run {
    Kernel k{};
    vector<Channel> channels;
    map<pair<string,int>,int> ids;
    map<string,int> nodes,links;
    set<string> endpoints;
    map<string,set<int>> programs;
    vector<vector<int>> edges,back;
    J plan={{"states",J::array()},{"queues",J::array()},{"warnings",J::array()},{"flows",J::array()}};
    int cycles=0,period=0,duration=0;
    int lookup(string id,int v){
        require(ids.count({id,v}),"找不到通道 "+id);
        return ids.at({id,v});
    }
    void op(int n,int kind,int a,int b=0,int c=0,int d=0){
        require(k.instruction(n,kind,a,b,c,d)==0,"路由指令或路径表超限");
    }
    map<string,int> fieldIds;
    int fieldId(string name){
        static const regex valid("[A-Za-z_][A-Za-z0-9_]{0,31}");
        require(regex_match(name,valid)&&name!="id"&&name!="src"&&name!="dst"&&name!="length","自定义变量名无效或与内置字段冲突："+name);
        return fieldIds.emplace(name,fieldIds.size()).first->second;
    }
    void compile(string id,string code){
        require(nodes.count(id)&&!endpoints.count(id)&&code.size()<=32768,"路由器或程序长度无效");
        int n=nodes.at(id)+1,line=0;
        map<string,int> vars;
        istringstream input(code);
        string raw;
        try{
          while(getline(input,raw)){
            line++;
            vector<string> tokens;
            for(size_t i=0;i<raw.size();){
                unsigned char ch=raw[i];
                if(isspace(ch)){i++;continue;}
                if(raw.substr(i,2)=="//")break;
                size_t p=i++;
                if(ch=='"'){i=raw.find('"',i);require(i!=string::npos,"缺少引号");i++;}
                else if(isalnum(ch)||ch=='_'){
                    while(i<raw.size()&&(isalnum((unsigned char)raw[i])||raw[i]=='_'||raw[i]=='.'))i++;
                }else if(i<raw.size()&&(raw[i]=='='||(ch=='&'&&raw[i]=='&')))i++;
                tokens.push_back(raw.substr(p,i-p));
            }
            if(tokens.empty())continue;
            size_t p=0;
            auto take=[&](){require(p<tokens.size(),"指令不完整");return tokens[p++];};
            auto eat=[&](string s){if(p<tokens.size()&&tokens[p]==s){p++;return true;}return false;};
            auto need=[&](string s){require(eat(s),"需要 "+s);};
            auto integer=[](string s){
                size_t len=0;long v=stol(s,&len,s.substr(0,2)=="0x"?16:10);
                require(len==s.size()&&v>=0&&v<=INT_MAX,"整数无效");return int(v);
            };
            auto port=[&](){
                need("(");auto s=take();need(",");auto v=take();need(")");
                require(s.size()>=2&&s.front()=='"',"链路名需要双引号");
                int i=lookup(s.substr(1,s.size()-2),v=="single"||v=="null"?-1:integer(v));
                require(channels[i].a==id,"不是当前节点的输出");return i;
            };
            auto arg=[&](int left)->pair<int,int>{
                string s=take();
                static const vector<string> fields={"","","pkt.src","pkt.dst","pkt.id","pkt.length","input.link","input.vc","cycle"};
                auto it=find(fields.begin(),fields.end(),s);
                if(it!=fields.end())return {int(it-fields.begin()),0};
                static const map<string,pair<int,int>> coords={
                    {"node.x",{12,0}},{"node.y",{12,1}},
                    {"pkt.src.x",{13,0}},{"pkt.src.y",{13,1}},
                    {"pkt.dst.x",{14,0}},{"pkt.dst.y",{14,1}}};
                if(coords.count(s))return coords.at(s);
                if(s.rfind("pkt.",0)==0)return {15,fieldId(s.substr(4))};
                if(s=="single"||s=="null")return {0,-1};
                if(vars.count(s))return {9,vars.at(s)};
                if(s=="credit"||s=="ready")return {s=="credit"?10:11,port()};
                if(s.front()=='"'){
                    string name=s.substr(1,s.size()-2);
                    require(left==2||left==3||left==6,"字符串仅用于链路和节点");
                    return {0,(left==6?links:nodes).at(name)};
                }
                return {0,integer(s)};
            };
            if(tokens[0]=="global"||tokens[0]=="state"||tokens[0]=="vc"){
                string scope=take();
                eat("int");string name=take();need("=");
                string full=scope+"."+name;
                require(vars.size()<8&&!vars.count(full)&&name.find('.')==string::npos&&(isalnum((unsigned char)name.front())||name.front()==95),"状态名无效、重复或超过 8 个");
                int init=integer(take()),kind=scope=="global"?0:scope=="state"?1:2;
                vars[full]=k.variables.size();k.variables.push_back({kind,{}});
                auto &slots=k.variables.back().instances;
                auto allocate=[&](int key,string suffix){
                    if(slots.count(key))return;
                    require(k.reg.size()<32768,"状态实例超过 32768");
                    slots.emplace(key,k.reg.size());k.reg.push_back(init);
                    plan["states"].push_back(id+suffix+"."+full);
                };
                if(!kind)allocate(0,"");
                else for(int j=0;j<int(ids.size());j++){
                    auto &ch=channels[j];if(ch.b!=id)continue;
                    allocate(kind==1?k.q[j].link:j,"/"+ch.id+(kind==1?"":"/"+(ch.v<0?string("single"):to_string(ch.v))));
                }
            }else{
                bool grant=eat("on_grant");
                if(eat("if")){
                    need("(");
                    do{
                        auto x=arg(0);string cmp=take();auto y=arg(x.first);
                        static const map<string,int> types={{"==",10},{"!=",11},{"<",12},{"<=",13},{">",14},{">=",15},{"&",16}};
                        op(n,types.at(cmp),x.first,x.second,y.first,y.second);
                    }while(eat("&&"));
                    need(")");
                }
                if(grant){
                    auto key=take();require(vars.count(key),"未声明变量 "+key);
                    int i=vars.at(key);string a=take();
                    require(a=="="||a=="^="||a=="+=","状态更新符无效");
                    op(n,a=="="?2:a=="^="?3:4,i,integer(take()));
                }else{
                    need("return");need("Route");int out=port();
                    programs[id].insert(out);op(n,1,out);
                }
            }
            eat(";");require(p==tokens.size(),"每行只允许一条指令");
          }
          require(programs.count(id),"需要 return Route");
        }catch(exception& e){throw runtime_error(id+" 第 "+to_string(line)+" 行："+e.what());}
    }
    void receiver(int index,J& cfg){
        static const map<string,int> modes={{"always",0},{"periodic",1},{"random",2},{"burst",3},{"block",4},{"program",5}};
        auto &p=k.rx[index];
        p.mode=modes.at(cfg.at("mode").get<string>());
        if(p.mode==1||p.mode==3)p.param=num(cfg.at("value"),1);
        if(p.mode==2)p.param=num(cfg.at("value"),0,100);
        if(p.mode==3)p.pause=num(cfg.at("pause"),1);
        if(p.mode!=5)return;
        string code=cfg.at("code");require(code.size()<=4096,"接收程序过长");
        static const regex syntax(R"(^(?:if\(input\.vc==(single|[0-9]{1,5})\))?return(true|false|cycle%([0-9]{1,7})==([0-9]{1,7}));?$)");
        istringstream lines(code);string line;int row=0;
        while(getline(lines,line)){
            ++row;line=line.substr(0,line.find("//"));
            line.erase(remove_if(line.begin(),line.end(),[](unsigned char c){return isspace(c);}),line.end());
            if(line.empty())continue;
            smatch m;
            require(regex_match(line,m,syntax),"接收程序第 "+to_string(row)+" 行语法错误");
            require(p.n<64,"最多 64 条接收规则");
            int v=!m[1].matched?-2:m[1]=="single"?-1:stoi(m[1]);
            int period=m[3].matched?stoi(m[3]):m[2]=="true"?1:0;
            int phase=m[4].matched?stoi(m[4]):0;
            require(v<=65535&&period<=1000000&&(m[2]=="false"||phase<period),"请检查 VC、周期和余数");
            p.rules[p.n++]={v,period,phase};
        }
        require(p.n>0,"请填写接收程序");
    }
    set<string> custom;
    vector<pair<int,int>> internalEdges;
    void architecture(string id,const J& graph){
        const auto &parts=graph.at("parts"),&wires=graph.at("wires");
        require(!endpoints.count(id)&&parts.is_array()&&parts.size()<=64&&wires.is_array()&&wires.size()<=256,"内部组件最多 64 个，连线最多 256 条");
        custom.insert(id);
        int size=parts.size();
        vector<vector<int>> in(size),out(size);
        vector<int> channel(size,-1),degree(size);
        vector<string> type(size);
        set<int> bound;
        for(int j=0;j<size;j++){
            const auto& p=parts[j];string t=p.at("type");type[j]=t;
            if(t=="Input"||t=="Output"){
                int i=lookup(p.at("link"),vc(p.at("vc")));
                require((t=="Input"?channels[i].b:channels[i].a)==id&&bound.insert(i).second,"端口方向错误或重复绑定");
                channel[j]=i;
            }else if(t!="DEMUX"){
                require(t=="FIFO"||t=="Register"||t=="MUX"||t=="Arbiter","组件类型无效");
                int cap=t=="FIFO"?num(p.at("depth"),1,4096):1;
                int i=k.channel(512+int(channels.size()-ids.size()),cap,0,0,0);
                require(i>=0,"内部队列超限");channel[j]=i;
                string name=id+" / "+t+" #"+to_string(j+1);
                channels.push_back({name,id,id,-1});
                plan["queues"].push_back({{"link",name},{"internal",id},{"vc",nullptr},{"ready",false},{"cap",cap}});
            }
        }
        for(auto& w:wires){
            int a=num(w.at(0),0,size-1),b=num(w.at(1),0,size-1);
            require(a!=b&&find(out[a].begin(),out[a].end(),b)==out[a].end(),"重复连线或自环");
            out[a].push_back(b);in[b].push_back(a);degree[b]++;
        }
        vector<int> order;
        for(int i=0;i<size;i++){
            bool merge=type[i]=="MUX"||type[i]=="Arbiter";
            string reason=id+" 组件 #"+to_string(i+1)+" "+type[i]+" 的输入或输出数量不正确";
            require(merge?!in[i].empty():in[i].size()==size_t(type[i]!="Input"),reason);
            require(type[i]=="DEMUX"?!out[i].empty():out[i].size()==size_t(type[i]!="Output"),reason);
            if(!degree[i])order.push_back(i);
        }
        for(size_t j=0;j<order.size();j++)for(int b:out[order[j]])if(!--degree[b])order.push_back(b);
        require(int(order.size())==size,"暂不支持节点内部环路");
        for(int j:order){
            if(type[j]=="DEMUX")channel[j]=channel[in[j][0]];
            else{
                Kernel::Merge m{};m.out=channel[j];m.rotate=type[j]=="Arbiter";
                for(int a:in[j]){
                    require(find(m.inputs,m.inputs+m.size,channel[a])==m.inputs+m.size,"分支直接合并时请先插入 FIFO");
                    m.inputs[m.size++]=channel[a];
                    internalEdges.emplace_back(channel[a],channel[j]);
                }
                if(m.size>1)k.merges.push_back(m);
            }
        }
    }
    vector<Kernel::FieldRule> compileField(const string &code,int limit=INT_MAX){
        require(code.size()<=16384,"变量程序过长");
        static const regex syntax(R"(^(?:if\((pkt\.id|cycle|pkt\.length)(?:([%&])([0-9]{1,9}))?(?:(==|!=|<=|>=|<|>)([0-9]{1,9}))?\))?return([0-9]{1,10});?$)");
        static const map<string,int> comparisons={{"==",0},{"!=",1},{"<",2},{"<=",3},{">",4},{">=",5}};
        vector<Kernel::FieldRule> rules;
        istringstream lines(code);string s;int line=0;
        while(getline(lines,s)){
            line++;s=s.substr(0,s.find("//"));
            s.erase(remove_if(s.begin(),s.end(),[](unsigned char c){return isspace(c);}),s.end());
            if(s.empty())continue;
            string where="第 "+to_string(line)+" 行：";
            require(rules.size()<64,where+"最多 64 条规则");
            require(rules.empty()||rules.back().field,where+"默认 return 必须放在最后");
            smatch m;
            require(regex_match(s,m,syntax),where+"请使用 if (pkt.id % 2 == 1) return 1; 或 return 0;");
            int field=!m[1].matched?0:m[1]=="pkt.id"?1:m[1]=="cycle"?2:3;
            int n=m[3].matched?stoi(m[3]):0;long result=stol(m[6]);
            require(!m[2].matched||n>0,where+"除数或掩码必须大于 0");
            require(!field||m[4].matched||m[2]=="&",where+"缺少比较条件");
            require(result<=limit,where+"返回值须为 0–"+to_string(limit));
            rules.push_back({field,m[2]=="%"?n:0,m[2]=="&"?n:0,m[4].matched?comparisons.at(m[4]):1,m[5].matched?stoi(m[5]):0,int(result)});
        }
        require(!rules.empty()&&!rules.back().field,"变量程序末尾需要默认返回值，例如 return 0;");
        return rules;
    }
    void loadFields(int f,const J &fields){
        require(fields.is_object()&&fields.size()<=8,"每条流最多 8 个自定义变量");
        for(auto it=fields.begin();it!=fields.end();++it){
            int key=fieldId(it.key());
            auto &rules=k.fieldRules[f][key];
            if(it.value().is_string()){
                try{rules=compileField(it.value().get<string>());}
                catch(const exception &e){throw runtime_error(it.key()+" · "+e.what());}
            }else rules={{0,0,0,0,0,num(it.value(),0,INT_MAX)}};
        }
    }
    void init(J& req,bool check){
        if(check&&req.contains("checkFields")){loadFields(0,req.at("checkFields"));return;}
        if(check&&req.contains("checkFlag")){compileField(req.at("checkFlag"),255);return;}
        auto &m=req.at("model"),&ns=m.at("routers"),&ls=m.at("links");
        require(ns.is_array()&&ls.is_array()&&ns.size()<=64&&ls.size()<=512);
        string source=req.value("source","");
        for(auto& n:ns){
            string id=n.at("id");require(id.size()<=32&&!nodes.count(id));
            nodes.emplace(id,nodes.size());
            k.xy[nodes.at(id)][0]=num(n.value("gridX",0),-65535,65535);
            k.xy[nodes.at(id)][1]=num(n.value("gridY",0),-65535,65535);
            if(n.at("kind")=="endpoint"){
                endpoints.insert(id);
                if(n.contains("receive"))receiver(nodes.at(id)+1,n.at("receive"));
            }
        }
        for(auto& n:ns)if(n.contains("coordinateRouter")){
            string e=n.at("id"),r=n.at("coordinateRouter");
            require(endpoints.count(e)&&nodes.count(r)&&!endpoints.count(r));
            require(std::any_of(ls.begin(),ls.end(),[&](const auto& l){
                return (l.at("from")==e&&l.at("to")==r)||(l.at("from")==r&&l.at("to")==e);
            }));
            for(int axis=0;axis<2;++axis)k.xy[nodes.at(e)][axis]=k.xy[nodes.at(r)][axis];
        }
        for(auto& l:ls){
            string id=l.at("id"),a=l.at("from"),b=l.at("to");
            require(id.size()<=32&&!links.count(id)&&a!=b&&nodes.count(a)&&nodes.count(b));
            int idx=links.size();links[id]=idx;
            k.rxPort[idx].policy=nodes.at(b)+1;k.rxPort[idx].seed=12345u+idx;
            bool ready=l.value("flow_control","credit")=="ready_valid";
            auto vs=l.at("vc_ids");require(vs.is_array()&&vs.size()<=64);
            if(!ready&&l.contains("depth")){
                int sum=0;
                for(const auto& v:vs)sum+=num(l.at("vc_depths").at(to_string(num(v,0,65535))),1,4096);
                require(num(l.at("depth"),0,262144)==sum,id+" 的下游总深度必须等于各 VC 深度之和 "+to_string(sum));
            }
            if(ready&&vs.empty())vs.push_back(nullptr);
            if(vs.empty())plan["warnings"].push_back(id+" 未配置 VC");
            for(auto& v:vs){
                int val=vc(v),cap=val<0?num(l.value("single_depth",J(1)),1,4096):num(l.at("vc_depths").at(to_string(val)),1,4096);
                require(!ids.count({id,val}));
                int i=k.channel(idx,cap,source.empty()?endpoints.count(a):source==a,endpoints.count(b),ready&&l.value("ready_scope","shared")=="shared");
                require(i>=0);ids[{id,val}]=i;channels.push_back({id,a,b,val});
                k.vcOf[i]=val;
                plan["queues"].push_back({{"link",id},{"vc",v},{"ready",ready},{"cap",cap}});
            }
        }
        bool graphCheck=check&&req.contains("graph");
        if(graphCheck)req["preview"]=req.at("id");
        bool preview=check&&req.contains("preview");
        if(check&&!preview){
            if(!req.contains("checkReceive"))compile(req.at("id"),req.at("program"));
            return;
        }
        k.physical=k.count;
        if(graphCheck){
            require(req.at("graph").at("parts").size()>=2,"请先连接输入和输出");
            architecture(req.at("id"),req.at("graph"));
        }else
        for(auto &n:ns)if(n.contains("architecture")&&n.at("architecture").value("enabled",false)){
            if(preview&&(!req.value("effective",false)||n.at("id")!=req.at("preview")))continue;
            require(preview||source=="@traffic","使用自定义内部结构时，请先添加端点流量并选择按端点流量配置");
            architecture(n.at("id"),n.at("architecture"));
        }
        if(!preview){cycles=num(req.at("settings").at(0),1);period=num(req.at("settings").at(1),1);duration=num(req.at("settings").at(2));}
        edges.resize(k.count);back.resize(k.count);
        auto connect=[&](int i,int j,int kind){
            require(k.relation(i,j,kind)==0,"转换总数超限");if(!kind)edges[i].push_back(j);
        };
        // Compress each local DAG to its external port pairs. Keep actual
        // storage hops separately so the global route cost is physical hops.
        vector<vector<int>> upstream(k.count);
        set<int> exits;
        for(auto [i,j]:internalEdges){
            upstream[j].push_back(i);
            if(j<k.physical)exits.insert(j);
        }
        for(int dest:exits){
            vector<int> todo={dest};
            for(size_t p=0;p<todo.size();p++){
                int j=todo[p];
                for(int i:upstream[j])if(k.fabric[i].emplace(dest,j).second&&i>=k.physical)todo.push_back(i);
            }
        }
        set<string> strict;
        for(auto& n:ns){
            string id=n.at("id");
            if(preview&&id!=req.at("preview"))continue;
            if(n.value("strictMappings",false))strict.insert(id);
            if(n.contains("program")&&n.at("program")!="")compile(id,n.at("program"));
            for(string field:{"vc_mappings","dependencies"})if(n.contains(field))for(auto& r:n.at(field)){
                if(field=="vc_mappings"&&endpoints.count(id))continue;
                int i=lookup(r.at("from_link"),vc(r.at("in_vc"))),j=lookup(r.at("to_link"),vc(r.at("out_vc")));
                require(channels[i].b==id&&channels[j].a==id);
                connect(i,j,field=="vc_mappings"?0:r.at("direction")=="input_waits_output"?1:2);
            }
        }
        int total=0,missing=0;bool inject=false;
        vector<int> single;
        for(int i=0;i<k.physical;i++)if(channels[i].v<0)single.push_back(i);
        if(!custom.empty()&&!programs.empty()){
            require(k.storage<=Kernel::MaxSlots,"缓冲总量超限");
            k.targetSlot.resize(k.storage);
        }
        for(int i=0;i<k.physical;i++){
            auto &ch=channels[i];auto &q=k.q[i];
            if(q.source&&!q.response)inject=true;
            if(!strict.count(ch.b)&&ch.v<0&&!q.sink&&!q.routed)for(int j:single)
                if(channels[j].a==ch.b&&channels[j].b!=ch.a)connect(i,j,0);
            if(programs.count(ch.b)){
                op(nodes.at(ch.b)+1,-1,i,ch.v);
                edges[i].clear();
                for(int j:programs.at(ch.b))if(k.possible(i,j))edges[i].push_back(j);
            }
            if(custom.count(ch.b)){
                auto &paths=k.fabric[i];
                auto &allowed=edges[i];
                auto port=[&](int t)->string{
                    auto &c=channels[t];
                    return c.id+(c.v<0?" / 单通道":" / VC "+to_string(c.v));
                };
                for(auto [dest,next]:paths)
                    require(find(allowed.begin(),allowed.end(),dest)!=allowed.end(),
                            ch.b+" 内部连线没有对应路由："+port(i)+" → "+port(dest)+"。请断开该路径或修改路由策略。");
                // Only the read-only wiring preview may show a partial graph.
                if(preview&&!graphCheck){
                    allowed.erase(remove_if(allowed.begin(),allowed.end(),[&](int j){return !paths.count(j);}),allowed.end());
                }else for(int dest:allowed)if(!paths.count(dest))
                    throw runtime_error(ch.b+" 内部结构缺少路由通路："+port(i)+" → "+port(dest)+"。请补接或按路由策略重新生成结构。");
            }
            if(!q.sink&&edges[i].empty())missing++;
            total+=edges[i].size();require(total<=262144,"候选路径过多");
            for(int j:edges[i])back[j].push_back(i);
        }
        if(preview){
            auto &paths=plan["paths"]=J::array();
            for(int i=0;i<k.count;i++)if(channels[i].b==req.at("preview"))
                for(int j:edges[i])paths.push_back({channels[i].id,channels[i].v,channels[j].id,channels[j].v});
            return;
        }
        if(source=="@traffic"){
            for(auto& n:ns)if(n.contains("traffic"))for(auto &t:n.at("traffic"))addFlow(n.at("id"),t);
            require(k.nf>0,"请先添加端点流量");
            if(!k.fieldRules.empty())k.injectedAt.resize(k.storage);
        }else{
            require(programs.empty(),"自定义程序需要按端点流量配置");
            if(!inject)plan["warnings"].push_back("没有可注入通道");
            if(missing)plan["warnings"].push_back(to_string(missing)+" 个输入缺少转换");
        }
    }
    void addFlow(string a,J& t){
        string b=t.at("destination"),mode=t.at("pattern");
        int x=vc(t.at("source_vc")),y=vc(t.at("destination_vc"));
        require(endpoints.count(a)&&endpoints.count(b));
        int len=num(t.at("length"),1,4096),packets=num(t.at("packets"),1);
        int f=k.flow(mode=="random"?1:mode=="burst"?2:0,num(t.at("pace"),1),num(t.at("burst"),1),packets,len);
        require(f>=0,"流量或缓冲超限");
        J fields=t.value("fields",J::object());
        if(!t.contains("fields")){
            if(t.contains("flag_program"))fields["flag"]=t.at("flag_program");
            else if(t.contains("flag"))fields["flag"]=t.at("flag");
        }
        loadFields(f,fields);
        vector<int> prev(k.count,-1),todo,targets;
        for(int i=0;i<k.count;i++){
            auto &ch=channels[i];
            if(ch.a==a&&ch.v==x){todo.push_back(i);prev[i]=i;}
            if(ch.b==b&&ch.v==y)targets.push_back(i);
        }
        int end=-1;
        for(size_t j=0;j<todo.size();j++){
            int i=todo[j];
            if(channels[i].b==b&&channels[i].v==y){end=i;break;}
            if(!k.q[i].sink)for(int o:edges[i])if(prev[o]<0){prev[o]=i;todo.push_back(o);}
        }
        if(end<0){
            string hint;
            for(int i:todo)if(!k.q[i].sink&&edges[i].empty())hint+=" "+channels[i].b+" 输入 "+channels[i].id;
            throw runtime_error(a+" 到 "+b+" 不可达，请检查转换"+hint.substr(0,240));
        }
        vector<int> path;
        for(int i=end;;i=prev[i]){path.push_back(i);if(prev[i]==i)break;}
        int last=-1;
        for(auto it=path.rbegin();it!=path.rend();++it){
            if(last>=0&&programs.empty()){
                int next=k.localNext(last,*it);
                while(next!=*it){
                    require(next>=k.physical&&k.hop(next)==0,"内部路径无效或过长");
                    next=k.localNext(next,*it);
                }
            }
            require(k.hop(*it)==0,"路径过长");last=*it;
        }
        if(!programs.empty()){
            op(0,-2,f,0,nodes.at(a),nodes.at(b));
            vector<bool> seen(k.count);
            for(int i:targets){seen[i]=true;op(0,-3,f,i,-2);}
            for(size_t j=0;j<targets.size();j++)for(int i:back[targets[j]])if(!seen[i]&&!k.q[i].sink){
                seen[i]=true;targets.push_back(i);
                if(!k.nodeOf[i])op(0,-3,f,i,targets[j]);
            }
        }
        auto label=[](string s,int v){return s+" / "+(v<0?"单通道":to_string(v));};
        plan["flows"].push_back({{"source",label(a,x)},{"destination",label(b,y)},{"args",{0,0,0,packets}},{"origin",label(a,x)},{"fields",fields},{"length",len}});
    }
    struct Frame {
        int tick,sent,done,idle;
        vector<int> pushed,taken,stalled;
    };
    Frame history[20];
    void record(){
        auto &h=history[(k.tick-1)%20];
        h.tick=k.tick;h.sent=k.injected;h.done=k.delivered;h.idle=k.idle;
        h.pushed.clear();h.taken.clear();h.stalled.clear();
        for(int i=0;i<k.count;i++){
            const auto &q=k.q[i];
            if(q.pushed)h.pushed.push_back(i);
            if(q.taken)h.taken.push_back(i);
            if(q.stalled)h.stalled.push_back(i);
        }
    }
    J diagnostic(){
        J info={{"cycle",k.tick},{"history",J::array()},{"lastStep",J::array()},
                {"arbiters",J::array()},{"candidates",J::array()},{"reservations",J::array()}};
        for(int t=max(0,k.tick-20);t<k.tick;t++){
            const auto &h=history[t%20];
            info["history"].push_back({{"cycle",h.tick},{"injected",h.sent},{"delivered",h.done},{"idle",h.idle},
                {"enqueued",h.pushed},{"dequeued",h.taken},{"stalled",h.stalled}});
        }
        for(int i=0;i<k.count;i++){
            if(!edges[i].empty())info["candidates"].push_back({i,edges[i]});
            const auto &q=k.q[i];
            if(k.reserved[i])info["reservations"].push_back({i,k.reserved[i]});
            if(!q.stalled&&!q.taken)continue;
            auto &d=k.lastDecision[i];
            int target=d.target;
            if(k.nf&&!k.programmed&&d.out>=0){
                auto &f=k.flows[d.flow];
                for(int j=f.start;j+1<f.end;j++)if(k.route[j]==i){
                    for(int z=j+1;z<f.end;z++)if(k.route[z]<k.physical){target=k.route[z];break;}
                    break;
                }
            }
            string reason=d.reason;
            if(q.stalled&&reason.empty())reason=k.rxHeld[i]?"receiver":q.gated?"dependency":q.sink?"sink_busy":"no_route";
            info["lastStep"].push_back({{"queue",i},{"target",target},{"next",d.out},{"flow",d.flow},
                {"serial",d.seq},{"moved",q.taken},{"blockedBy",reason}});
        }
        for(auto &m:k.merges){
            vector<int> inputs(m.inputs,m.inputs+m.size),requests;
            for(int i:inputs)if(k.lastDecision[i].out==m.out)requests.push_back(i);
            info["arbiters"].push_back({{"output",m.out},{"inputs",inputs},{"requests",requests},
                {"selected",k.winner[m.out]-1},{"granted",k.q[m.out].pushed},
                {"roundRobin",m.rotate},{"nextCursor",m.cursor}});
        }
        return info;
    }
    J advance(bool single,int watch=-1,bool inspect=false,bool dump=false,int stopAt=0,int stall=0){
        int batch=single?1:min((cycles+99)/100,max(1,100000/(k.count+k.nr+k.pc+k.nf+1)));
        string trigger;
        if(!inspect)for(int i=0;i<batch&&k.tick<cycles;i++){
            k.step(period,duration);record();
            if(k.tick==stopAt)trigger="cycle";
            else if(stall>0&&k.idle==stall)trigger="stall";
            if(!trigger.empty())break;
        }
        J res={{"flows",J::array()},{"states",J::array()},{"stats",J::array()}};
        bool capture=dump||!trigger.empty()||k.tick==cycles;
        if(capture)res["diagnostic"]=diagnostic();
        if(!trigger.empty())res["trigger"]=trigger;
        // Only transmit the selected FIFO while running. Preserve all final queues
        // in the client before the server releases the completed session.
        res["buffers"]=J::object();
        res["bufferFields"]=J::object();
        res["traceable"]=k.storage<=Kernel::MaxSlots;
        if(k.storage<=Kernel::MaxSlots)for(int i=0;i<k.count;i++){
            if(i!=watch&&!capture)continue;
            auto &q=k.q[i];
            if(!q.used)continue;
            auto &items=res["buffers"][to_string(i)]=J::array();
            auto &values=res["bufferFields"][to_string(i)]=J::array();
            for(int j=0;j<q.used;j++){
                int s=k.base[i]+(k.head[i]+j)%q.capacity;
                items.push_back(k.nf?k.owner[k.slots[s]]:k.slots[s]);
                items.push_back(k.serial[s]);
                if(k.nf&&!k.injectedAt.empty()){
                    int f=k.owner[k.slots[s]];
                    const auto &defs=plan["flows"][f]["fields"];
                    J fields=J::object();
                    for(auto it=defs.begin();it!=defs.end();++it)
                        fields[it.key()]=k.packetValue(f,fieldIds.at(it.key()),k.serial[s],k.injectedAt[s]);
                    values.push_back(move(fields));
                }
            }
        }
        for(int i=-1;i<k.count;i++){
            J row=J::array();for(int j=0;j<(i<0?4:8);j++)row.push_back(k.statValue(i,j));
            res["stats"].push_back(move(row));
        }
        for(int i=0;i<k.nf;i++)res["flows"].push_back({k.flowValue(i,0),k.flowValue(i,1)});
        for(size_t i=0;i<plan["states"].size();i++)res["states"].push_back(k.stateValue(i));
        return res;
    }
};
