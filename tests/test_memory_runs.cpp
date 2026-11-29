#include "sosos/pmm_ranges.hpp"
#include <cassert>
#include <cstdint>
#include <iostream>
int main(){
 using sosos::memory::find_free_run;
 uint8_t map[32];for(auto& b:map)b=0xFFU;
 for(uint64_t p=16U;p<128U;++p)map[p>>3U]&=static_cast<uint8_t>(~(1U<<(p&7U)));
 assert(find_free_run(map,16U,128U,8U,8U)==16U);
 assert(find_free_run(map,17U,128U,8U,8U)==24U);
 map[2]|=static_cast<uint8_t>(1U<<4U);
 assert(find_free_run(map,16U,128U,8U,8U)==24U);
 assert(find_free_run(map,16U,32U,17U,1U)==UINT64_MAX);
 assert(find_free_run(map,16U,32U,0U,1U)==UINT64_MAX);
 assert(find_free_run(map,16U,32U,1U,0U)==UINT64_MAX);
 assert(find_free_run(nullptr,0U,32U,1U,1U)==UINT64_MAX);
 for(uint64_t first=0U;first<128U;++first)for(uint64_t count=1U;count<24U;++count){
  const uint64_t result=find_free_run(map,first,128U,count,3U);
  if(result!=UINT64_MAX){assert(result>=first&&result+count<=128U&&result%3U==0U);
   for(uint64_t i=0U;i<count;++i)assert((map[(result+i)>>3U]&(1U<<((result+i)&7U)))==0U);}
 }
 std::cout<<"PASS: contiguous physical-page run search and hostile bounds sweep\n";
}
