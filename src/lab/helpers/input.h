/**
 * @file input.h
 * @ingroup lab
 * @brief Despachadores de teclado (CSI/SS3 con poll()) y ratón SGR para el Laboratorio AEDAv.
 */

#ifndef __LAB_HELPERS_INPUT_H__
#define __LAB_HELPERS_INPUT_H__

#include "state.h"
#include "../../utilities/gotoxy.h"
#include <algorithm>
#include <cctype>
#include <poll.h>
#include <sstream>
#include <string>
#include <termios.h>
#include <unistd.h>

namespace aedav_lab {

inline bool readByteWithTimeout(char& out, int timeout_ms) {
    struct pollfd pfd{STDIN_FILENO, POLLIN, 0};
    int pr = ::poll(&pfd, 1, timeout_ms);
    if (pr <= 0 || !(pfd.revents & POLLIN)) return false;
    return ::read(STDIN_FILENO, &out, 1) == 1;
}

inline void executeConsoleLine(LabState& st, const std::string& raw_cmd) {
    std::string cmd = trimCopy(raw_cmd);
    if (cmd.empty()) return;

    st.cmd_history.push_back(cmd);
    st.history_idx = static_cast<TX>(st.cmd_history.size());

    std::string low = toLowerCopy(cmd);
    if (low == "quit" || low == "exit" || low == "q") {
        st.should_exit = true;
        return;
    }
    if (low == "undo") {
        st.currentSandbox().undo(st.status_banner);
        return;
    }
    if (low == "redo") {
        st.currentSandbox().redo(st.status_banner);
        return;
    }
    if (low == "help" || low == "?") {
        st.show_help = true;
        return;
    }

    bool req_vtk = false;
    st.currentSandbox().executeCommand(cmd, st.status_banner, &req_vtk);
    if (req_vtk) st.pending_vtk_launch = true;
}

inline void handleTabNavigation(LabState& st, bool reverse) {
    TX cur = static_cast<TX>(st.focus);
    TX next = reverse ? ((cur + 3) % 4) : ((cur + 1) % 4);
    st.focus = static_cast<LabPane>(next);
}

inline void dragScrollbarTo(LabState& st, TX mx, TX my) {
    if (st.scroll_drag == ScrollDrag::CatalogV && st.hits.cat_v_bar.h > 1) {
        TX vr = st.catViewRows();
        TX max_s = std::max<TX>(0, static_cast<TX>(st.visible_rows.size()) - vr);
        TX rel = std::clamp<TX>(my - st.hits.cat_v_bar.y, 0, st.hits.cat_v_bar.h - 1);
        st.cat_scroll = (rel * max_s) / std::max<TX>(1, st.hits.cat_v_bar.h - 1);
    } else if (st.scroll_drag == ScrollDrag::CanvasV && st.hits.canvas_v_bar.h > 1) {
        TX max_s = std::max<TX>(0, st.canvas_graph_h - st.canvasViewH());
        TX rel = std::clamp<TX>(my - st.hits.canvas_v_bar.y, 0, st.hits.canvas_v_bar.h - 1);
        st.canvas_scroll_y = (rel * max_s) / std::max<TX>(1, st.hits.canvas_v_bar.h - 1);
        st.clampCanvasScroll();
    } else if (st.scroll_drag == ScrollDrag::CanvasH && st.hits.canvas_h_bar.w > 1) {
        TX max_s = std::max<TX>(0, st.canvas_graph_w - st.canvasViewW());
        TX rel = std::clamp<TX>(mx - st.hits.canvas_h_bar.x, 0, st.hits.canvas_h_bar.w - 1);
        st.canvas_scroll_x = (rel * max_s) / std::max<TX>(1, st.hits.canvas_h_bar.w - 1);
        st.clampCanvasScroll();
    } else if (st.scroll_drag == ScrollDrag::InspectorV && st.hits.insp_v_bar.h > 1) {
        TX max_s = std::max<TX>(0, st.insp_total_lines - st.inspViewH());
        TX rel = std::clamp<TX>(my - st.hits.insp_v_bar.y, 0, st.hits.insp_v_bar.h - 1);
        st.insp_scroll_y = (rel * max_s) / std::max<TX>(1, st.hits.insp_v_bar.h - 1);
        st.clampInspectorScroll();
    }
}

inline bool handleSgrMouse(LabState& st, const std::string& payload, char mc) {
    TX btn = 0, mx_1 = 1, my_1 = 1;
    char s1 = 0, s2 = 0;
    std::istringstream mss(payload);
    if (!(mss >> btn >> s1 >> mx_1 >> s2 >> my_1)) return false;

    TX mx = mx_1 - 1;
    TX my = my_1 - 1;
    bool is_release = (mc == 'm');
    bool is_drag    = (btn & 32) != 0;

    if (st.show_help) {
        if (btn & 64) {
            st.help_scroll += (btn & 1) ? 1 : -1;
            return true;
        }
        if (!is_release && !is_drag && (btn & 3) == 0) {
            st.show_help = false;
            return true;
        }
        return false;
    }

    if (btn & 64) {
        bool forward = (btn & 1) != 0;
        bool horiz_mod = (btn & (2 | 4 | 8 | 16)) != 0;
        if (st.hits.pane_catalog.contains(mx, my)) {
            st.moveCatalogCursor(forward ? 1 : -1);
            return true;
        }
        if (st.hits.pane_canvas.contains(mx, my)) {
            if (horiz_mod || (st.canvas_graph_h <= st.canvasViewH() && st.canvas_graph_w > st.canvasViewW())) {
                st.canvas_scroll_x += forward ? 4 : -4;
            } else {
                st.canvas_scroll_y += forward ? 2 : -2;
            }
            st.clampCanvasScroll();
            return true;
        }
        if (st.hits.pane_inspector.contains(mx, my)) {
            st.insp_scroll_y += forward ? 1 : -1;
            st.clampInspectorScroll();
            return true;
        }
        return false;
    }

    if (is_release && st.scroll_drag != ScrollDrag::None) {
        st.scroll_drag = ScrollDrag::None;
        return true;
    }
    if (is_drag && st.scroll_drag != ScrollDrag::None) {
        dragScrollbarTo(st, mx, my);
        return true;
    }
    if ((btn & 3) != 0 || is_release || is_drag) return false;

    // Barra superior
    if (st.hits.help_btn.contains(mx, my)) {
        st.show_help = !st.show_help;
        return true;
    }
    if (st.hits.exit_btn.contains(mx, my)) {
        st.should_exit = true;
        return false;
    }
    if (st.hits.tab_list.contains(mx, my)) {
        if (st.catalog_mode != CatalogMode::List) {
            st.catalog_mode = CatalogMode::List;
            st.rebuildCatalog(false);
        }
        st.focus = LabPane::Catalog;
        return true;
    }
    if (st.hits.tab_tree.contains(mx, my)) {
        if (st.catalog_mode != CatalogMode::InheritanceTree) {
            st.catalog_mode = CatalogMode::InheritanceTree;
            st.rebuildCatalog(false);
        }
        st.focus = LabPane::Catalog;
        return true;
    }

    // Scrollbars
    if (st.hits.cat_v_bar.contains(mx, my))    { st.scroll_drag = ScrollDrag::CatalogV;   dragScrollbarTo(st, mx, my); return true; }
    if (st.hits.canvas_v_bar.contains(mx, my)) { st.scroll_drag = ScrollDrag::CanvasV;    dragScrollbarTo(st, mx, my); return true; }
    if (st.hits.canvas_h_bar.contains(mx, my)) { st.scroll_drag = ScrollDrag::CanvasH;    dragScrollbarTo(st, mx, my); return true; }
    if (st.hits.insp_v_bar.contains(mx, my))   { st.scroll_drag = ScrollDrag::InspectorV; dragScrollbarTo(st, mx, my); return true; }

    // Controles del Lienzo Visual
    if (st.hits.color_btn.contains(mx, my)) {
        st.color_theme = nextColorTheme(st.color_theme);
        st.focus = LabPane::Canvas;
        return true;
    }
    if (st.hits.style_btn.contains(mx, my)) {
        st.line_style = nextLineStyle(st.line_style);
        st.focus = LabPane::Canvas;
        return true;
    }
    for (const auto& vr : st.hits.view_radios) {
        if (vr.rect.contains(mx, my)) {
            st.setCurrentViewIdx(vr.idx);
            st.focus = LabPane::Canvas;
            return true;
        }
    }

    // Filas del catálogo
    for (const auto& cr : st.hits.cat_rows) {
        if (cr.rect.contains(mx, my)) {
            bool already = (st.cat_cursor == cr.idx);
            st.cat_cursor = cr.idx;
            st.focus = LabPane::Catalog;
            if (already && st.catalog_mode == CatalogMode::InheritanceTree) {
                st.toggleTreeNodeExpand(false, false);
            } else {
                st.resetCanvasScroll();
                st.insp_scroll_y = 0;
                st.clampCatalogScroll();
            }
            return true;
        }
    }

    // Chips de operaciones rápidas
    for (const auto& ac : st.hits.action_chips) {
        if (ac.rect.contains(mx, my)) {
            const auto& actions = st.currentSandbox().actions();
            if (ac.idx >= 0 && static_cast<size_t>(ac.idx) < actions.size()) {
                const auto& act = actions[static_cast<size_t>(ac.idx)];
                st.focus = LabPane::Console;
                if (act.immediate) {
                    executeConsoleLine(st, act.command);
                } else {
                    st.setInput(act.command);
                    st.status_banner = "Completa argumentos: " + act.tooltip;
                }
                return true;
            }
        }
    }

    // Cambio de foco por clic en ventana
    if (st.hits.pane_catalog.contains(mx, my))   { st.focus = LabPane::Catalog;   return true; }
    if (st.hits.pane_canvas.contains(mx, my))    { st.focus = LabPane::Canvas;    return true; }
    if (st.hits.pane_inspector.contains(mx, my)) { st.focus = LabPane::Inspector; return true; }
    if (st.hits.pane_console.contains(mx, my))   { st.focus = LabPane::Console;   return true; }
    return false;
}

inline bool handleEscapeSequence(LabState& st) {
    char seq0 = 0;
    if (!readByteWithTimeout(seq0, 25)) {
        if (st.show_help) st.show_help = false;
        else st.focus = LabPane::Catalog;
        return true;
    }

    if (seq0 != '[' && seq0 != 'O') {
        if (st.show_help) st.show_help = false;
        st.has_pending_key = true;
        st.pending_key = seq0;
        return true;
    }

    if (seq0 == 'O') {
        char ss3 = 0;
        if (!readByteWithTimeout(ss3, 25)) return true;
        if (ss3 == 'P') { st.show_help = !st.show_help; return true; } // F1
        return false;
    }

    char seq1 = 0;
    if (!readByteWithTimeout(seq1, 25)) return true;

    if (seq1 == '<') {
        std::string payload;
        char mc = 0;
        while (readByteWithTimeout(mc, 25)) {
            if (mc == 'M' || mc == 'm') break;
            payload.push_back(mc);
        }
        return handleSgrMouse(st, payload, mc);
    }

    std::string params;
    char final_ch = seq1;
    if (seq1 < '@' || seq1 > '~') {
        params.push_back(seq1);
        final_ch = 0;
        char c = 0;
        while (readByteWithTimeout(c, 25)) {
            if (c >= '@' && c <= '~') { final_ch = c; break; }
            params.push_back(c);
        }
    }

    if (final_ch == 'Z') { // Shift+Tab
        if (!st.show_help) handleTabNavigation(st, true);
        return true;
    }

    if (st.show_help) {
        if (final_ch == 'A') --st.help_scroll;
        else if (final_ch == 'B') ++st.help_scroll;
        return true;
    }

    if (st.focus == LabPane::Catalog) {
        if (final_ch == 'A') st.moveCatalogCursor(-1);
        else if (final_ch == 'B') st.moveCatalogCursor(1);
        else if (final_ch == 'C') st.toggleTreeNodeExpand(true, false);
        else if (final_ch == 'D') st.toggleTreeNodeExpand(false, true);
        else if (params == "5" && final_ch == '~') st.moveCatalogCursor(-5);
        else if (params == "6" && final_ch == '~') st.moveCatalogCursor(5);
        return true;
    }

    if (st.focus == LabPane::Canvas) {
        if (final_ch == 'A') st.canvas_scroll_y -= 2;
        else if (final_ch == 'B') st.canvas_scroll_y += 2;
        else if (final_ch == 'D') {
            if (st.canvas_scroll_x > 0) st.canvas_scroll_x -= 4;
            else if (st.canvas_graph_w <= st.canvasViewW()) st.cycleCurrentView(-1);
        } else if (final_ch == 'C') {
            if (st.canvas_graph_w > st.canvasViewW()) st.canvas_scroll_x += 4;
            else st.cycleCurrentView(1);
        }
        st.clampCanvasScroll();
        return true;
    }

    if (st.focus == LabPane::Inspector) {
        if (final_ch == 'A') --st.insp_scroll_y;
        else if (final_ch == 'B') ++st.insp_scroll_y;
        st.clampInspectorScroll();
        return true;
    }

    // LabPane::Console
    if (final_ch == 'D') { if (st.input_cursor > 0) --st.input_cursor; }
    else if (final_ch == 'C') { if (st.input_cursor < st.input_buffer.size()) ++st.input_cursor; }
    else if (final_ch == 'H' || (params == "1" && final_ch == '~')) st.input_cursor = 0;
    else if (final_ch == 'F' || (params == "4" && final_ch == '~')) st.input_cursor = st.input_buffer.size();
    else if (params == "3" && final_ch == '~') st.deleteInputChar();
    else if (final_ch == 'A' && !st.cmd_history.empty()) {
        if (st.history_idx > 0) --st.history_idx;
        st.setInput(st.cmd_history[static_cast<size_t>(st.history_idx)]);
    } else if (final_ch == 'B') {
        if (st.history_idx + 1 < static_cast<TX>(st.cmd_history.size())) {
            ++st.history_idx;
            st.setInput(st.cmd_history[static_cast<size_t>(st.history_idx)]);
        } else {
            st.history_idx = static_cast<TX>(st.cmd_history.size());
            st.setInput();
        }
    }
    return true;
}

inline bool handleRegularKey(LabState& st, char ch) {
    if (ch == 4) return false; // Ctrl+D
    if (ch == 26) { st.currentSandbox().undo(st.status_banner); return true; } // Ctrl+Z
    if (ch == 25) { st.currentSandbox().redo(st.status_banner); return true; } // Ctrl+Y

    if (st.show_help) {
        if (ch == '?' || ch == 'q' || ch == 'Q') st.show_help = false;
        return true;
    }

    if (ch == '\t') {
        handleTabNavigation(st, false);
        return true;
    }

    if (st.focus != LabPane::Console) {
        char low = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
        if (low == 'q') return false;
        if (ch == '?') { st.show_help = true; return true; }
        if (low == 'm' || low == 'h') {
            st.catalog_mode = (st.catalog_mode == CatalogMode::List)
                ? CatalogMode::InheritanceTree
                : CatalogMode::List;
            st.rebuildCatalog(false);
            return true;
        }
        if (low == 'v') { st.cycleCurrentView(1); return true; }
        if (low == 'c') { st.color_theme = nextColorTheme(st.color_theme); return true; }
        if (low == 'l') { st.line_style = nextLineStyle(st.line_style); return true; }
        if (ch >= '1' && ch <= '6') {
            TX v = ch - '1';
            if (v < static_cast<TX>(st.currentSandbox().views().size())) {
                st.setCurrentViewIdx(v);
            }
            return true;
        }
        if (st.focus == LabPane::Catalog && (ch == '\n' || ch == '\r' || ch == ' ')) {
            if (st.catalog_mode == CatalogMode::InheritanceTree &&
                st.toggleTreeNodeExpand(false, false)) {
                return true;
            }
            st.focus = LabPane::Console;
            return true;
        }
        if (ch == ':' || ch == '/') {
            st.focus = LabPane::Console;
            return true;
        }
        return true;
    }

    // LabPane::Console
    if (ch == '\n' || ch == '\r') {
        std::string cmd = st.input_buffer;
        st.setInput();
        executeConsoleLine(st, cmd);
        return !st.should_exit;
    }
    if (ch == 21) { st.setInput(); return true; } // Ctrl+U
    if (ch == 127 || ch == '\b') { st.backspaceInputChar(); return true; }
    if (std::isprint(static_cast<unsigned char>(ch))) {
        st.insertInputChar(ch);
    }
    return true;
}

} // namespace aedav_lab

#endif // __LAB_HELPERS_INPUT_H__
