#include "registry.hpp"
#include <iostream>
#include <stdexcept>
int main(int argc,char** argv){
    if(argc!=3)return 2;
    auto warn=[](std::string const& s){std::cerr<<s<<'\n';};
    if(std::string_view(argv[2])=="config"){
        auto c=tli::readConfig(argv[1],warn);std::cout<<c.loot.gunChance<<' '<<c.loot.ammoChance<<' '<<c.loot.starter<<' '<<c.additional<<'\n';return 0;
    }
    auto d=tli::discover(argv[1],std::string_view(argv[2])=="all",warn);tli::Prepared p(d.registry);
    if(!p.valid)return 3;
    std::cout<<"summary\t"<<d.packs<<'\t'<<p.guns.size()<<'\t'<<p.ammo.size()<<'\t'<<d.skipped<<'\t'<<p.starterReady<<'\n';
    for(auto const& a:d.registry.ammo)std::cout<<"ammo\t"<<a.id<<'\t'<<a.limit<<'\n';
    for(auto const& g:d.registry.guns){std::cout<<"gun\t"<<g.id<<'\t'<<g.ammo<<'\t'<<g.mode<<'\t'<<g.builtins.size();for(auto const& [k,v]:g.builtins)std::cout<<'\t'<<k<<'='<<v;std::cout<<'\n';}
}
