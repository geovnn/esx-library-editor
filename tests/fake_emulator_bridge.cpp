// Controlled child for session/protocol failures; it does not emulate firmware.
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <thread>
#include <vector>
#ifdef _WIN32
#include <process.h>
#else
#include <unistd.h>
#endif
int main(int argc,char** argv) {
    int index=0;std::string esx,session,root,id="1",previous;bool sync=false;
    for(int i=1;i+1<argc;i+=2) {std::string key=argv[i];if(key=="--index") index=std::stoi(argv[i+1]);if(key=="--esx") esx=argv[i+1];if(key=="--request") id=argv[i+1];if(key=="--session") session=argv[i+1];if(key=="--root") root=argv[i+1];}
    std::ofstream(root+"/fake-sessions.txt",std::ios::app)<<session<<'\n';
#ifdef _WIN32
    const auto pid=_getpid();
#else
    const auto pid=getpid();
#endif
    auto send=[&](const std::string& request,const std::string& state,const std::string& message){std::cout<<"ESXEMU\t3\t"<<request<<'\t'<<state<<'\t'<<message<<'\n'<<std::flush;};
    auto play=[&] {
        if(index==1) {send(id,"ERROR","test device unavailable");return false;}
        if(index==2) {std::cout<<"ESXEMU\t99\t"<<id<<"\tPLAYING\twrong version\n"<<std::flush;return false;}
        if(index==3) return false;
        if(index==6) return true; // Boot interrupted before its first status.
        if(index==4) {std::this_thread::sleep_for(std::chrono::seconds(30));return false;}
        std::ifstream file(esx,std::ios::binary);file.seekg(0x200);char name[8];file.read(name,8);
        if(!file) {send(id,"ERROR","missing snapshot");return false;}
        file.seekg(0x24);char clock=1;file.read(&clock,1);if(clock!=0) {send(id,"ERROR","preview clock is not internal");return false;}
        int files=0;for(const auto& item:std::filesystem::directory_iterator(session)) if(item.path().extension()==".esx") ++files;
        if(files>2) {send(id,"ERROR","unbounded snapshots");return false;}
        if(!previous.empty()) send(previous,"FINISHED","late finish from superseded request");
        send(id,sync?"SYNCED":"LOADING",sync?"applied":"selection");send(id,"PLAYING",std::string(name,8)+" | pid="+std::to_string(pid));previous=id;
        if(index==5) send(id,"FINISHED","complete");return true;
    };
    if(!play()) return 7;
    std::string line;while(std::getline(std::cin,line)) {
        std::istringstream input(line);std::vector<std::string> p;std::string value;while(std::getline(input,value,'\t')) p.push_back(value);
        if(p.size()==2 && p[0]=="STOP") {if(!previous.empty()) send(previous,"PLAYING","late audio status");send(p[1],"STOPPED","idle");}
        else if(p.size()==8 && (p[0]=="PLAY" || p[0]=="SYNC")) {sync=p[0]=="SYNC";id=p[1];index=std::stoi(p[3]);esx=(std::filesystem::path(session)/p[7]).string();if(!play()) return 7;}
        else return 8;
    }
}
