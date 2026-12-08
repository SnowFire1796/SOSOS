#ifndef SOSOS_WINDOW_RECOVERY_HPP
#define SOSOS_WINDOW_RECOVERY_HPP

#include "sosos/window_manager_runtime.hpp"
#include <stdint.h>

namespace sosos::wm {

struct WindowCheckpoint {
    uint32_t application_id;
    uint32_t old_surface_id;
    Rect restore_bounds;
    uint32_t min_width;
    uint32_t min_height;
    uint32_t creation_flags;
    uint32_t state_flags;
    char title[kMaxTitleBytes];
};

struct RecoveryStorage {
    void* context;
    bool (*read)(void*, uint8_t*, uint32_t, uint32_t*) noexcept;
    bool (*write)(void*, const uint8_t*, uint32_t) noexcept;
    bool (*select_application)(void*, uint32_t) noexcept;
};

struct RecoveryOperations {
    void* context;
    bool (*resolve_surface)(void*, uint32_t, uint32_t*) noexcept;
    void (*release_surface)(void*, uint32_t) noexcept;
};

class RecoveryJournal {
public:
    static constexpr uint32_t kImageHeaderBytes = 16U;
    static constexpr uint32_t kImageRecordBytes = 84U;
    static constexpr uint32_t kImageCapacity =
        kImageHeaderBytes + kMaxWindows * kImageRecordBytes;
    static constexpr uint32_t kImageMagic = 0x524D5753U;
    static constexpr uint16_t kImageVersion = 1U;
    RecoveryJournal() noexcept : records_{}, count_(0U), application_id_(0U) {}

    bool capture(const Manager& manager, uint32_t owner_pid,
                 uint32_t application_id) noexcept {
        if (owner_pid <= 1U || application_id == 0U) return false;
        WindowCheckpoint candidate[kMaxWindows]{};
        uint32_t count = 0U;
        for (uint32_t i = 0U; i < kMaxWindows; ++i) {
            const Window* window = manager.at(i);
            if (window == nullptr || window->owner_pid != owner_pid) continue;
            WindowCheckpoint& record = candidate[count++];
            record.application_id = application_id;
            record.old_surface_id = window->surface_id;
            record.restore_bounds = (window->flags & (Minimized | Maximized)) != 0U
                ? window->restore_bounds : window->bounds;
            record.min_width = window->min_width;
            record.min_height = window->min_height;
            record.creation_flags = window->flags & kCreationFlags;
            record.state_flags = window->flags & kStateFlags;
            copy_title(record.title, window->title);
        }
        if (count == 0U) {
            clear();
            application_id_ = application_id;
            return true;
        }
        for (uint32_t i = 0U; i < kMaxWindows; ++i) records_[i] = candidate[i];
        count_ = count;
        application_id_ = application_id;
        return true;
    }


    // The journal image is an explicit little-endian wire format. Never dump
    // WindowCheckpoint directly: its padding and ABI layout are not persistent.
    bool serialize(uint8_t* output, uint32_t capacity,
                   uint32_t* written) const noexcept {
        if (output == nullptr || written == nullptr || count_ > kMaxWindows ||
            capacity < kImageHeaderBytes +
                count_ * kImageRecordBytes || application_id_ == 0U) return false;
        for (uint32_t i = 0U; i < kImageHeaderBytes +
                count_ * kImageRecordBytes; ++i) output[i] = 0U;
        put32(output, kImageMagic);
        put16(output + 4U, kImageVersion);
        put16(output + 6U, static_cast<uint16_t>(count_));
        put32(output + 8U, application_id_);
        for (uint32_t i = 0U; i < count_; ++i) {
            const WindowCheckpoint& r = records_[i];
            if (!valid_record(r)) return false;
            uint8_t* p = output + kImageHeaderBytes + i * kImageRecordBytes;
            put32(p, r.old_surface_id); p += 4U;
            put32(p, static_cast<uint32_t>(r.restore_bounds.x)); p += 4U;
            put32(p, static_cast<uint32_t>(r.restore_bounds.y)); p += 4U;
            put32(p, r.restore_bounds.width); p += 4U;
            put32(p, r.restore_bounds.height); p += 4U;
            put32(p, r.min_width); p += 4U;
            put32(p, r.min_height); p += 4U;
            put32(p, r.creation_flags); p += 4U;
            put32(p, r.state_flags); p += 4U;
            for (uint32_t j = 0U; j < kMaxTitleBytes; ++j) *p++ =
                static_cast<uint8_t>(r.title[j]);
        }
        const uint32_t image_length =
            kImageHeaderBytes + count_ * kImageRecordBytes;
        put32(output + 12U, crc32_image(output, image_length));
        *written = image_length;
        return true;
    }

