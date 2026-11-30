#include "sosos/service_registry.hpp"
#include <cassert>
int main(){
 using namespace sosos::services;
 Registry registry;RegistryRecord record{};
 assert(registry.count()==0U);
 assert(!registry.register_service(0U,1U,1U));
 assert(!registry.register_service(1U,0U,1U));
 assert(!registry.register_service(1U,1U,0U));
 assert(registry.register_service(5U,10U,100U));
 assert(registry.count()==1U);
 assert(!registry.register_service(5U,11U,101U));
 assert(registry.lookup(5U,&record));
 assert(record.service_id==5U&&record.process_id==10U&&record.endpoint==100U);
 assert(record.state==RegistryState::Registered&&record.generation!=0U);
 assert(!registry.set_state(5U,11U,RegistryState::Running));
 assert(registry.set_state(5U,10U,RegistryState::Running));
 assert(registry.lookup(5U,&record)&&record.state==RegistryState::Running);
 assert(!registry.unregister_service(5U,11U));
 assert(registry.unregister_service(5U,10U));
 assert(!registry.lookup(5U,&record));
 for(uint16_t id=1U;id<=kRegistryCapacity;++id)
  assert(registry.register_service(id,static_cast<uint32_t>(100U+id),static_cast<uint64_t>(200U+id)));
 assert(registry.count()==kRegistryCapacity);
 assert(!registry.register_service(99U,999U,999U));
 assert(registry.unregister_process(103U)==1U);
 assert(registry.count()==kRegistryCapacity-1U);
 assert(registry.unregister_process(0U)==0U);
 return 0;
}
