#include "sosos/desktop_shell.hpp"
int main() {
    using namespace sosos::shell;
    DesktopState state;
    if (!state.initialize() || state.workspace_count() != 1U) return 1;
    uint32_t coding = 0U, research = 0U;
    if (!state.create_workspace("Coding", &coding) || coding != 1U) return 2;
    if (!state.create_workspace("Research", &research) || research != 2U) return 3;
    if (state.create_workspace("Coding", &research)) return 4;
    if (!state.rename_workspace(coding, "Development")) return 5;
    if (state.rename_workspace(research, "Development")) return 6;
    WindowRef terminal{2U, 0U, 7U}, browser{3U, 0U, 9U};
    if (!state.register_window(terminal, 42U, 100U)) return 7;
    if (!state.window_visible_on_active_workspace(terminal)) return 8;
    if (!state.move_window_to_workspace(terminal, 42U, coding)) return 9;
    if (state.window_visible_on_active_workspace(terminal)) return 10;
    if (!state.switch_workspace(coding) ||
        !state.window_visible_on_active_workspace(terminal)) return 11;
    if (state.move_window_to_workspace(terminal, 99U, research)) return 12;
    if (!state.register_window(browser, 43U, 200U)) return 13;
    if (!state.set_window_on_all_workspaces(browser, 43U, true)) return 14;
    if (!state.switch_workspace(research) ||
        !state.window_visible_on_active_workspace(browser)) return 15;
    if (!state.add_pinned_app(100U) || !state.add_pinned_app(200U) ||
        state.add_pinned_app(100U)) return 16;
    if (!state.move_pinned_app(200U, 0U) ||
        state.pinned_app(0U) != 200U || state.pinned_app(1U) != 100U) return 17;
    if (!state.remove_pinned_app(100U) || state.pinned_count() != 1U) return 18;
    PanelConfig panel{PanelEdge::Top, 1U, 1U, 0U, 48U, 0U};
    if (!state.configure_panel(panel) || state.panel().edge != PanelEdge::Top) return 19;
    panel.thickness = 200U;
    if (state.configure_panel(panel)) return 20;
    if (!state.remove_workspace(research) || state.workspace_count() != 2U) return 21;
    if (!state.unregister_window(terminal, 42U) ||
        state.unregister_window(terminal, 42U)) return 22;
    state.set_show_all_workspaces(true);
    if (!state.window_visible_on_active_workspace(browser)) return 23;
    return 0;
}
