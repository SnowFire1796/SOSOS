#ifndef SOSOS_DESKTOP_APPS_HPP
#define SOSOS_DESKTOP_APPS_HPP

#include "sosos/desktop_environment.hpp"
#include <stdint.h>

namespace sosos::desktop_apps {

inline constexpr uint32_t kMaxProcesses = 64U;
inline constexpr uint32_t kProcessNameBytes = 32U;
inline constexpr uint32_t kEditorCapacity = 8192U;
inline constexpr uint32_t kEditorPathBytes = 192U;

enum class ProcessState : uint8_t { Ready, Running, Blocked, Sleeping, Exited };
struct ProcessInfo {
    uint32_t pid;
    uint32_t generation;
    uint64_t memory_bytes;
    uint32_t cpu_basis_points;
    ProcessState state;
    uint8_t reserved[3];
    char name[kProcessNameBytes];
};
struct ProcessHandle { uint32_t pid, generation; };

struct TaskOperations {
    void* context;
    bool (*enumerate)(void*, ProcessInfo*, uint32_t, uint32_t*) noexcept;
    bool (*terminate)(void*, uint32_t, uint32_t) noexcept;
};

class TaskManager {
public:
    TaskManager() noexcept : entries_{}, count_(0U), selected_{} {}

    bool refresh(const TaskOperations& ops) noexcept {
        if (ops.context == nullptr || ops.enumerate == nullptr) return false;
        ProcessInfo candidate[kMaxProcesses]{};
        uint32_t count = 0U;
        if (!ops.enumerate(ops.context, candidate, kMaxProcesses, &count) ||
            count > kMaxProcesses) return false;
        for (uint32_t i = 0U; i < count; ++i) {
            const ProcessInfo& p = candidate[i];
            if (p.pid <= 1U || p.generation == 0U ||
                static_cast<uint8_t>(p.state) > static_cast<uint8_t>(ProcessState::Exited) ||
                p.cpu_basis_points > 10000U || p.reserved[0] != 0U ||
                p.reserved[1] != 0U || p.reserved[2] != 0U ||
                !valid_name(p.name)) return false;
            for (uint32_t j = 0U; j < i; ++j)
                if (candidate[j].pid == p.pid) return false;
        }
        for (uint32_t i = 0U; i < kMaxProcesses; ++i) entries_[i] = {};
        for (uint32_t i = 0U; i < count; ++i) entries_[i] = candidate[i];
        count_ = count;
        if (!contains(selected_)) selected_ = {};
        return true;
    }

    bool select(ProcessHandle handle) noexcept {
        if (!contains(handle)) return false;
        selected_ = handle;
        return true;
    }

    bool terminate_selected(const TaskOperations& ops) noexcept {
        if (ops.context == nullptr || ops.terminate == nullptr ||
            !contains(selected_)) return false;
        const ProcessHandle target = selected_;
        if (!ops.terminate(ops.context, target.pid, target.generation)) return false;
        selected_ = {};
        return true;
    }

    uint32_t count() const noexcept { return count_; }
    ProcessHandle selected() const noexcept { return selected_; }
    const ProcessInfo* at(uint32_t index) const noexcept {
        return index < count_ ? &entries_[index] : nullptr;
    }

private:
    ProcessInfo entries_[kMaxProcesses];
    uint32_t count_;
    ProcessHandle selected_;

    static bool valid_name(const char* name) noexcept {
        if (name == nullptr || name[0] == '\0') return false;
        for (uint32_t i = 0U; i < kProcessNameBytes; ++i)
            if (name[i] == '\0') return true;
        return false;
    }
    bool contains(ProcessHandle handle) const noexcept {
        if (handle.pid == 0U || handle.generation == 0U) return false;
        for (uint32_t i = 0U; i < count_; ++i)
            if (entries_[i].pid == handle.pid &&
                entries_[i].generation == handle.generation) return true;
        return false;
    }
};

struct EditorStorage {
    void* context;
    bool (*read)(void*, const char*, char*, uint32_t, uint32_t*) noexcept;
    bool (*write)(void*, const char*, const char*, uint32_t) noexcept;
};

class TextEditor {
public:
    TextEditor() noexcept : text_{}, length_(0U), dirty_(false), path_{} {}