    bool deserialize(const uint8_t* input, uint32_t length) noexcept {
        if (input == nullptr || length < kImageHeaderBytes ||
            get32(input) != kImageMagic || get16(input + 4U) != kImageVersion)
            return false;
        const uint32_t count = get16(input + 6U);
        const uint32_t app = get32(input + 8U);
        if (count > kMaxWindows || app == 0U ||
            length != kImageHeaderBytes + count * kImageRecordBytes ||
            get32(input + 12U) != crc32_image(input, length))
            return false;
        WindowCheckpoint candidate[kMaxWindows]{};
        for (uint32_t i = 0U; i < count; ++i) {
            const uint8_t* p = input + kImageHeaderBytes + i * kImageRecordBytes;
            WindowCheckpoint& r = candidate[i];
            r.application_id = app;
            r.old_surface_id = get32(p); p += 4U;
            r.restore_bounds.x = static_cast<int32_t>(get32(p)); p += 4U;
            r.restore_bounds.y = static_cast<int32_t>(get32(p)); p += 4U;
            r.restore_bounds.width = get32(p); p += 4U;
            r.restore_bounds.height = get32(p); p += 4U;
            r.min_width = get32(p); p += 4U;
            r.min_height = get32(p); p += 4U;
            r.creation_flags = get32(p); p += 4U;
            r.state_flags = get32(p); p += 4U;
            for (uint32_t j = 0U; j < kMaxTitleBytes; ++j) r.title[j] =
                static_cast<char>(*p++);
            if (!valid_record(r)) return false;
            for (uint32_t j = 0U; j < i; ++j)
                if (candidate[j].old_surface_id == r.old_surface_id) return false;
        }
        for (uint32_t i = 0U; i < kMaxWindows; ++i) records_[i] = candidate[i];
        count_ = count;
        application_id_ = app;
        return true;
    }

    // The provider must replace the journal atomically (for example via a
    // transactional file rename); CRC protects detection, not power-loss commit.
    bool save_to_storage(const RecoveryStorage& storage) const noexcept {
        if (storage.context == nullptr || storage.write == nullptr) return false;
        uint8_t image[kImageCapacity]{};
        uint32_t length = 0U;
        return serialize(image, sizeof(image), &length) &&
               storage.write(storage.context, image, length);
    }

    bool load_from_storage(const RecoveryStorage& storage) noexcept {
        if (storage.context == nullptr || storage.read == nullptr) return false;
        uint8_t image[kImageCapacity]{};
        uint32_t length = 0U;
        if (!storage.read(storage.context, image, sizeof(image), &length) ||
            length > sizeof(image)) return false;
        return deserialize(image, length);
    }

    bool restore(Runtime& runtime, uint32_t new_owner_pid,
                 uint32_t application_id, const RecoveryOperations& ops) noexcept {
        if (count_ == 0U || application_id == 0U ||
            application_id != application_id_ || new_owner_pid <= 1U ||
            ops.context == nullptr || ops.resolve_surface == nullptr ||
            ops.release_surface == nullptr) return false;
        Handle created[kMaxWindows]{};
        uint32_t surfaces[kMaxWindows]{};
        uint32_t restored = 0U;
        for (uint32_t i = 0U; i < count_; ++i) {
            const WindowCheckpoint& record = records_[i];
            uint32_t surface = 0U;
            if (!ops.resolve_surface(ops.context, record.old_surface_id, &surface) ||
                surface == 0U) {
                rollback(runtime, new_owner_pid, ops, created, surfaces, restored);
                return false;
            }
            surfaces[restored] = surface;
            if (!runtime.create_window(new_owner_pid, surface, record.restore_bounds,
                    record.min_width, record.min_height, record.creation_flags,
                    record.title, &created[restored])) {
                ops.release_surface(ops.context, surface);
                rollback(runtime, new_owner_pid, ops, created, surfaces, restored);
                return false;
            }
            ++restored;
            bool ok = true;
            if ((record.state_flags & Minimized) != 0U)
                ok = runtime.minimize(new_owner_pid, created[restored - 1U]);
            else if ((record.state_flags & Maximized) != 0U)
                ok = runtime.maximize(new_owner_pid, created[restored - 1U]);
            if (ok && (record.state_flags & Visible) == 0U)
                ok = runtime.set_visible(new_owner_pid, created[restored - 1U], false);
            if (!ok) {
                rollback(runtime, new_owner_pid, ops, created, surfaces, restored);
                return false;
            }
        }
        clear();
        return true;
    }

    void clear() noexcept {
        for (uint32_t i = 0U; i < kMaxWindows; ++i) records_[i] = {};
        count_ = 0U;
        application_id_ = 0U;
    }

    uint32_t count() const noexcept { return count_; }
    uint32_t application_id() const noexcept { return application_id_; }
    const WindowCheckpoint* at(uint32_t index) const noexcept {
        return index < count_ ? &records_[index] : nullptr;
    }

private:
    WindowCheckpoint records_[kMaxWindows];
    uint32_t count_;
    uint32_t application_id_;


