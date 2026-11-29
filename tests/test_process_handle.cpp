#include "sosos/process_handle.hpp"
#include <cassert>
int main() {
 const uint64_t h=sosos::make_process_handle(3U,9U); uint32_t slot=0U,generation=0U;
 assert(h!=0ULL); assert(sosos::decode_process_handle(h,16U,&slot,&generation));
 assert(slot==3U && generation==9U); assert(!sosos::decode_process_handle(h,3U,&slot,&generation));
 assert(!sosos::decode_process_handle(0ULL,16U,&slot,&generation));
 assert(sosos::make_process_handle(0U,0U)==0ULL);
 assert(!sosos::decode_process_handle(h,16U,nullptr,&generation));
}
