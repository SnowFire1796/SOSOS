#ifndef SOSOS_SERVICE_SUPERVISOR_HPP
#define SOSOS_SERVICE_SUPERVISOR_HPP
#include <stdint.h>
namespace sosos::services {
inline constexpr uint32_t kCapacity=8U;
enum class State:uint8_t { Empty,Starting,Running,Stopping,Failed,Disabled };
enum class RestartPolicy:uint8_t { Never,OnFailure,Always };
struct Record { uint32_t id;uint32_t process_id;uint16_t restart_count;uint16_t max_restarts;State state;RestartPolicy policy;uint64_t last_exit_tick; };
class Supervisor {
public:
 Supervisor() noexcept { for(auto& r:records_)r={}; }
 bool add(uint32_t id,RestartPolicy policy,uint16_t max_restarts) noexcept {
  if(id==0U||find(id)!=nullptr)return false;
  for(auto& r:records_)if(r.state==State::Empty){r={id,0U,0U,max_restarts,State::Starting,policy,0U};return true;}return false;
 }
 bool started(uint32_t id,uint32_t pid) noexcept { Record* r=find(id);if(r==nullptr||pid==0U||r->state!=State::Starting)return false;r->process_id=pid;r->state=State::Running;return true; }
 bool exited(uint32_t id,uint32_t pid,int64_t code,uint64_t tick) noexcept {
  Record* r=find(id);if(r==nullptr||r->state!=State::Running||r->process_id!=pid)return false;
  r->process_id=0U;r->last_exit_tick=tick;
  const bool restart=r->policy==RestartPolicy::Always||(r->policy==RestartPolicy::OnFailure&&code!=0);
  if(restart&&r->restart_count<r->max_restarts){++r->restart_count;r->state=State::Starting;}else r->state=code==0?State::Disabled:State::Failed;
  return true;
 }
 bool get(uint32_t id,Record* out) const noexcept {if(out==nullptr)return false;for(const auto& r:records_)if(r.id==id&&r.state!=State::Empty){*out=r;return true;}return false;}
 uint32_t count() const noexcept {uint32_t n=0;for(const auto& r:records_)if(r.state!=State::Empty)++n;return n;}
private:
 Record records_[kCapacity]{};
 Record* find(uint32_t id) noexcept {for(auto& r:records_)if(r.id==id&&r.state!=State::Empty)return &r;return nullptr;}
};
}
#endif
