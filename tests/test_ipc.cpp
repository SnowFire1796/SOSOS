#include "sosos/ipc.hpp"
#include <cassert>
using namespace sosos::ipc;
int main() {
 Mailbox<2U> box; Message in{}; in.sender=7ULL; in.message_id=42U; in.length=3U;
 in.payload[0]='I'; in.payload[1]='P'; in.payload[2]='C';
 assert(box.empty()); assert(box.send(in)); assert(box.size()==1U);
 assert(box.send(in)); assert(box.full()); assert(!box.send(in));
 Message out{}; assert(box.receive(&out)); assert(out.sender==7ULL);
 assert(out.message_id==42U && out.length==3U && out.payload[2]=='C');
 assert(box.receive(&out)); assert(!box.receive(&out)); assert(!box.receive(nullptr));
 in.length=65U; assert(!box.send(in));
 Message hostile{};hostile.length=0xFFFFU;assert(!valid_message(hostile));
 assert(!permits(0U,Transfer));
 assert(permits(static_cast<uint8_t>(Send|Receive),Send));
 assert(!permits(static_cast<uint8_t>(Send),Receive));
}