    static void put16(uint8_t* p, uint16_t v) noexcept {
        p[0] = static_cast<uint8_t>(v); p[1] = static_cast<uint8_t>(v >> 8U);
    }
    static void put32(uint8_t* p, uint32_t v) noexcept {
        for (uint32_t i = 0U; i < 4U; ++i)
            p[i] = static_cast<uint8_t>(v >> (i * 8U));
    }
    static uint16_t get16(const uint8_t* p) noexcept {
        return static_cast<uint16_t>(static_cast<uint16_t>(p[0]) |
               (static_cast<uint16_t>(p[1]) << 8U));
    }
    static uint32_t get32(const uint8_t* p) noexcept {
        uint32_t v = 0U;
        for (uint32_t i = 0U; i < 4U; ++i)
            v |= static_cast<uint32_t>(p[i]) << (i * 8U);
        return v;
    }
    // Cover the complete image except the checksum field itself. The
    // previous records-only checksum left application_id/count/header fields
    // unauthenticated, allowing metadata corruption to retarget a journal.
    static uint32_t crc32_image(const uint8_t* image, uint32_t length) noexcept {
        if (image == nullptr || length < kImageHeaderBytes) return 0U;
        uint32_t crc = 0xFFFFFFFFU;
        for (uint32_t i = 0U; i < length; ++i) {
            if (i >= 12U && i < 16U) continue;
            crc ^= image[i];
            for (uint32_t bit = 0U; bit < 8U; ++bit)
                crc = (crc >> 1U) ^ ((crc & 1U) != 0U ? 0xEDB88320U : 0U);
        }
        return ~crc;
    }
    static bool valid_record(const WindowCheckpoint& r) noexcept {
        if (r.application_id == 0U || r.old_surface_id == 0U ||
            !valid_rect(r.restore_bounds) || r.min_width < 80U ||
            r.min_height <= kTitleBarHeight ||
            r.min_width > r.restore_bounds.width ||
            r.min_height > r.restore_bounds.height ||
            (r.creation_flags & ~kCreationFlags) != 0U ||
            (r.state_flags & ~kStateFlags) != 0U ||
            (r.state_flags & (Minimized | Maximized)) == (Minimized | Maximized))
            return false;
        uint32_t title_length = 0U;
        return valid_title(r.title, &title_length);
    }

    static bool valid_title(const char* title, uint32_t* length) noexcept {
        if (title == nullptr || length == nullptr) return false;
        uint32_t offset = 0U;
        while (offset < kMaxTitleBytes && title[offset] != '\0') {
            const uint8_t lead = static_cast<uint8_t>(title[offset]);
            if (lead < 0x20U || lead == 0x7FU) return false;
            uint32_t count = 0U, codepoint = 0U;
            if (lead <= 0x7FU) { count = 1U; codepoint = lead; }
            else if (lead >= 0xC2U && lead <= 0xDFU) {
                count = 2U; codepoint = lead & 0x1FU;
            } else if (lead >= 0xE0U && lead <= 0xEFU) {
                count = 3U; codepoint = lead & 0x0FU;
            } else if (lead >= 0xF0U && lead <= 0xF4U) {
                count = 4U; codepoint = lead & 0x07U;
            } else return false;
            if (offset + count >= kMaxTitleBytes) return false;
            for (uint32_t i = 1U; i < count; ++i) {
                const uint8_t continuation = static_cast<uint8_t>(title[offset + i]);
                if (continuation == 0U || (continuation & 0xC0U) != 0x80U)
                    return false;
                codepoint = (codepoint << 6U) | (continuation & 0x3FU);
            }
            if ((count == 2U && codepoint < 0x80U) ||
                (count == 3U && codepoint < 0x800U) ||
                (count == 4U && codepoint < 0x10000U) ||
                (codepoint >= 0xD800U && codepoint <= 0xDFFFU) ||
                codepoint > 0x10FFFFU ||
                (codepoint >= 0x80U && codepoint <= 0x9FU) ||
                codepoint == 0x2028U || codepoint == 0x2029U)
                return false;
            offset += count;
        }
        if (offset == 0U || offset >= kMaxTitleBytes) return false;
        *length = offset;
        return true;
    }

    static void copy_title(char* out, const char* in) noexcept {
        uint32_t i = 0U;
        while (i + 1U < kMaxTitleBytes && in[i] != '\0') {
            out[i] = in[i]; ++i;
        }
        out[i] = '\0';
    }

    static void rollback(Runtime& runtime, uint32_t owner,
                         const RecoveryOperations& ops,
                         Handle* handles, uint32_t* surfaces,
                         uint32_t count) noexcept {
        while (count != 0U) {
            --count;
            if (runtime.destroy_window(owner, handles[count]))
                ops.release_surface(ops.context, surfaces[count]);
        }
    }
};

} // namespace sosos::wm
#endif
