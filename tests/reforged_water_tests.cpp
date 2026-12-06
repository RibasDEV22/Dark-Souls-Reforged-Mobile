#include "hle/nvn/reforged_water/policy.h"
#include <cassert>
#include <cstdio>
#include <fstream>
int main(){
    using namespace dsr::reforged_water;
    const std::string build(64,'a'), path="reforged_water_profile_test.txt";
    {std::ofstream f(path);f<<build<<" 123 456 4 5 6 1 2 RG_UNORM_REPEAT\n";
     f<<build<<" 123 456 4 5 6 1 32 RG_UNORM_REPEAT\n";
     f<<build<<" 123 456 4 5 6 1 2 WRONG\n";
     f<<build<<" 123 456 4 5 6 1 2 RG_UNORM_REPEAT extra\n";}
    auto p=Load(path,build);assert(p.size()==1);
    assert(p[0].Matches(0x123,0x456,4,5,6,1));
    assert(!p[0].Matches(0x123,0x457,4,5,6,1));
    assert(!p[0].Matches(0x123,0x456,4,5,7,1));
    assert(!p[0].Matches(0x123,0x456,4,5,6,0));
    assert(Load(path,std::string(64,'b')).empty());
    std::remove(path.c_str());assert(Load(path,build).empty());
}
