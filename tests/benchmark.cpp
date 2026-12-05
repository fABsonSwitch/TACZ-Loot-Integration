// Standalone planner benchmark; does not measure native hook or Minecraft FPS.
#include "loot.hpp"
#include <chrono>
#include <iostream>
#include <algorithm>
using namespace tli;
using Clock=std::chrono::steady_clock;
int main(){
    for(int count:{133,10000}){
        Registry r;
        for(auto [g,a]:whitelist)r.guns.push_back({std::string(g),std::string(a),"SEMI",false});
        r.ammo={{"tacz:9mm",60},{"tacz:45acp",60}};
        for(int i=0;i<count-5;++i){auto id="fixture:long_identifier_"+std::to_string(i);r.ammo.push_back({id+"_ammo",1+i%64});r.guns.push_back({id+"_gun",id+"_ammo","SEMI",false});}
        auto t=Clock::now();Prepared p(std::move(r));auto startup=std::chrono::duration<double,std::micro>(Clock::now()-t).count();
        for(double chance:{1.,100.}){
            std::mt19937 rng(420);Settings s;s.gunChance=chance;
            std::vector<double> times;times.reserve(100000);std::size_t checksum=0;double total=0;
            for(int i=0;i<100000;++i){auto start=Clock::now();auto x=plan(p,s,true,false,false,27,rng);auto elapsed=std::chrono::duration<double,std::nano>(Clock::now()-start).count();times.push_back(elapsed);total+=elapsed;checksum+=x.rewards.size();}
            std::sort(times.begin(),times.end());
            std::cout<<count<<" guns chance="<<chance<<" startup_us="<<startup<<" mean_ns="<<total/times.size()<<" p50="<<times[50000]<<" p95="<<times[95000]<<" p99="<<times[99000]<<" max="<<times.back()<<" checksum="<<checksum<<'\n';
        }
    }
}
