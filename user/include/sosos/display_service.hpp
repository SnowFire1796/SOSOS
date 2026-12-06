#ifndef SOSOS_DISPLAY_SERVICE_HPP
#define SOSOS_DISPLAY_SERVICE_HPP
#include <stdint.h>
#include "sosos/software_renderer.hpp"

namespace sosos::display {
inline constexpr uint32_t kMaxSurfaces = 32U;
inline constexpr uint32_t kMaxDimension = 1920U;
inline constexpr uint64_t kMaxPixels = 1920ULL * 1080ULL;
struct Handle { uint16_t slot; uint16_t reserved; uint32_t generation; };
struct Damage { int32_t x; int32_t y; uint32_t width; uint32_t height; };
struct SurfaceRecord {
    uint32_t owner_pid;
    uint32_t z_order;
    uint32_t generation;
    uint32_t frame_sequence;
    render::Surface surface;
    Damage damage;
    int32_t x;
    int32_t y;
    uint8_t active;
    uint8_t dirty;
    uint16_t reserved;
};
constexpr bool valid_handle(const Handle& h) noexcept {
    return h.slot < kMaxSurfaces && h.reserved == 0U && h.generation != 0U;
}
constexpr bool valid_damage(const Damage& d, uint32_t width, uint32_t height) noexcept {
    return d.width != 0U && d.height != 0U && d.x >= 0 && d.y >= 0 &&
        static_cast<uint64_t>(static_cast<uint32_t>(d.x)) + d.width <= width &&
        static_cast<uint64_t>(static_cast<uint32_t>(d.y)) + d.height <= height;
}
template <uint32_t Capacity = kMaxSurfaces>
class Server {
    static_assert(Capacity > 0U && Capacity <= kMaxSurfaces);
public:
    constexpr Server() noexcept : records_{}, next_generation_(1U), damage_count_(0U), full_damage_(true), damage_regions_{}, last_damage_count_(0U), last_full_damage_(true), last_damage_regions_{} {}
    bool create(uint32_t owner_pid, const render::Surface& surface,
                Handle* output) noexcept {
        if (owner_pid == 0U || output == nullptr || !render::valid_surface(surface) ||
            surface.width > kMaxDimension || surface.height > 1080U ||
            static_cast<uint64_t>(surface.width) * surface.height > kMaxPixels)
            return false;
        for (uint32_t i = 0U; i < Capacity; ++i) {
            SurfaceRecord& record = records_[i];
            if (record.active != 0U) continue;
            uint32_t generation = next_generation_++;
            if (generation == 0U) generation = next_generation_++;
            record = {owner_pid, i, generation, 0U, surface, {}, 0, 0, 1U, 1U, 0U};
            mark_surface(record);
            *output = {static_cast<uint16_t>(i), 0U, generation};
            return true;
        }
        return false;
    }
    bool destroy(uint32_t caller_pid, Handle handle) noexcept {
        SurfaceRecord* record = find(handle);
        if (record == nullptr || record->owner_pid != caller_pid) return false;
        mark_surface(*record);
        record->active = 0U;
        record->dirty = 0U;
        record->surface = {};
        record->owner_pid = 0U;
        record->generation = 0U;
        return true;
    }
    bool set_z_order(uint32_t caller_pid, Handle handle, uint32_t z) noexcept {
        SurfaceRecord* record = owned(caller_pid, handle);
        if (record == nullptr) return false;
        mark_surface(*record);
        record->z_order = z;
        record->dirty = 1U;
        return true;
    }
    bool set_position(uint32_t caller_pid, Handle handle, int32_t x, int32_t y) noexcept {
        SurfaceRecord* record = owned(caller_pid, handle);
        if (record == nullptr || x < -static_cast<int32_t>(kMaxDimension) ||
            x > static_cast<int32_t>(kMaxDimension) ||
            y < -static_cast<int32_t>(kMaxDimension) ||
            y > static_cast<int32_t>(kMaxDimension)) return false;
        if (record->x == x && record->y == y) return true;
        mark_surface(*record);
        record->x = x;
        record->y = y;
        mark_surface(*record);
        record->dirty = 1U;
        return true;
    }
    bool damage(uint32_t caller_pid, Handle handle, Damage region) noexcept {
        SurfaceRecord* record = owned(caller_pid, handle);
        if (record == nullptr || !valid_damage(region, record->surface.width,
                                               record->surface.height)) return false;
        record->damage = region;
        mark_rect(static_cast<int64_t>(record->x) + region.x, static_cast<int64_t>(record->y) + region.y, region.width, region.height);
        ++record->frame_sequence;
        if (record->frame_sequence == 0U) ++record->frame_sequence;
        record->dirty = 1U;
        return true;
    }
    bool revoke_owner(uint32_t owner_pid) noexcept {
        if (owner_pid == 0U) return false;
        bool revoked = false;
        for (uint32_t i = 0U; i < Capacity; ++i) {
            SurfaceRecord& record = records_[i];
            if (record.active != 0U && record.owner_pid == owner_pid) {
                mark_surface(record);
                record.active = 0U;
                record.dirty = 0U;
                record.surface = {};
                record.owner_pid = 0U;
                record.generation = 0U;
                revoked = true;
            }
        }
        return revoked;
    }
    bool compose(render::Surface& target) noexcept {
        if (!render::valid_surface(target)) return false;
        // Full deterministic recomposition; callers clear the target to their
        // desktop background before invoking this method.
        uint32_t order[Capacity]{};
        uint32_t count = 0U;
        for (uint32_t i = 0U; i < Capacity; ++i)
            if (records_[i].active != 0U) order[count++] = i;
        for (uint32_t i = 1U; i < count; ++i) {
            const uint32_t key = order[i];
            uint32_t j = i;
            while (j > 0U && records_[order[j - 1U]].z_order > records_[key].z_order) {
                order[j] = order[j - 1U];
                --j;
            }
            order[j] = key;
        }
        for (uint32_t n = 0U; n < count; ++n) {
            SurfaceRecord& record = records_[order[n]];
            const render::Surface& src = record.surface;
            const int64_t origin_x = record.x;
            const int64_t origin_y = record.y;
            const int64_t source_x = origin_x < 0 ? -origin_x : 0;
            const int64_t source_y = origin_y < 0 ? -origin_y : 0;
            const int64_t destination_x = origin_x > 0 ? origin_x : 0;
            const int64_t destination_y = origin_y > 0 ? origin_y : 0;
            if (source_x >= src.width || source_y >= src.height ||
                destination_x >= target.width || destination_y >= target.height) {
                record.dirty = 0U;
                continue;
            }
            int64_t copy_w = static_cast<int64_t>(src.width) - source_x;
            int64_t copy_h = static_cast<int64_t>(src.height) - source_y;
            const int64_t target_w = static_cast<int64_t>(target.width) - destination_x;
            const int64_t target_h = static_cast<int64_t>(target.height) - destination_y;
            if (copy_w > target_w) copy_w = target_w;
            if (copy_h > target_h) copy_h = target_h;
            for (int64_t y = 0; y < copy_h; ++y) {
                const uint32_t* source = src.pixels +
                    static_cast<uint64_t>(source_y + y) * src.stride +
                    static_cast<uint64_t>(source_x);
                uint32_t* destination = target.pixels +
                    static_cast<uint64_t>(destination_y + y) * target.stride +
                    static_cast<uint64_t>(destination_x);
                for (int64_t x = 0; x < copy_w; ++x)
                    destination[x] = render::blend_argb(destination[x], source[x]);
            }
            record.dirty = 0U;
        }
        return true;
    }
    bool compose_incremental(render::Surface& target, uint32_t background) noexcept {
        if (!render::valid_surface(target)) return false;
        last_damage_count_=0U;last_full_damage_=false;
        if (full_damage_) {
            if (!render::fill_rect(target,{0,0,target.width,target.height},background) ||
                !compose(target)) return false;
            last_full_damage_=true;
            full_damage_=false;damage_count_=0U;return true;
        }
        uint32_t order[Capacity]{};uint32_t count=0U;
        for(uint32_t i=0U;i<Capacity;++i)if(records_[i].active!=0U)order[count++]=i;
        for(uint32_t i=1U;i<count;++i){const uint32_t key=order[i];uint32_t j=i;
            while(j>0U&&records_[order[j-1U]].z_order>records_[key].z_order){order[j]=order[j-1U];--j;}
            order[j]=key;
        }
        for(uint32_t d=0U;d<damage_count_;++d){
            render::Rect clipped{};
            if(!render::clip_rect(damage_regions_[d],target.width,target.height,&clipped))continue;
            if(last_damage_count_<kDamageCapacity)
                last_damage_regions_[last_damage_count_++]=clipped;
            if(!render::fill_rect(target,clipped,background))return false;
            for(uint32_t n=0U;n<count;++n){
                const SurfaceRecord& record=records_[order[n]];
                const int64_t left=record.x,top=record.y;
                const int64_t right=left+record.surface.width,bottom=top+record.surface.height;
                const int64_t il=left>clipped.x?left:clipped.x;
                const int64_t it=top>clipped.y?top:clipped.y;
                const int64_t cr=static_cast<int64_t>(clipped.x)+clipped.width;
                const int64_t cb=static_cast<int64_t>(clipped.y)+clipped.height;
                const int64_t ir=right<cr?right:cr,ib=bottom<cb?bottom:cb;
                if(il>=ir||it>=ib)continue;
                for(int64_t y=it;y<ib;++y){
                    const uint32_t* src=record.surface.pixels+static_cast<uint64_t>(y-top)*record.surface.stride+static_cast<uint64_t>(il-left);
                    uint32_t* dst=target.pixels+static_cast<uint64_t>(y)*target.stride+static_cast<uint64_t>(il);
                    for(int64_t x=il;x<ir;++x)dst[x-il]=render::blend_argb(dst[x-il],src[x-il]);
                }
            }
        }
        damage_count_=0U;
        for(uint32_t i=0U;i<Capacity;++i)records_[i].dirty=0U;
        return true;
    }
    bool last_full_damage() const noexcept { return last_full_damage_; }
    uint32_t last_damage_count() const noexcept { return last_damage_count_; }
    const render::Rect* last_damage_region(uint32_t index) const noexcept {
        return index < last_damage_count_ ? &last_damage_regions_[index] : nullptr;
    }
    const SurfaceRecord* inspect(Handle handle) const noexcept {
        if (!valid_handle(handle) || handle.slot >= Capacity) return nullptr;
        const SurfaceRecord& record = records_[handle.slot];
        return record.active != 0U && record.generation == handle.generation
            ? &record : nullptr;
    }
private:
    SurfaceRecord records_[Capacity];
    uint32_t next_generation_;
    static constexpr uint32_t kDamageCapacity=64U;
    uint32_t damage_count_;
    bool full_damage_;
    render::Rect damage_regions_[kDamageCapacity];
    uint32_t last_damage_count_;
    bool last_full_damage_;
    render::Rect last_damage_regions_[kDamageCapacity];
    void mark_rect(int64_t x,int64_t y,uint32_t width,uint32_t height) noexcept {
        if(width==0U||height==0U)return;
        if(x<INT32_MIN||x>INT32_MAX||y<INT32_MIN||y>INT32_MAX){full_damage_=true;damage_count_=0U;return;}
        if(full_damage_)return;
        if(damage_count_==kDamageCapacity){full_damage_=true;damage_count_=0U;return;}
        damage_regions_[damage_count_++]={static_cast<int32_t>(x),static_cast<int32_t>(y),width,height};
    }
    void mark_surface(const SurfaceRecord& record) noexcept {
        mark_rect(record.x,record.y,record.surface.width,record.surface.height);
    }
    SurfaceRecord* find(Handle handle) noexcept {
        if (!valid_handle(handle) || handle.slot >= Capacity) return nullptr;
        SurfaceRecord& record = records_[handle.slot];
        return record.active != 0U && record.generation == handle.generation
            ? &record : nullptr;
    }
    SurfaceRecord* owned(uint32_t pid, Handle handle) noexcept {
        SurfaceRecord* record = find(handle);
        return record != nullptr && pid != 0U && record->owner_pid == pid ? record : nullptr;
    }
};
}
#endif
