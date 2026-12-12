/**
 * @file renderer.h
 * @ingroup lab
 * @brief Renderizador 2D sincronizado (DEC 2026) de la barra superior, las 4 ventanas, scrollbars y modal de ayuda.
 */

#ifndef __LAB_HELPERS_RENDERER_H__
#define __LAB_HELPERS_RENDERER_H__

#include "state.h"
#include "../../utilities/ansi_metrics.h"
#include "../../utilities/ansi_style.h"
#include "../../utilities/gotoxy.h"
#include <algorithm>
#include <mutex>
#include <sstream>
#include <string>
#include <vector>

namespace aedav_lab {

inline std::string repeatStr(const std::string& glyph, size_t n) {
    std::string out;
    out.reserve(glyph.size() * n);
    for (size_t i = 0; i < n; ++i) out += glyph;
    return out;
}

inline void drawLabVScrollbar(LabState& st, TX x, TX y, TX h, TX scroll_pos, TX max_scroll) {
    if (h <= 0) return;
    TX thumb_h = std::min<TX>(2, h);
    TX thumb = (max_scroll > 0) ? (scroll_pos * (h - thumb_h)) / max_scroll : 0;
    for (TX r = 0; r < h; ++r) {
        gotoxy(st.ros(), x, y + r);
        st.ros() << ((r >= thumb && r < thumb + thumb_h)
                         ? styled("█").bright_cyan().bold()
                         : styled("│").dim());
    }
}

inline void drawLabHScrollbar(LabState& st, TX x0, TX y, TX len, TX thumb_w, TX scroll_pos, TX max_scroll, bool active) {
    if (len <= 0) return;
    TX eff_w = std::min(thumb_w, len);
    TX thumb = (max_scroll > 0) ? (scroll_pos * (len - eff_w)) / max_scroll : 0;
    gotoxy(st.ros(), x0, y);
    for (TX i = 0; i < len; ++i) {
        if (i >= thumb && i < thumb + eff_w) st.ros() << styled("▬").bright_cyan().bold();
        else st.ros() << (active ? styled("─").bright_cyan().bold() : styled("─").gray());
    }
}

inline void drawLabFrame(LabState& st, TX x, TX y, TX w, TX h,
                         const std::string& title, bool active_focus, bool clear_interior = true) {
    if (w < 4 || h < 2) return;
    auto border = [&](const std::string& g) {
        return active_focus ? styled(g).bright_cyan().bold().str() : styled(g).gray().str();
    };
    size_t inner_w = static_cast<size_t>(w - 2);
    std::string full_title = " " + title + " ";
    if (inner_w > 2 && visible_length(full_title) > inner_w - 2) {
        full_title = Ansi::fitWidth(full_title, inner_w - 2);
    }
    size_t tvlen = visible_length(full_title);

    gotoxy(st.ros(), x, y);
    st.ros() << border("╭─")
             << (active_focus ? styled(full_title).badge_cyan().str() : styled(full_title).bright_white().bold().str());
    size_t used = 1 + tvlen;
    if (inner_w > used) st.ros() << border(repeatStr("─", inner_w - used));
    st.ros() << border("╮");

    std::string blank_inner(inner_w, ' ');
    for (TX row = y + 1; row < y + h - 1; ++row) {
        gotoxy(st.ros(), x, row);
        if (clear_interior) {
            st.ros() << border("│") << blank_inner << border("│");
        } else {
            st.ros() << border("│") << " ";
            gotoxy(st.ros(), x + w - 2, row);
            st.ros() << " " << border("│");
        }
    }

    gotoxy(st.ros(), x, y + h - 1);
    st.ros() << border("╰" + repeatStr("─", inner_w) + "╯");
}

inline void renderTopBar(LabState& st) {
    gotoxy(st.ros(), 0, 0);
    std::string brand = styled(" ◆ AEDAv Lab ").badge_blue().str();

    std::string list_txt = (st.catalog_mode == CatalogMode::List) ? " ● Lista " : " ○ Lista ";
    std::string tree_txt = (st.catalog_mode == CatalogMode::InheritanceTree) ? " ● Herencia " : " ○ Herencia ";
    std::string list_btn = (st.catalog_mode == CatalogMode::List)
        ? styled(list_txt).badge_cyan().str()
        : styled(list_txt).gray().str();
    std::string tree_btn = (st.catalog_mode == CatalogMode::InheritanceTree)
        ? styled(tree_txt).badge_cyan().str()
        : styled(tree_txt).gray().str();

    TX x = 0;
    std::ostringstream left;
    left << brand << " ";
    x += static_cast<TX>(visible_length(left.str()));

    st.hits.tab_list = {x, 0, static_cast<TX>(visible_length(list_txt)), 1};
    left << list_btn << " ";
    x += static_cast<TX>(visible_length(list_txt)) + 1;

    st.hits.tab_tree = {x, 0, static_cast<TX>(visible_length(tree_txt)), 1};
    left << tree_btn << styled(" │ ").gray()
         << styled(st.currentSandbox().name()).bright_yellow().bold()
         << styled(" │ ").gray()
         << styled(st.currentSandbox().subtitle()).dim();

    std::string help_txt = "[?]";
    std::string exit_txt = "[Salir]";
    std::string right = styled(help_txt).bright_cyan().str() + " " + styled(exit_txt).gray().str();
    size_t rw = visible_length(right);
    size_t tw = static_cast<size_t>(st.total_width);

    if (tw > rw + 4) {
        std::string fitted_left = Ansi::fitWidth(left.str(), tw - rw - 1);
        TX exit_x = static_cast<TX>(tw - visible_length(exit_txt));
        TX help_x = exit_x - 1 - static_cast<TX>(visible_length(help_txt));
        st.hits.help_btn = {help_x, 0, static_cast<TX>(visible_length(help_txt)), 1};
        st.hits.exit_btn = {exit_x, 0, static_cast<TX>(visible_length(exit_txt)), 1};
        st.ros() << fitted_left << " " << right;
    } else {
        st.hits.help_btn = {};
        st.hits.exit_btn = {};
        st.ros() << Ansi::fitWidth(left.str(), tw);
    }
}

inline void renderCatalogWindow(LabState& st) {
    bool focused = !st.show_help && st.focus == LabPane::Catalog;
    std::string title = (st.catalog_mode == CatalogMode::List) ? "1. Estructuras (Lista)" : "1. Árbol Herencia";
    TX h = st.total_height - 1;
    drawLabFrame(st, 0, 1, st.cat_w, h, title, focused, true);
    st.hits.pane_catalog = {0, 1, st.cat_w, h};

    size_t inner_w = static_cast<size_t>(std::max<TX>(4, st.cat_w - 4));
    gotoxy(st.ros(), 2, 2);
    std::string hint = (st.catalog_mode == CatalogMode::List)
        ? styled(" [m] Cambiar a Herencia").dim().str()
        : styled(" [←/→] Colapsar/Expandir").dim().str();
    st.ros() << Ansi::fitWidth(hint, inner_w);

    TX vr = st.catViewRows();
    st.hits.cat_rows.clear();
    for (TX r = 0; r < vr; ++r) {
        TX row_idx = st.cat_scroll + r;
        TX y = 3 + r;
        if (row_idx < 0 || static_cast<size_t>(row_idx) >= st.visible_rows.size()) break;
        const auto& row = st.visible_rows[static_cast<size_t>(row_idx)];

        gotoxy(st.ros(), 2, y);
        if (row.is_header) {
            std::string hdr = "── " + row.display + " ";
            if (visible_length(hdr) < inner_w) hdr += repeatStr("─", inner_w - visible_length(hdr));
            st.ros() << styled(Ansi::fitWidth(hdr, inner_w)).cyan().bold();
            continue;
        }

        bool selected = (row_idx == st.cat_cursor);
        std::string prefix = selected ? "▸ " : "  ";
        if (st.catalog_mode == CatalogMode::InheritanceTree) prefix = "";

        std::string txt = prefix + row.display;
        if (!row.tag.empty() && visible_length(txt) + row.tag.size() + 2 <= inner_w) {
            size_t gap = inner_w - visible_length(txt) - visible_length(row.tag);
            txt += std::string(gap, ' ') + row.tag;
        }
        std::string fitted = Ansi::fitWidth(txt, inner_w);
        if (selected) st.ros() << (focused ? styled(fitted).badge_cyan() : styled(fitted).badge_blue());
        else if (row.tag == "◆Diamante" || row.tag == "◆ doble") st.ros() << styled(fitted).bright_magenta();
        else st.ros() << styled(fitted).bright_white();

        st.hits.cat_rows.push_back({row_idx, UiRect{1, y, st.cat_w - 2, 1}});
    }

    TX total_rows = static_cast<TX>(st.visible_rows.size());
    if (total_rows > vr) {
        TX sb_x = st.cat_w - 2;
        st.hits.cat_v_bar = {sb_x, 3, 1, vr};
        drawLabVScrollbar(st, sb_x, 3, vr, st.cat_scroll, std::max<TX>(1, total_rows - vr));
    } else {
        st.hits.cat_v_bar = {};
    }
}

inline void renderCanvasWindow(LabState& st) {
    bool focused = !st.show_help && st.focus == LabPane::Canvas;
    auto& sb = st.currentSandbox();
    drawLabFrame(st, st.right_x, 1, st.right_w, st.canvas_h, "2. Lienzo Visual — " + sb.name(), focused, true);
    st.hits.pane_canvas = {st.right_x, 1, st.right_w, st.canvas_h};

    TX inner_x = st.right_x + 2;
    size_t inner_w = static_cast<size_t>(std::max<TX>(8, st.right_w - 4));

    // Fila y=2: Radio toggles de todas las representaciones disponibles
    const auto& views = sb.views();
    TX active_v = st.currentViewIdx();
    st.hits.view_radios.clear();
    gotoxy(st.ros(), inner_x, 2);
    TX cur_x = inner_x;
    for (size_t i = 0; i < views.size(); ++i) {
        bool on = (static_cast<TX>(i) == active_v);
        std::string chip = std::string(on ? "(●)" : "( )") + " " + std::to_string(i + 1) + "." + views[i].label + " ";
        TX cw = static_cast<TX>(visible_length(chip));
        if (cur_x + cw > st.right_x + st.right_w - 2) break;
        st.ros() << (on ? styled(chip).badge_cyan().str() : styled(chip).bright_white().str()) << " ";
        st.hits.view_radios.push_back({static_cast<TX>(i), UiRect{cur_x, 2, cw, 1}});
        cur_x += cw + 1;
    }

    // Fila y=3: Controles transversales de Color y Trazo + Mixins
    gotoxy(st.ros(), inner_x, 3);
    std::string color_lbl = "[c Color: " + colorThemeName(st.color_theme) + "]";
    std::string style_lbl = "[l Trazo: " + lineStyleName(st.line_style) + "]";
    TX cx0 = inner_x;
    TX cw0 = static_cast<TX>(visible_length(color_lbl));
    TX sx0 = cx0 + cw0 + 1;
    TX sw0 = static_cast<TX>(visible_length(style_lbl));
    st.hits.color_btn = {cx0, 3, cw0, 1};
    st.hits.style_btn = {sx0, 3, sw0, 1};

    std::string bar2 = styled(color_lbl).bright_yellow().bold().str() + " " +
                       styled(style_lbl).bright_green().bold().str() + "  " +
                       styled(sb.mixinsSummary()).dim().str();
    st.ros() << Ansi::fitWidth(bar2, inner_w);

    // Viewport recortado y=4 .. y+canvas_h-2
    TX vw = st.canvasViewW();
    TX vh = st.canvasViewH();
    TX gw = 1, gh = 1;
    auto lines = sb.renderCanvas(active_v, st.color_theme, st.line_style,
                                 vw, vh, st.canvas_scroll_x, st.canvas_scroll_y, gw, gh);
    st.canvas_graph_w = std::max<TX>(1, gw);
    st.canvas_graph_h = std::max<TX>(1, gh);
    st.clampCanvasScroll();

    // Si el scroll fue clampeado tras cambio de grafo, re-renderizar si es necesario
    for (TX r = 0; r < vh; ++r) {
        gotoxy(st.ros(), inner_x, 4 + r);
        std::string line = (static_cast<size_t>(r) < lines.size()) ? lines[static_cast<size_t>(r)] : "";
        st.ros() << Ansi::fitWidth(line, static_cast<size_t>(vw));
    }

    if (st.canvas_graph_h > vh) {
        TX sb_x = st.right_x + st.right_w - 2;
        st.hits.canvas_v_bar = {sb_x, 4, 1, vh};
        drawLabVScrollbar(st, sb_x, 4, vh, st.canvas_scroll_y, std::max<TX>(1, st.canvas_graph_h - vh));
    } else {
        st.hits.canvas_v_bar = {};
    }

    if (st.canvas_graph_w > vw) {
        TX sb_y = st.canvas_h;
        TX sb_len = std::max<TX>(4, vw);
        TX thumb_w = std::max<TX>(3, (sb_len * vw) / std::max<TX>(1, st.canvas_graph_w));
        st.hits.canvas_h_bar = {inner_x, sb_y, sb_len, 1};
        drawLabHScrollbar(st, inner_x, sb_y, sb_len, thumb_w, st.canvas_scroll_x,
                          std::max<TX>(1, st.canvas_graph_w - vw), focused);
    } else {
        st.hits.canvas_h_bar = {};
    }
}

inline void renderInspectorWindow(LabState& st) {
    bool focused = !st.show_help && st.focus == LabPane::Inspector;
    drawLabFrame(st, st.right_x, st.bottom_y, st.insp_w, st.bottom_h, "3. Inspector & Invariantes", focused, true);
    st.hits.pane_inspector = {st.right_x, st.bottom_y, st.insp_w, st.bottom_h};

    auto lines = st.currentSandbox().inspectorLines();
    lines.insert(lines.begin(), styled("Mixins: ").dim().str() + st.currentSandbox().mixinsSummary());
    st.insp_total_lines = static_cast<TX>(lines.size());
    st.clampInspectorScroll();

    TX vh = st.inspViewH();
    size_t inner_w = static_cast<size_t>(std::max<TX>(6, st.insp_w - 4));
    for (TX r = 0; r < vh; ++r) {
        TX idx = st.insp_scroll_y + r;
        gotoxy(st.ros(), st.right_x + 2, st.bottom_y + 1 + r);
        if (idx >= 0 && static_cast<size_t>(idx) < lines.size()) {
            st.ros() << Ansi::fitWidth(lines[static_cast<size_t>(idx)], inner_w);
        }
    }

    if (st.insp_total_lines > vh) {
        TX sb_x = st.right_x + st.insp_w - 2;
        st.hits.insp_v_bar = {sb_x, st.bottom_y + 1, 1, vh};
        drawLabVScrollbar(st, sb_x, st.bottom_y + 1, vh, st.insp_scroll_y, std::max<TX>(1, st.insp_total_lines - vh));
    } else {
        st.hits.insp_v_bar = {};
    }
}

inline void renderConsoleWindow(LabState& st) {
    bool focused = !st.show_help && st.focus == LabPane::Console;
    drawLabFrame(st, st.cons_x, st.bottom_y, st.cons_w, st.bottom_h, "4. Operaciones & Consola", focused, true);
    st.hits.pane_console = {st.cons_x, st.bottom_y, st.cons_w, st.bottom_h};

    TX inner_x = st.cons_x + 2;
    TX max_x = st.cons_x + st.cons_w - 2;
    size_t inner_w = static_cast<size_t>(std::max<TX>(6, st.cons_w - 4));

    // Chips clicables de acciones en hasta 2 filas
    const auto& actions = st.currentSandbox().actions();
    st.hits.action_chips.clear();
    TX row = 0;
    TX cx = inner_x;
    gotoxy(st.ros(), inner_x, st.bottom_y + 1);
    for (size_t i = 0; i < actions.size(); ++i) {
        std::string chip = "[" + actions[i].label + "]";
        TX cw = static_cast<TX>(visible_length(chip));
        if (cx + cw > max_x) {
            ++row;
            if (row >= 2 || st.bottom_y + 1 + row >= st.bottom_y + st.bottom_h - 3) break;
            cx = inner_x;
            gotoxy(st.ros(), inner_x, st.bottom_y + 1 + row);
        }
        st.ros() << (actions[i].immediate ? styled(chip).bright_green().str() : styled(chip).bright_cyan().str()) << " ";
        st.hits.action_chips.push_back({static_cast<TX>(i), UiRect{cx, st.bottom_y + 1 + row, cw, 1}});
        cx += cw + 1;
    }

    TX banner_y = st.bottom_y + st.bottom_h - 4;
    if (banner_y > st.bottom_y + 2) {
        gotoxy(st.ros(), inner_x, banner_y);
        st.ros() << Ansi::fitWidth(styled(st.status_banner).bright_yellow().str(), inner_w);
    }

    // Prompt
    TX prompt_y = st.bottom_y + st.bottom_h - 3;
    if (prompt_y > st.bottom_y + 1) {
        gotoxy(st.ros(), inner_x, prompt_y);
        std::string prefix = focused ? styled(" > ").badge_green().str() : styled(" > ").dim().str();
        size_t avail = (inner_w > 4) ? (inner_w - 4) : 4;
        std::string buf_disp;
        if (focused) {
            size_t start = (st.input_cursor >= avail) ? (st.input_cursor - avail + 1) : 0;
            std::string vis = st.input_buffer.substr(start, avail);
            size_t rel = st.input_cursor - start;
            for (size_t k = 0; k <= vis.size(); ++k) {
                if (k == rel) {
                    std::string cur_ch = (k < vis.size()) ? std::string(1, vis[k]) : " ";
                    buf_disp += styled(cur_ch).pure_black().bg_bright_white().str();
                } else if (k < vis.size()) {
                    buf_disp.push_back(vis[k]);
                }
            }
        } else {
            buf_disp = st.input_buffer.empty()
                ? styled("Clic o Tab para escribir comando...").dim().str()
                : Ansi::fitWidth(st.input_buffer, avail);
        }
        st.ros() << prefix << " " << Ansi::fitWidth(buf_disp, avail);
    }

    // Pie de consola
    TX foot_y = st.bottom_y + st.bottom_h - 2;
    if (foot_y > prompt_y) {
        gotoxy(st.ros(), inner_x, foot_y);
        std::string undo_tag = st.currentSandbox().canUndo() ? "[Ctrl+Z Undo]" : "[Undo]";
        std::string redo_tag = st.currentSandbox().canRedo() ? "[Ctrl+Y Redo]" : "[Redo]";
        std::string foot = styled("[Enter] Ejecutar  ").dim().str() +
                           (st.currentSandbox().canUndo() ? styled(undo_tag).bright_cyan().str() : styled(undo_tag).dim().str()) + " " +
                           (st.currentSandbox().canRedo() ? styled(redo_tag).bright_cyan().str() : styled(redo_tag).dim().str()) + " " +
                           styled("[Ctrl+D Salir]").dim().str();
        st.ros() << Ansi::fitWidth(foot, inner_w);
    }
}

inline void renderHelpModal(LabState& st) {
    TX mw = std::min<TX>(74, st.total_width - 4);
    TX mh = std::min<TX>(22, st.total_height - 4);
    TX mx = (st.total_width - mw) / 2;
    TX my = (st.total_height - mh) / 2;
    drawLabFrame(st, mx, my, mw, mh, "Ayuda rápida — AEDAv Lab", true, true);

    static const char* kHelpLines[] = {
        "Navegación Global:",
        "  ↑/↓ o Clic         Seleccionar estructura o mover scroll según ventana",
        "  ←/→ (en Herencia)  Colapsar / Expandir ramas del árbol C++23",
        "  m                  Alternar catálogo: Lista por familias ↔ Árbol Herencia",
        "  Tab / Shift+Tab    Rotar foco entre las 4 ventanas independientes",
        "  Ctrl+D / [Salir]   Salir limpio del Laboratorio",
        "",
        "Lienzo Visual (Ventana 2):",
        "  v o 1..6           Cambiar modo de vista (Vertical, Horizontal, Dual, Euler...)",
        "  c                  Alternar paleta de color (Semántico / Modular / Plano)",
        "  l                  Alternar estilo de trazos (Rounded / Sharp / Slash / Ascii)",
        "  Flechas / Rueda    Desplazar (pan) el diagrama en el viewport recortado",
        "",
        "Operaciones y Consola (Ventana 4):",
        "  Clic en chip       Ejecuta acción inmediata o pre-rellena comando con args",
        "  Enter              Ejecuta el comando escrito (save/load persisten en output/lab/)",
        "  Ctrl+Z / Ctrl+Y    Deshacer / Rehacer mutación en la estructura activa",
        "  ? / F1 / Esc       Abrir o cerrar esta ventana de ayuda"
    };
    constexpr TX total = static_cast<TX>(sizeof(kHelpLines) / sizeof(kHelpLines[0]));
    TX vh = std::max<TX>(2, mh - 3);
    st.help_scroll = std::clamp<TX>(st.help_scroll, 0, std::max<TX>(0, total - vh));
    size_t iw = static_cast<size_t>(std::max<TX>(8, mw - 4));
    for (TX r = 0; r < vh; ++r) {
        TX idx = st.help_scroll + r;
        gotoxy(st.ros(), mx + 2, my + 1 + r);
        if (idx < total) {
            std::string s = kHelpLines[idx];
            st.ros() << Ansi::fitWidth((s.ends_with(":") ? styled(s).bright_cyan().bold().str() : s), iw);
        }
    }
    gotoxy(st.ros(), mx + 2, my + mh - 2);
    st.ros() << Ansi::fitWidth(styled("Pulsa Esc, ? o q para cerrar").dim().str(), iw);
}

inline void renderAll(LabState& st, bool force_clear = false) {
    std::lock_guard<std::mutex> lk(st.output_mtx);
    st.updateLayout();
    st.frame_buf.str("");
    st.frame_buf.clear();

    if (force_clear) {
        Ansi::clearAndSaveOrigin(st.ros());
    } else if (st.interactive_alt_screen) {
        st.ros() << Ansi::CURSOR_HOME << Ansi::CURSOR_SAVE;
    }

    renderTopBar(st);
    renderCatalogWindow(st);
    renderCanvasWindow(st);
    renderInspectorWindow(st);
    renderConsoleWindow(st);
    if (st.show_help) renderHelpModal(st);

    Ansi::flushSynchronizedFrame(st.os, st.frame_buf.str());
}

} // namespace aedav_lab

#endif // __LAB_HELPERS_RENDERER_H__
