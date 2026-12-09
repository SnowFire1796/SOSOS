#include "sosos/window_recovery.hpp"

namespace {
struct State {
    uint32_t removed=0U, released=0U;
    bool fail_apply=false;
    uint8_t image[sosos::wm::RecoveryJournal::kImageCapacity]{};
    uint32_t image_length=0U;
    bool report_oversized_length=false;
};
bool storage_read(void* p,uint8_t* out,uint32_t capacity,uint32_t* length) noexcept {
    auto& s=*static_cast<State*>(p);
    if(out==nullptr||length==nullptr||s.image_length==0U)return false;
    if(s.report_oversized_length){*length=capacity+1U;return true;}
    if(s.image_length>capacity)return false;
    for(uint32_t i=0U;i<s.image_length;++i)out[i]=s.image[i];
    *length=s.image_length;return true;
}
bool storage_write(void* p,const uint8_t* data,uint32_t length) noexcept {
    auto& s=*static_cast<State*>(p);
    if(data==nullptr||length>sosos::wm::RecoveryJournal::kImageCapacity)return false;
    for(uint32_t i=0U;i<length;++i)s.image[i]=data[i];
    s.image_length=length;return true;
}
bool apply(void* p,const sosos::wm::Window&,bool) noexcept {
    return !static_cast<State*>(p)->fail_apply;
}
bool remove(void* p,uint32_t,uint32_t) noexcept {
    ++static_cast<State*>(p)->removed;return true;
}
bool deliver(void*,uint32_t,const sosos::wm::WindowInputEvent&) noexcept{return true;}
bool close_request(void*,uint32_t,sosos::wm::Handle) noexcept{return true;}
bool resolve(void*,uint32_t old_id,uint32_t* new_id) noexcept {
    if(new_id==nullptr||old_id>UINT32_MAX-1000U)return false;
    *new_id=old_id+1000U;return true;
}
uint32_t crc32_test(const uint8_t* data,uint32_t length) noexcept {
    uint32_t crc=0xFFFFFFFFU;
    for(uint32_t i=0U;i<length;++i){
        if(i>=12U&&i<16U)continue;
        crc^=data[i];
        for(uint32_t bit=0U;bit<8U;++bit)
            crc=(crc>>1U)^((crc&1U)!=0U?0xEDB88320U:0U);
    }
    return ~crc;
}
void put32_test(uint8_t* p,uint32_t value) noexcept {
    for(uint32_t i=0U;i<4U;++i)p[i]=static_cast<uint8_t>(value>>(i*8U));
}
void release(void* p,uint32_t) noexcept {++static_cast<State*>(p)->released;}
}

