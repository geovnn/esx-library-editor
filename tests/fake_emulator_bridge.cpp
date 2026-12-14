// Test child process for lifecycle/protocol failures, not an emulator.
#include <chrono>
#include <fstream>
#include <iostream>
#include <string>
#include <thread>
int main(int argc,char** argv) {
    int index=0;std::string esx;
    for(int i=1;i+1<argc;i+=2) {std::string key=argv[i];if(key=="--index") index=std::stoi(argv[i+1]);if(key=="--esx") esx=argv[i+1];}
    if(index==1) {std::cout<<"ESXEMU\t1\tERROR\ttest device unavailable\n"<<std::flush;return 1;}
    if(index==2) {std::cout<<"ESXEMU\t2\tPLAYING\twrong version\n"<<std::flush;return 0;}
    if(index==3) return 7;
    if(index==4) {std::this_thread::sleep_for(std::chrono::seconds(30));return 0;}
    std::ifstream file(esx,std::ios::binary);file.seekg(0x200);char name[8];file.read(name,8);
    std::cout<<"ESXEMU\t1\tLOADING\tboot\nESXEMU\t1\tPLAYING\t"<<std::string(name,8)<<" | A.01\n"<<std::flush;
    if(index==5) {std::cout<<"ESXEMU\t1\tFINISHED\tcomplete\nESXEMU\t1\tSTOPPED\tcomplete\n"<<std::flush;return 0;}
    std::string command;std::getline(std::cin,command);return 0;
}
