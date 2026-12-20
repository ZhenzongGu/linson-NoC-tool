#include "model.hpp"
#include "assets.hpp"
#include <sys/socket.h>
#include <arpa/inet.h>
#include <unistd.h>
#include <sys/syscall.h>
using Clock=chrono::steady_clock;
struct Session {
    mutex lock;
    unique_ptr<Run> run;
    Clock::time_point last=Clock::now();
};
mutex registry,jobs;
condition_variable wake;
deque<int> pending;
map<string,shared_ptr<Session>> sessions;
int maxSessions=64, workers=4, idleSeconds=1200;
void reap(){
    while(true){
        this_thread::sleep_for(chrono::seconds(min(10,idleSeconds)));
        lock_guard guard(registry);
        for(auto it=sessions.begin();it!=sessions.end();){
            auto& s=it->second;
            if(s.use_count()==1 && Clock::now()-s->last>=chrono::seconds(idleSeconds))it=sessions.erase(it);
            else ++it;
        }
    }
}
string token(){
    unsigned char buf[16];
    size_t used=0;
#ifdef SYS_getrandom
    while(used<sizeof buf){
        auto n=syscall(SYS_getrandom,buf+used,sizeof buf-used,0);
        if(n<0&&errno==EINTR)continue;
        if(n<0&&errno==ENOSYS)break;
        require(n>0,"系统随机数读取失败");
        used+=size_t(n);
    }
#endif
    if(used<sizeof buf){
        std::ifstream randomDevice("/dev/urandom",std::ios::binary);
        require(bool(randomDevice.read(reinterpret_cast<char*>(buf+used),sizeof buf-used)),
                "无法读取 /dev/urandom");
    }
    string s;for(auto c:buf){s+="0123456789abcdef"[c>>4];s+="0123456789abcdef"[c&15];}return s;
}
void reply(int fd,int status,string type,string_view body){
    string h="HTTP/1.1 "+to_string(status)+(status==200?" OK":" Error")+"\r\nConnection: close\r\nCache-Control: no-store\r\nX-Content-Type-Options: nosniff\r\nContent-Type: "+type+"; charset=utf-8\r\nContent-Length: "+to_string(body.size())+"\r\n\r\n";
    for(string_view chunk:{string_view(h),body})while(!chunk.empty()){
        ssize_t n=send(fd,chunk.data(),chunk.size(),MSG_NOSIGNAL);if(n<=0)return;chunk.remove_prefix(n);
    }
}
void handle(int fd){
    timeval timeout{4,0};
    setsockopt(fd,SOL_SOCKET,SO_RCVTIMEO,&timeout,sizeof timeout);
    setsockopt(fd,SOL_SOCKET,SO_SNDTIMEO,&timeout,sizeof timeout);
    string data;char buf[8192];auto now=Clock::now();
    auto readMore=[&](){
        require(Clock::now()-now<chrono::seconds(10));
        auto n=recv(fd,buf,sizeof buf,0);require(n>0);data.append(buf,n);
    };
    size_t cut;
    while((cut=data.find("\r\n\r\n"))==string::npos){require(data.size()<16384);readMore();}
    istringstream headers(data.substr(0,cut));
    string method,path,line;headers>>method>>path;getline(headers,line);
    path=path.substr(0,path.find('?'));
    if(method=="GET"){
        if(path=="/"||path=="/index.html")return reply(fd,200,"text/html",index_html);
        if(path=="/traffic.js")return reply(fd,200,"text/javascript",traffic_js);
        if(path=="/routing.js")return reply(fd,200,"text/javascript",routing_js);
        if(path=="/simulation.js")return reply(fd,200,"text/javascript",simulation_js);
    }
    if(method!="POST"||(path!="/run"&&path!="/check"&&path!="/close"))return reply(fd,404,"text/plain","Not found");
    map<string,string> fields;
    while(getline(headers,line)){
        if(!line.empty()&&line.back()=='\r')line.pop_back();
        size_t colon=line.find(':');require(colon!=string::npos);
        auto name=line.substr(0,colon);for(char& ch:name)ch=tolower((unsigned char)ch);
        string value=line.substr(colon+1);value.erase(0,value.find_first_not_of(" \t"));
        fields[name]=value;
    }
    require(fields["content-type"]=="application/json"&&!fields.count("transfer-encoding"));
    if(fields.count("origin"))require(fields["origin"]=="http://"+fields["host"]||fields["origin"]=="https://"+fields["host"]);
    size_t len=stoul(fields.at("content-length"));require(len<=4*1024*1024,"请求过大");
    while(data.size()<cut+4+len)readMore();
    auto req=J::parse(data.substr(cut+4,len),[](int depth,J::parse_event_t,J&){require(depth<40);return true;});
    string id=req.value("session","");
    if(path=="/close"){
        {lock_guard guard(registry);sessions.erase(id);}
        return reply(fd,200,"application/json","{}");
    }
    if(path=="/check"){
        auto run=make_unique<Run>();run->init(req,true);
        if(req.contains("preview"))return reply(fd,200,"application/json",run->plan.at("paths").dump());
        return reply(fd,200,"application/json","{}");
    }
    bool fresh=id.empty();
    shared_ptr<Session> session;
    {
        lock_guard guard(registry);
        if(fresh){
            require(sessions.size()<size_t(maxSessions),"仿真会话已满，请稍后再试");
            do{id=token();}while(sessions.count(id));
            session=make_shared<Session>();sessions.emplace(id,session);
        }else{
            require(sessions.count(id),"会话已结束，请重置仿真");
            session=sessions.at(id);
        }
    }
    unique_lock exclusive(session->lock,try_to_lock);
    require(exclusive.owns_lock(),"本次仿真正在计算");
    J res;
    try{
        if(fresh){
            session->run=make_unique<Run>();
            session->run->init(req,false);
        }
        auto &run=*session->run;
        res=run.advance(req.value("single",false),req.value("watch",-1),req.value("inspect",false),
                        req.value("dump",false),req.value("stopAt",0),req.value("stall",0));
        if(fresh)res["plan"]=run.plan;
        res["session"]=id;
        lock_guard guard(registry);
        session->last=Clock::now();
        if(run.k.tick==run.cycles)sessions.erase(id);
    }catch(...){
        lock_guard guard(registry);sessions.erase(id);throw;
    }
    exclusive.unlock();
    reply(fd,200,"application/json",res.dump());
}
void worker(){
    while(true){
        unique_lock guard(jobs);
        wake.wait(guard,[]{return !pending.empty();});
        int fd=pending.front();pending.pop_front();guard.unlock();
        try{handle(fd);}
        catch(const exception& e){
            string message=dynamic_cast<const runtime_error*>(&e)?e.what():"请求或脚本参数无效";
            reply(fd,400,"application/json",J{{"error",message}}.dump(-1,' ',false,J::error_handler_t::replace));
        }
        close(fd);
    }
}
int main(int argc,char**argv){
    string address="127.0.0.1";int port=8765;
    for(int i=1;i<argc;i++){
        string opt=argv[i];
        if(opt=="--bind"&&i+1<argc)address=argv[++i];
        else if(opt=="--port"&&i+1<argc)port=atoi(argv[++i]);
        else if(opt=="--max-sessions"&&i+1<argc)maxSessions=atoi(argv[++i]);
        else if(opt=="--threads"&&i+1<argc)workers=atoi(argv[++i]);
        else if(opt=="--timeout"&&i+1<argc)idleSeconds=atoi(argv[++i]);
        else {cerr<<"noc-tool [--bind IP] [--port PORT] [--threads N] [--max-sessions N] [--timeout seconds]\n";return 1;}
    }
    if(workers<1||workers>32||maxSessions<1||maxSessions>128||idleSeconds<1||idleSeconds>86400)return 1;
    int server=socket(AF_INET,SOCK_STREAM,0),yes=1;
    setsockopt(server,SOL_SOCKET,SO_REUSEADDR,&yes,sizeof yes);
    sockaddr_in sa{};sa.sin_family=AF_INET;sa.sin_port=htons(port);
    if(port<1||port>65535||inet_pton(AF_INET,address.c_str(),&sa.sin_addr)!=1||bind(server,(sockaddr*)&sa,sizeof sa)||listen(server,32)){
        perror("listen");return 1;
    }
    cerr<<"NoC C++ http://"<<address<<":"<<port<<"/\n";
    for(int i=0;i<workers;i++)thread(worker).detach();
    thread(reap).detach();
    while(true){
        int fd=accept(server,nullptr,nullptr);if(fd<0)continue;
        unique_lock guard(jobs);
        if(pending.size()>=128){guard.unlock();close(fd);continue;}
        pending.push_back(fd);guard.unlock();wake.notify_one();
    }
}