int main() {
    using namespace sosos::wm;
    State state{};
    Runtime runtime;
    Backend backend{&state,apply,remove,deliver,close_request};
    if(!runtime.initialize(800U,600U,backend))return 1;
    Handle normal{},maximized{},minimized{};
    if(!runtime.create_window(10U,101U,{10,10,240U,160U},100U,80U,kCreationFlags,"Normal",&normal))return 2;
    if(!runtime.create_window(10U,102U,{270,10,240U,160U},100U,80U,kCreationFlags,"Maximized",&maximized))return 3;
    if(!runtime.create_window(10U,103U,{10,190,240U,160U},100U,80U,kCreationFlags,"Minimized",&minimized))return 4;
    if(!runtime.maximize(10U,maximized)||!runtime.minimize(10U,minimized)||
       !runtime.set_visible(10U,minimized,false))return 5;

    RecoveryJournal journal;
    if(!journal.capture(runtime.manager(),10U,700U)||journal.count()!=3U)return 6;
    RecoveryStorage storage{&state,storage_read,storage_write,nullptr};
    if(!journal.save_to_storage(storage)||state.image_length==0U)return 19;
    RecoveryJournal restored_from_disk;
    if(!restored_from_disk.load_from_storage(storage)||
       restored_from_disk.count()!=3U||restored_from_disk.application_id()!=700U)return 20;
    uint8_t malformed[RecoveryJournal::kImageCapacity]{};
    for(uint32_t i=0U;i<state.image_length;++i)malformed[i]=state.image[i];
    // Header metadata must be covered by the checksum too; otherwise a
    // corrupted application ID can retarget an otherwise valid journal.
    uint8_t metadata_corrupt[RecoveryJournal::kImageCapacity]{};
    for(uint32_t i=0U;i<state.image_length;++i)metadata_corrupt[i]=state.image[i];
    metadata_corrupt[8U]^=0x01U;
    if(restored_from_disk.deserialize(metadata_corrupt,state.image_length)||
       restored_from_disk.count()!=3U)return 29;
    // The title begins after nine 32-bit record fields. Recompute the CRC so
    // this specifically exercises semantic UTF-8 validation, not checksum.
    malformed[RecoveryJournal::kImageHeaderBytes+36U]=0xC0U;
    put32_test(malformed+12U,crc32_test(malformed,state.image_length));
    if(restored_from_disk.deserialize(malformed,state.image_length)||
       restored_from_disk.count()!=3U)return 23;
    // Corruption and truncation must fail atomically without replacing a
    // previously valid in-memory recovery image.
    const uint32_t saved_length=state.image_length;
    state.image[RecoveryJournal::kImageHeaderBytes+7U]^=0x40U;
    if(restored_from_disk.load_from_storage(storage)||restored_from_disk.count()!=3U)return 21;
    state.image[RecoveryJournal::kImageHeaderBytes+7U]^=0x40U;
    state.image_length=saved_length-1U;
    if(restored_from_disk.load_from_storage(storage)||restored_from_disk.count()!=3U)return 22;
    state.image_length=saved_length;
    state.report_oversized_length=true;
    if(restored_from_disk.load_from_storage(storage)||restored_from_disk.count()!=3U)return 24;
    state.report_oversized_length=false;
    journal=restored_from_disk;
    if(!runtime.process_exit(10U))return 7;
    RecoveryOperations ops{&state,resolve,release};
    if(!journal.restore(runtime,20U,700U,ops)||journal.count()!=0U)return 8;
    uint32_t normal_count=0U,max_count=0U,min_count=0U;
    for(uint32_t i=0U;i<kMaxWindows;++i){
        const Window* w=runtime.manager().at(i);
        if(w==nullptr)continue;
        if(w->owner_pid!=20U)return 9;
        if(w->surface_id==1101U)++normal_count;
        if(w->surface_id==1102U){++max_count;if((w->flags&Maximized)==0U)return 10;}
        if(w->surface_id==1103U){
            ++min_count;
            if((w->flags&Minimized)==0U||(w->flags&Visible)!=0U)return 11;
        }
    }
    if(normal_count!=1U||max_count!=1U||min_count!=1U)return 12;

    RecoveryJournal empty_snapshot;
    if(!empty_snapshot.capture(runtime.manager(),20U,701U)||
       empty_snapshot.count()!=3U)return 25;
    if(!empty_snapshot.capture(runtime.manager(),99U,701U)||
       empty_snapshot.count()!=0U||empty_snapshot.application_id()!=701U)return 28;
    uint8_t empty_image[RecoveryJournal::kImageCapacity]{};
    uint32_t empty_length=0U;
    if(!empty_snapshot.serialize(empty_image,sizeof(empty_image),&empty_length)||
       empty_length!=RecoveryJournal::kImageHeaderBytes)return 26;
    RecoveryJournal empty_roundtrip;
    if(!empty_roundtrip.deserialize(empty_image,empty_length)||
       empty_roundtrip.count()!=0U||empty_roundtrip.application_id()!=701U)return 27;

    if(!journal.capture(runtime.manager(),20U,700U))return 13;
    if(!runtime.process_exit(20U))return 14;
    State failing{};failing.fail_apply=true;
    Runtime rejected;
    Backend bad{&failing,apply,remove,deliver,close_request};
    if(!rejected.initialize(800U,600U,bad))return 15;
    RecoveryOperations failing_ops{&failing,resolve,release};
    if(journal.restore(rejected,30U,700U,failing_ops))return 16;
    if(journal.count()!=3U||failing.released!=1U||
       rejected.manager().at(0U)!=nullptr)return 17;
    if(journal.restore(rejected,31U,701U,ops))return 18;
    return 0;
}