    bool open(const char* path, const EditorStorage& storage) noexcept {
        if (path == nullptr || storage.context == nullptr || storage.read == nullptr)
            return false;
        char candidate[kEditorCapacity]{};
        uint32_t length = 0U;
        if (!storage.read(storage.context, path, candidate, kEditorCapacity, &length) ||
            length >= kEditorCapacity || !valid_utf8(candidate, length)) return false;
        char new_path[kEditorPathBytes]{};
        if (!copy_path(new_path, path)) return false;
        for (uint32_t i = 0U; i < kEditorCapacity; ++i) text_[i] = candidate[i];
        length_ = length;
        copy_path(path_, new_path);
        dirty_ = false;
        return true;
    }

    bool insert(const char* bytes, uint32_t length) noexcept {
        if (bytes == nullptr || length == 0U || length >= kEditorCapacity - length_ ||
            !valid_utf8(bytes, length)) return false;
        for (uint32_t i = 0U; i < length; ++i) text_[length_ + i] = bytes[i];
        length_ += length;
        text_[length_] = '\0';
        dirty_ = true;
        return true;
    }

    bool backspace() noexcept {
        if (length_ == 0U) return false;
        uint32_t start = length_ - 1U;
        while (start > 0U &&
               (static_cast<uint8_t>(text_[start]) & 0xC0U) == 0x80U) --start;
        length_ = start;
        text_[length_] = '\0';
        dirty_ = true;
        return true;
    }

    bool save(const EditorStorage& storage) noexcept {
        if (storage.context == nullptr || storage.write == nullptr ||
            path_[0] == '\0') return false;
        if (!storage.write(storage.context, path_, text_, length_)) return false;
        dirty_ = false;
        return true;
    }

    const char* text() const noexcept { return text_; }
    uint32_t length() const noexcept { return length_; }
    bool dirty() const noexcept { return dirty_; }
    const char* path() const noexcept { return path_; }

private:
    char text_[kEditorCapacity];
    uint32_t length_;
    bool dirty_;
    char path_[kEditorPathBytes];

    static bool copy_path(char* out, const char* in) noexcept {
        if (out == nullptr || in == nullptr || in[0] != '/') return false;
        uint32_t i = 0U;
        while (i + 1U < kEditorPathBytes && in[i] != '\0') {
            out[i] = in[i]; ++i;
        }
        if (in[i] != '\0' || i == 0U) return false;
        out[i] = '\0';
        return true;
    }
    static bool valid_utf8(const char* s, uint32_t n) noexcept {
        if (s == nullptr) return false;
        for (uint32_t i = 0U; i < n;) {
            const uint8_t c = static_cast<uint8_t>(s[i]);
            if (c == 0U) return false;
            uint32_t extra = 0U;
            uint32_t value = 0U;
            if (c < 0x80U) { ++i; continue; }
            if (c >= 0xC2U && c <= 0xDFU) { extra = 1U; value = c & 0x1FU; }
            else if (c >= 0xE0U && c <= 0xEFU) { extra = 2U; value = c & 0x0FU; }
            else if (c >= 0xF0U && c <= 0xF4U) { extra = 3U; value = c & 0x07U; }
            else return false;
            if (i + extra >= n) return false;
            for (uint32_t j = 1U; j <= extra; ++j) {
                const uint8_t d = static_cast<uint8_t>(s[i + j]);
                if ((d & 0xC0U) != 0x80U) return false;
                value = (value << 6U) | (d & 0x3FU);
            }
            if ((extra == 1U && value < 0x80U) ||
                (extra == 2U && value < 0x800U) ||
                (extra == 3U && value < 0x10000U) ||
                (value >= 0xD800U && value <= 0xDFFFU) || value > 0x10FFFFU)
                return false;
            i += extra + 1U;
        }
        return true;
    }
};

class Settings {
public:
    using Persist = bool (*)(void*, const desktop_env::Theme&) noexcept;
    Settings() noexcept : committed_(desktop_env::default_dark_theme()),
        preview_(committed_), revision_(1U) {}
    bool preview(const desktop_env::Theme& theme) noexcept {
        if (!desktop_env::valid_theme(theme)) return false;
        preview_ = theme; bump(); return true;
    }
    bool commit(void* context, Persist persist) noexcept {
        if (context == nullptr || persist == nullptr || !persist(context, preview_))
            return false;
        committed_ = preview_; bump(); return true;
    }
    void rollback() noexcept { preview_ = committed_; bump(); }
    const desktop_env::Theme& current() const noexcept { return preview_; }
    const desktop_env::Theme& committed() const noexcept { return committed_; }
    uint32_t revision() const noexcept { return revision_; }
private:
    desktop_env::Theme committed_, preview_;
    uint32_t revision_;
    void bump() noexcept { ++revision_; if (revision_ == 0U) revision_ = 1U; }
};

} // namespace sosos::desktop_apps
#endif
