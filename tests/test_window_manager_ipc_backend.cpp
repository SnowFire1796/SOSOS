#include "sosos/window_manager_ipc_backend.hpp"

int main() {
    sosos::wm::IpcBackend backend;
    const sosos::wm::DispatcherBackend callbacks = backend.dispatcher_backend();
    if (callbacks.context != &backend || callbacks.create_surface == nullptr ||
        callbacks.remove_surface == nullptr || callbacks.apply_window == nullptr ||
        callbacks.damage_surface == nullptr || callbacks.resize_surface == nullptr || callbacks.supports_resize == nullptr ||
        callbacks.send_event == nullptr ||
        callbacks.send_reply == nullptr) return 1;
    if (callbacks.resize_surface(callbacks.context, 22U, 1U, 400U, 300U) ||
        callbacks.supports_resize(callbacks.context)) return 2;
    static_assert(sosos::wm::kIpcBackendMaxSurfaces ==
                  sosos::desktop::kMaxClients);
    static_assert((sosos::wm::kWmSurfaceLocalBase & 4095ULL) == 0U);
    return 0;
}
