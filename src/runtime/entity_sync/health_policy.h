#pragma once
#include <cstdint>
#include <cstddef>
#include <vector>
namespace dsr::player_mimic::entity_sync {
using Words=std::vector<int32_t>;
inline constexpr size_t kMaxRows=128,kMaxSlots=4096;
inline constexpr int32_t kTrialMap=0x0a010000;
inline bool Valid(const Words& v){
    if(v.size()<3||(v.size()-3)%4||(v.size()-3)/4>kMaxRows||v[0]<=0||
       v[1]<0||v[1]>int32_t(kMaxSlots)||v[2]<0||v[2]>v[1]||
       size_t(v[1]-v[2])!=(v.size()-3)/4)return false;
    int32_t last=-1;
    for(size_t i=3;i<v.size();i+=4){
        if(v[i]<=last||v[i]>=(29<<11)||v[i+1]<0||
           v[i+3]<=0||v[i+3]>10000000||v[i+2]<0||v[i+2]>v[i+3])return false;
        last=v[i];
    }
    return true;
}
inline bool SameCatalog(const Words& a,const Words& b){
    if(!Valid(a)||!Valid(b)||a.size()!=b.size()||a[0]!=kTrialMap||
       b[0]!=a[0]||a[2]||b[2]||a[1]!=b[1])return false;
    for(size_t i=3;i<a.size();i+=4)
        if(a[i]!=b[i]||a[i+1]!=b[i+1]||a[i+3]!=b[i+3])return false;
    return true;
}
inline bool UniqueSecondary(const Words& v,size_t i){
    if(i<3||i+3>=v.size()||v[i+1]<=0)return false;
    for(size_t j=3;j<v.size();j+=4)if(j!=i&&v[j+1]==v[i+1])return false;
    return true;
}
inline bool NonfatalChange(int32_t local,int32_t remote,int32_t max){
    return max>0&&local>0&&remote>0&&local<=max&&remote<=max&&local!=remote;
}
}
