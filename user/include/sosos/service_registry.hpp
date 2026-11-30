#ifndef SOSOS_SERVICE_REGISTRY_HPP
#define SOSOS_SERVICE_REGISTRY_HPP
#include <stdint.h>
namespace sosos::services {
inline constexpr uint32_t kRegistryCapacity=8U;
enum class RegistryState:uint8_t { Registered,Running,Stopped,Failed };
struct RegistryRecord {
 uint16_t service_id;
 uint16_t generation;
 uint32_t process_id;
 uint64_t endpoint;
 RegistryState state;
};
class Registry {
 struct Slot { bool used;uint16_t generation;RegistryRecord record; };
public:
 Registry() noexcept { for(auto& slot:slots_){slot.used=false;slot.generation=1U;slot.record.service_id=0U;slot.record.generation=0U;slot.record.process_id=0U;slot.record.endpoint=0U;slot.record.state=RegistryState::Registered;} }
 bool register_service(uint16_t service_id,uint32_t process_id,uint64_t endpoint) noexcept {
  if(service_id==0U||process_id==0U||endpoint==0U||find(service_id)!=nullptr)return false;
  for(auto& slot:slots_)if(!slot.used){
   slot.used=true;slot.record={service_id,slot.generation,process_id,endpoint,RegistryState::Registered};
   return true;
  }
  return false;
 }
 bool set_state(uint16_t service_id,uint32_t process_id,RegistryState state) noexcept {
  Slot* slot=find(service_id);
  if(slot==nullptr||slot->record.process_id!=process_id)return false;
  slot->record.state=state;return true;
 }
 bool lookup(uint16_t service_id,RegistryRecord* output) const noexcept {
  if(output==nullptr)return false;
  for(const auto& slot:slots_)if(slot.used&&slot.record.service_id==service_id){*output=slot.record;return true;}
  return false;
 }
 bool unregister_service(uint16_t service_id,uint32_t process_id) noexcept {
  Slot* slot=find(service_id);
  if(slot==nullptr||slot->record.process_id!=process_id)return false;
  slot->used=false;slot->record={};++slot->generation;if(slot->generation==0U)slot->generation=1U;
  return true;
 }
 uint32_t unregister_process(uint32_t process_id) noexcept {
  if(process_id==0U)return 0U;uint32_t removed=0U;
  for(auto& slot:slots_)if(slot.used&&slot.record.process_id==process_id){
   slot.used=false;slot.record.service_id=0U;slot.record.generation=0U;slot.record.process_id=0U;slot.record.endpoint=0U;slot.record.state=RegistryState::Registered;++slot.generation;if(slot.generation==0U)slot.generation=1U;++removed;
  }
  return removed;
 }
 uint32_t count() const noexcept {uint32_t result=0U;for(const auto& slot:slots_)if(slot.used)++result;return result;}
private:
 Slot slots_[kRegistryCapacity]{};
 Slot* find(uint16_t service_id) noexcept {for(auto& slot:slots_)if(slot.used&&slot.record.service_id==service_id)return &slot;return nullptr;}
};
}
#endif
