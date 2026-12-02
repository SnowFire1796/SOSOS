#include "sosos/ipc.hpp"
#include "sosos/kernel.hpp"
#include "sosos/process.hpp"
namespace sosos::ipc {
namespace {
struct InterruptGuard {
 bool restore;
 InterruptGuard() noexcept { uint64_t f; __asm__ volatile("pushfq; popq %0; cli":"=r"(f)::"memory"); restore=(f&(1ULL<<9U))!=0U; }
 ~InterruptGuard() noexcept { if(restore)__asm__ volatile("sti":::"memory"); }
};
constexpr uint32_t kInitialEndpointCapacity=8U,kInitialGrantCapacity=16U,kWaiterCapacity=4U,kPerProcessGrantLimit=4U;
struct Endpoint{bool used;uint32_t generation;uint32_t owner_pid;uint64_t handle;Mailbox<8U> mailbox;uint32_t waiters[kWaiterCapacity];uint32_t send_waiters[kWaiterCapacity];uint64_t receive_deadlines[kWaiterCapacity];uint64_t send_deadlines[kWaiterCapacity];};
struct Grant{bool used;uint64_t endpoint;uint32_t process_id;uint8_t rights;};
Endpoint* endpoints=nullptr;uint32_t endpoint_capacity=0U;
Grant* grants=nullptr;uint32_t grant_capacity=0U;uint64_t test_endpoint=0U;
bool ensure_endpoint_capacity(uint32_t required) noexcept {
 if(required<=endpoint_capacity)return true;
 uint32_t next_capacity=endpoint_capacity==0U?kInitialEndpointCapacity:endpoint_capacity;
 while(next_capacity<required){
  if(next_capacity>UINT32_MAX/2U){next_capacity=required;break;}
  next_capacity*=2U;
 }
 if(next_capacity>UINT32_MAX/sizeof(Endpoint))return false;
 auto* next=static_cast<Endpoint*>(
  pmm_heap_allocate(static_cast<uint64_t>(next_capacity)*sizeof(Endpoint)));
 if(next==nullptr)return false;
 for(uint32_t i=0U;i<next_capacity;++i)
  next[i]=i<endpoint_capacity?endpoints[i]:Endpoint{};
 if(endpoints!=nullptr&&!pmm_heap_release(endpoints)){
  (void)pmm_heap_release(next);return false;
 }
 endpoints=next;endpoint_capacity=next_capacity;return true;
}
bool ensure_grant_capacity(uint32_t required) noexcept {
 if(required<=grant_capacity)return true;
 uint32_t next_capacity=grant_capacity==0U?kInitialGrantCapacity:grant_capacity;
 while(next_capacity<required){
  if(next_capacity>UINT32_MAX/2U){next_capacity=required;break;}
  next_capacity*=2U;
 }
 if(next_capacity>UINT32_MAX/sizeof(Grant))return false;
 auto* next=static_cast<Grant*>(
  pmm_heap_allocate(static_cast<uint64_t>(next_capacity)*sizeof(Grant)));
 if(next==nullptr)return false;
 for(uint32_t i=0U;i<next_capacity;++i)
  next[i]=i<grant_capacity?grants[i]:Grant{};
 if(grants!=nullptr&&!pmm_heap_release(grants)){
  (void)pmm_heap_release(next);return false;
 }
 grants=next;grant_capacity=next_capacity;return true;
}
Endpoint* find_endpoint(uint64_t h) noexcept{for(uint32_t i=0U;i<endpoint_capacity;++i)if(endpoints[i].used&&endpoints[i].handle==h)return &endpoints[i];return nullptr;}
uint8_t rights_for(uint64_t h,uint32_t pid) noexcept{for(uint32_t i=0U;i<grant_capacity;++i)if(grants[i].used&&grants[i].endpoint==h&&grants[i].process_id==pid)return grants[i].rights;return 0U;}
void wake_one_receiver(Endpoint& e) noexcept{for(uint32_t i=0U;i<kWaiterCapacity;++i){const uint32_t pid=e.waiters[i];if(pid==0U)continue;e.waiters[i]=0U;e.receive_deadlines[i]=0U;if(process_wake_by_id(pid))return;}}
void wake_one_sender(Endpoint& e) noexcept{for(uint32_t i=0U;i<kWaiterCapacity;++i){const uint32_t pid=e.send_waiters[i];if(pid==0U)continue;e.send_waiters[i]=0U;e.send_deadlines[i]=0U;if(process_wake_by_id(pid))return;}}
void wake_all(Endpoint& e) noexcept{for(uint32_t i=0U;i<kWaiterCapacity;++i){const uint32_t rp=e.waiters[i],sp=e.send_waiters[i];e.waiters[i]=0U;e.send_waiters[i]=0U;e.receive_deadlines[i]=0U;e.send_deadlines[i]=0U;if(rp!=0U)(void)process_wake_by_id(rp);if(sp!=0U)(void)process_wake_by_id(sp);}}
}
uint64_t create_endpoint() noexcept {
 InterruptGuard guard;
 if(!ensure_endpoint_capacity(endpoint_capacity==0U?kInitialEndpointCapacity:endpoint_capacity))return 0U;
 uint32_t index=0U;
 while(index<endpoint_capacity&&endpoints[index].used)++index;
 if(index==endpoint_capacity){
  if(endpoint_capacity==UINT32_MAX||!ensure_endpoint_capacity(endpoint_capacity+1U))return 0U;
 }
 Endpoint& e=endpoints[index];
 if(e.generation==0U)e.generation=1U;
 e.used=true;e.owner_pid=0U;e.mailbox.reset();
 for(uint32_t j=0U;j<kWaiterCapacity;++j){
  e.waiters[j]=0U;e.send_waiters[j]=0U;
  e.receive_deadlines[j]=0U;e.send_deadlines[j]=0U;
 }
 e.handle=(static_cast<uint64_t>(e.generation)<<32U)|(static_cast<uint64_t>(index)+1ULL);
 return e.handle;
}
uint64_t create_endpoint_for(uint32_t pid,uint8_t rights) noexcept {
 InterruptGuard guard;
 if(pid==0U||rights==0U||(rights&static_cast<uint8_t>(~(Send|Receive|Transfer|Cancel)))!=0U)return 0U;
 const uint64_t endpoint=create_endpoint();
 if(endpoint==0U)return 0U;
 Endpoint* created=find_endpoint(endpoint);
 if(created==nullptr)return 0U;
 created->owner_pid=pid;
 if(!grant(endpoint,pid,rights)){(void)close_endpoint(endpoint);return 0U;}
 return endpoint;
}
bool grant(uint64_t h,uint32_t pid,uint8_t rights) noexcept {
 InterruptGuard guard;
 if(find_endpoint(h)==nullptr||pid==0U||!process_exists(pid)||
    (rights&static_cast<uint8_t>(~(Send|Receive|Transfer|Cancel)))!=0U||rights==0U)return false;
 uint32_t owned=0U;
 for(uint32_t i=0U;i<grant_capacity;++i)if(grants[i].used&&grants[i].process_id==pid){
  if(grants[i].endpoint==h){grants[i].rights=rights;return true;}
  ++owned;
 }
 if(owned>=kPerProcessGrantLimit)return false;
 if(!ensure_grant_capacity(grant_capacity==0U?kInitialGrantCapacity:grant_capacity))return false;
 uint32_t index=0U;
 while(index<grant_capacity&&grants[index].used)++index;
 if(index==grant_capacity){
  if(grant_capacity==UINT32_MAX||!ensure_grant_capacity(grant_capacity+1U))return false;
 }
 grants[index]={true,h,pid,rights};
 return true;
}
bool send(uint64_t h,uint32_t pid,const Message& m) noexcept{
 InterruptGuard guard;
 Endpoint* e=find_endpoint(h);if(e==nullptr||!permits(rights_for(h,pid),Send)||!valid_message(m)||!e->mailbox.send(m))return false;wake_one_receiver(*e);return true;
}
bool receive(uint64_t h,uint32_t pid,Message* m) noexcept{
 InterruptGuard guard;
 Endpoint* e=find_endpoint(h);if(e==nullptr||!permits(rights_for(h,pid),Receive))return false;if(!e->mailbox.receive(m))return false;wake_one_sender(*e);return true;
}
bool register_receiver_wait(uint64_t h,uint32_t pid,uint64_t timeout) noexcept{
 InterruptGuard guard;
 Endpoint* e=find_endpoint(h);if(e==nullptr||pid==0U||!permits(rights_for(h,pid),Receive)||!e->mailbox.empty())return false;
 for(uint32_t i=0U;i<kWaiterCapacity;++i)if(e->waiters[i]==pid)return true;
 for(uint32_t i=0U;i<kWaiterCapacity;++i) {
  if(e->waiters[i]==0U){
   const uint64_t now=timer_ticks();
   e->waiters[i]=pid;
   e->receive_deadlines[i]=timeout==UINT64_MAX?0U:
       (timeout>UINT64_MAX-now?UINT64_MAX:now+timeout);
   serial_write("SOSOS: DEBUG: IPC receiver wait registered\n");
   return true;
  }
 }
 return false;
}

bool register_sender_wait(uint64_t h,uint32_t pid,uint64_t timeout) noexcept{
 InterruptGuard guard;
 Endpoint* e=find_endpoint(h);
 if(e==nullptr||pid==0U||!permits(rights_for(h,pid),Send)||!e->mailbox.full())return false;
 for(uint32_t i=0U;i<kWaiterCapacity;++i)if(e->send_waiters[i]==pid)return true;
 for(uint32_t i=0U;i<kWaiterCapacity;++i) {
  if(e->send_waiters[i]==0U){
   const uint64_t now=timer_ticks();
   e->send_waiters[i]=pid;
   e->send_deadlines[i]=timeout==UINT64_MAX?0U:
       (timeout>UINT64_MAX-now?UINT64_MAX:now+timeout);
   return true;
  }
 }
 return false;
}
bool transfer(uint64_t h,uint32_t from,uint32_t to,uint8_t rights) noexcept{
 InterruptGuard guard;
 if(to==0U||from==0U||from==to||rights==0U||
    (rights&static_cast<uint8_t>(~(Send|Receive|Transfer|Cancel)))!=0U)return false;
 const uint8_t source=rights_for(h,from);
 if(!permits(source,Transfer)||(rights&static_cast<uint8_t>(~source))!=0U)return false;
 return grant(h,to,rights);
}

bool cancel_wait(uint64_t h,uint32_t actor,uint32_t target) noexcept{
 InterruptGuard guard;Endpoint* e=find_endpoint(h);
 if(e==nullptr||actor==0U||target==0U||!permits(rights_for(h,actor),Cancel))return false;
 bool removed=false;
 for(uint32_t i=0U;i<kWaiterCapacity;++i){
  if(e->waiters[i]==target){e->waiters[i]=0U;e->receive_deadlines[i]=0U;removed=true;}
  if(e->send_waiters[i]==target){e->send_waiters[i]=0U;e->send_deadlines[i]=0U;removed=true;}
 }
 if(removed){
  serial_write("SOSOS: DEBUG: IPC cancel matched waiter\n");
  process_mark_ipc_cancelled(target);
  const bool woke=process_wake_by_id(target);
  serial_write(woke?"SOSOS: DEBUG: IPC cancel wake succeeded\n":"SOSOS: DEBUG: IPC cancel wake failed\n");
 }else serial_write("SOSOS: DEBUG: IPC cancel found no waiter\n");
 return removed;
}
void tick() noexcept{
 InterruptGuard guard;const uint64_t now=timer_ticks();
 for(uint32_t e=0U;e<endpoint_capacity;++e)if(endpoints[e].used){
  for(uint32_t i=0U;i<kWaiterCapacity;++i){
   const uint32_t receiver=endpoints[e].waiters[i];
   const uint64_t rd=endpoints[e].receive_deadlines[i];
   if(receiver!=0U&&rd!=0U&&now>=rd){
    endpoints[e].waiters[i]=0U;endpoints[e].receive_deadlines[i]=0U;
    process_mark_ipc_timeout(receiver);(void)process_wake_by_id(receiver);
   }
   const uint32_t sender=endpoints[e].send_waiters[i];
   const uint64_t sd=endpoints[e].send_deadlines[i];
   if(sender!=0U&&sd!=0U&&now>=sd){
    endpoints[e].send_waiters[i]=0U;endpoints[e].send_deadlines[i]=0U;
    process_mark_ipc_timeout(sender);(void)process_wake_by_id(sender);
   }
  }
 }
}
bool revoke(uint64_t h,uint32_t actor,uint32_t target) noexcept{
 InterruptGuard guard;
 if(actor==0U||target==0U||actor==target||!permits(rights_for(h,actor),Transfer))return false;
 bool removed=false;for(uint32_t i=0U;i<grant_capacity;++i)if(grants[i].used&&grants[i].endpoint==h&&grants[i].process_id==target){grants[i].used=false;removed=true;}
 Endpoint* e=find_endpoint(h);if(e!=nullptr)for(uint32_t i=0U;i<kWaiterCapacity;++i){if(e->waiters[i]==target){e->waiters[i]=0U;e->receive_deadlines[i]=0U;(void)process_wake_by_id(target);}if(e->send_waiters[i]==target){e->send_waiters[i]=0U;e->send_deadlines[i]=0U;(void)process_wake_by_id(target);}}return removed;
}
bool close_endpoint(uint64_t h) noexcept{
 InterruptGuard guard;
 Endpoint* e=find_endpoint(h);if(e==nullptr)return false;wake_all(*e);
 for(uint32_t i=0U;i<grant_capacity;++i)if(grants[i].used&&grants[i].endpoint==h)grants[i].used=false;
 e->used=false;e->owner_pid=0U;e->handle=0U;e->mailbox.reset();++e->generation;if(e->generation==0U)e->generation=1U;return true;
}
void process_cleanup(uint32_t pid) noexcept{
 InterruptGuard guard;
 if(pid==0U)return;
 for(uint32_t i=0U;i<endpoint_capacity;++i)if(endpoints[i].used&&endpoints[i].owner_pid==pid){const uint64_t handle=endpoints[i].handle;(void)close_endpoint(handle);}
 for(uint32_t i=0U;i<grant_capacity;++i)if(grants[i].used&&grants[i].process_id==pid)grants[i].used=false;
 for(uint32_t i=0U;i<endpoint_capacity;++i)for(uint32_t j=0U;j<kWaiterCapacity;++j){if(endpoints[i].waiters[j]==pid){endpoints[i].waiters[j]=0U;endpoints[i].receive_deadlines[j]=0U;}if(endpoints[i].send_waiters[j]==pid){endpoints[i].send_waiters[j]=0U;endpoints[i].send_deadlines[j]=0U;}}
}
bool initialize_test_channel(uint32_t sender,uint32_t receiver,uint64_t* out) noexcept{
 InterruptGuard guard;
 if(out==nullptr||sender==0U||receiver==0U)return false;test_endpoint=create_endpoint();
 if(test_endpoint==0U||!grant(test_endpoint,sender,Send)||!grant(test_endpoint,receiver,Receive))return false;*out=test_endpoint;return true;
}
}
