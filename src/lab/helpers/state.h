/**
 * @file state.h
 * @ingroup lab
 * @brief Estado reactivo, catálogo dual, geometría multi-ventana y HitMap del Laboratorio AEDAv.
 */

#ifndef __LAB_HELPERS_STATE_H__
#define __LAB_HELPERS_STATE_H__

#include "../catalog.h"
#include "../sandbox.h"
#include "../sandboxes/arch_sandbox.h"
#include "../sandboxes/seq_list_sandbox.h"
#include "../sandboxes/heap_tree_sandbox.h"
#include "../sandboxes/btree_sandbox.h"
#include "../sandboxes/assoc_graph_sandbox.h"
#include <algorithm>
#include <array>
#include <iostream>
#include <memory>
#include <mutex>
#include <sstream>
#include <string>
#include <sys/ioctl.h>
#include <unistd.h>
#include <vector>

namespace aedav_lab {

struct UiRect {
    TX x = 0, y = 0, w = 0, h = 0;
    bool contains(TX mx, TX my) const {
        return w > 0 && h > 0 && mx >= x && mx < x + w && my >= y && my < y + h;
    }
};

enum class ScrollDrag : uint8_t { None = 0, CatalogV, CanvasV, CanvasH, InspectorV };

struct LabHitMap {
    UiRect tab_list;
    UiRect tab_tree;
    UiRect help_btn;
    UiRect exit_btn;
    UiRect color_btn;
    UiRect style_btn;
    UiRect pane_catalog;
    UiRect pane_canvas;
    UiRect pane_inspector;
    UiRect pane_console;
    UiRect cat_v_bar;
    UiRect canvas_v_bar;
    UiRect canvas_h_bar;
    UiRect insp_v_bar;

    struct IdxRect { TX idx; UiRect rect; };
    std::vector<IdxRect> cat_rows;
    std::vector<IdxRect> view_radios;
    std::vector<IdxRect> action_chips;
};

struct LabState {
    std::ostream& os;
    std::mutex output_mtx;
    std::ostringstream frame_buf;

    // Colección de sandboxes indexados por StructureId
    std::array<std::unique_ptr<IStructureSandbox>, kStructureCount> sandboxes;

    // Navegación del catálogo
    CatalogMode catalog_mode = CatalogMode::List;
    std::array<bool, 24> tree_expanded{};
    std::vector<CatalogRow> visible_rows;
    std::vector<size_t> tree_node_indices; // índice en inheritanceDefinitions() cuando está en InheritanceTree
    TX cat_cursor = 1; // fila seleccionada en visible_rows
    TX cat_scroll = 0;

    // Estado por estructura (vista seleccionada)
    std::array<TX, kStructureCount> active_view{};
    ColorTheme color_theme = ColorTheme::Semantic;
    ConsoleLineStyle line_style = ConsoleLineStyle::Rounded;

    // Foco y modales
    LabPane focus = LabPane::Catalog;
    bool show_help = false;
    TX help_scroll = 0;
    bool should_exit = false;
    bool interactive_alt_screen = false;
    bool pending_vtk_launch = false;

    // Scroll del Lienzo Visual e Inspector
    TX canvas_scroll_x = 0;
    TX canvas_scroll_y = 0;
    TX canvas_graph_w = 1;
    TX canvas_graph_h = 1;
    TX insp_scroll_y = 0;
    TX insp_total_lines = 1;

    // Consola de comandos
    std::string input_buffer;
    size_t input_cursor = 0;
    std::vector<std::string> cmd_history;
    TX history_idx = 0;
    std::string status_banner = "Clic/Flechas: elegir · Tab: panel · ?: Ayuda";

    // Geometría de terminal
    TX total_width = 120;
    TX total_height = 34;
    TX cat_w = 30;
    TX right_x = 30;
    TX right_w = 90;
    TX canvas_h = 19;
    TX bottom_y = 20;
    TX bottom_h = 14;
    TX insp_w = 43;
    TX cons_x = 73;
    TX cons_w = 47;

    // Ratón y lookahead
    ScrollDrag scroll_drag = ScrollDrag::None;
    bool has_pending_key = false;
    char pending_key = 0;
    LabHitMap hits;

    explicit LabState(std::ostream& out = std::cout) : os(out) {
        tree_expanded.fill(true);
        initSandboxes();
        rebuildCatalog(true);
    }

    std::ostream& ros() { return frame_buf; }

    void initSandboxes() {
        sandboxes[static_cast<size_t>(StructureId::ArchIterableCore)]     = std::make_unique<ArchSandbox>(StructureId::ArchIterableCore);
        sandboxes[static_cast<size_t>(StructureId::ArchContainerCore)]    = std::make_unique<ArchSandbox>(StructureId::ArchContainerCore);
        sandboxes[static_cast<size_t>(StructureId::ArchGeneralContainer)] = std::make_unique<ArchSandbox>(StructureId::ArchGeneralContainer);
        sandboxes[static_cast<size_t>(StructureId::ArchBaseView)]         = std::make_unique<ArchSandbox>(StructureId::ArchBaseView);
        sandboxes[static_cast<size_t>(StructureId::ArchMixins)]           = std::make_unique<ArchSandbox>(StructureId::ArchMixins);

        sandboxes[static_cast<size_t>(StructureId::Vector)] = std::make_unique<VectorSandbox>();
        sandboxes[static_cast<size_t>(StructureId::LinkedList)] = std::make_unique<ListSandbox<LinkedList<LinkedListAscTraits<TX>>, false, false>>(
            StructureId::LinkedList, "LinkedList<TX>",
            "Lista simplemente enlazada con inserción al final O(1) y ordenada",
            "Callable · Searchable · Applicable · Printable · Readable · Drawable", "linked_list.txt");
        sandboxes[static_cast<size_t>(StructureId::DoubleLinkedList)] = std::make_unique<ListSandbox<DoubleLinkedList<DoubleLinkedListAscTraits<TX>>, true, false>>(
            StructureId::DoubleLinkedList, "DoubleLinkedList<TX>",
            "Lista doblemente enlazada (m_pPrev + recorrido inverso O(1))",
            "Callable · Searchable · Applicable · Reversible · Printable · Readable · Drawable", "double_linked_list.txt");
        sandboxes[static_cast<size_t>(StructureId::CircularLinkedList)] = std::make_unique<ListSandbox<CircularLinkedList<LinkedListAscTraits<TX>>, false, true>>(
            StructureId::CircularLinkedList, "CircularLinkedList<TX>",
            "Lista circular simple (m_pTail->m_pNext = m_pRoot) + CircularListLayout",
            "Callable · Searchable · Applicable · Printable · Readable · Drawable", "circular_linked_list.txt");
        sandboxes[static_cast<size_t>(StructureId::CircularDoubleLinkedList)] = std::make_unique<ListSandbox<CircularDoubleLinkedList<DoubleLinkedListAscTraits<TX>>, true, true>>(
            StructureId::CircularDoubleLinkedList, "CircularDoubleLinkedList<TX>",
            "Herencia virtual en diamante: Circular + Double (ciclo bidireccional)",
            "Callable · Searchable · Applicable · Reversible · Printable · Readable · Drawable", "circular_double_linked_list.txt");

        sandboxes[static_cast<size_t>(StructureId::MinHeap)] = std::make_unique<HeapSandbox<MinHeap, true>>();
        sandboxes[static_cast<size_t>(StructureId::MaxHeap)] = std::make_unique<HeapSandbox<MaxHeap, false>>();
        sandboxes[static_cast<size_t>(StructureId::BinaryTree)] = std::make_unique<BinaryTreeSandbox<BinaryTree<BinaryTreeAscTraits<TX>>, false>>();
        sandboxes[static_cast<size_t>(StructureId::AVLTree)]    = std::make_unique<BinaryTreeSandbox<AVLTree<BinaryTreeAscTraits<TX>>, true>>();
        sandboxes[static_cast<size_t>(StructureId::MerkleTree)] = std::make_unique<MerkleTreeSandbox>();

        sandboxes[static_cast<size_t>(StructureId::BTree)]     = std::make_unique<BTreeFamilySandbox<BTree<BTreeAscTraits<TX>>, BTreeFlavor::Classic>>();
        sandboxes[static_cast<size_t>(StructureId::BStarTree)] = std::make_unique<BTreeFamilySandbox<BStarTree<BStarTreeAscTraits<TX>>, BTreeFlavor::Star>>();
        sandboxes[static_cast<size_t>(StructureId::BPlusTree)] = std::make_unique<BTreeFamilySandbox<BPlusTree<BPlusTreeAscTraits<TX>>, BTreeFlavor::Plus>>();

        sandboxes[static_cast<size_t>(StructureId::HashTable)]       = std::make_unique<HashTableSandbox>();
        sandboxes[static_cast<size_t>(StructureId::DirectedGraph)]   = std::make_unique<GraphSandbox<DirectedGraph<std::string, double>, true>>();
        sandboxes[static_cast<size_t>(StructureId::UndirectedGraph)] = std::make_unique<GraphSandbox<UndirectedGraph<std::string, double>, false>>();
    }

    IStructureSandbox& currentSandbox() {
        StructureId sid = currentStructureId();
        return *sandboxes[static_cast<size_t>(sid)];
    }

    const IStructureSandbox& currentSandbox() const {
        StructureId sid = currentStructureId();
        return *sandboxes[static_cast<size_t>(sid)];
    }

    StructureId currentStructureId() const {
        if (visible_rows.empty()) return StructureId::Vector;
        TX idx = std::clamp<TX>(cat_cursor, 0, static_cast<TX>(visible_rows.size()) - 1);
        return visible_rows[static_cast<size_t>(idx)].id;
    }

    TX currentViewIdx() const {
        size_t sidx = static_cast<size_t>(currentStructureId());
        TX v = active_view[sidx];
        TX max_v = static_cast<TX>(currentSandbox().views().size()) - 1;
        return std::clamp<TX>(v, 0, std::max<TX>(0, max_v));
    }

    void setCurrentViewIdx(TX idx) {
        size_t sidx = static_cast<size_t>(currentStructureId());
        TX max_v = static_cast<TX>(currentSandbox().views().size()) - 1;
        active_view[sidx] = std::clamp<TX>(idx, 0, std::max<TX>(0, max_v));
        resetCanvasScroll();
    }

    void cycleCurrentView(TX delta = 1) {
        TX cnt = static_cast<TX>(currentSandbox().views().size());
        if (cnt <= 1) return;
        TX cur = currentViewIdx();
        TX next = (cur + delta % cnt + cnt) % cnt;
        setCurrentViewIdx(next);
    }

    void rebuildCatalog(bool reset_to_vector = false) {
        StructureId prev_id = reset_to_vector ? StructureId::Vector : currentStructureId();
        if (catalog_mode == CatalogMode::List) {
            visible_rows = buildListCatalog();
            tree_node_indices.clear();
        } else {
            visible_rows = buildInheritanceCatalog(tree_expanded, tree_node_indices);
        }

        TX found = -1;
        for (size_t i = 0; i < visible_rows.size(); ++i) {
            if (!visible_rows[i].is_header && visible_rows[i].id == prev_id) {
                found = static_cast<TX>(i);
                break;
            }
        }
        if (found >= 0) {
            cat_cursor = found;
        } else {
            cat_cursor = 0;
            while (cat_cursor < static_cast<TX>(visible_rows.size()) &&
                   visible_rows[static_cast<size_t>(cat_cursor)].is_header) {
                ++cat_cursor;
            }
        }
        clampCatalogScroll();
    }

    void moveCatalogCursor(TX delta) {
        if (visible_rows.empty()) return;
        TX pos = cat_cursor;
        TX step = (delta >= 0) ? 1 : -1;
        TX remaining = std::abs(delta);
        while (remaining > 0) {
            TX cand = pos + step;
            while (cand >= 0 && cand < static_cast<TX>(visible_rows.size()) &&
                   visible_rows[static_cast<size_t>(cand)].is_header) {
                cand += step;
            }
            if (cand < 0 || cand >= static_cast<TX>(visible_rows.size())) break;
            pos = cand;
            --remaining;
        }
        if (pos != cat_cursor) {
            cat_cursor = pos;
            resetCanvasScroll();
            insp_scroll_y = 0;
            clampCatalogScroll();
        }
    }

    bool toggleTreeNodeExpand(bool expand_only, bool collapse_only) {
        if (catalog_mode != CatalogMode::InheritanceTree) return false;
        if (cat_cursor < 0 || static_cast<size_t>(cat_cursor) >= tree_node_indices.size()) return false;
        size_t def_idx = tree_node_indices[static_cast<size_t>(cat_cursor)];
        const auto& defs = inheritanceDefinitions();
        if (def_idx >= defs.size() || defs[def_idx].children.empty()) return false;
        bool cur = tree_expanded[def_idx];
        bool next = expand_only ? true : (collapse_only ? false : !cur);
        if (next == cur) return false;
        tree_expanded[def_idx] = next;
        rebuildCatalog(false);
        return true;
    }

    void updateLayout() {
        struct winsize ws{};
        if (ioctl(STDOUT_FILENO, TIOCGWINSZ, &ws) == 0 && ws.ws_col > 0 && ws.ws_row > 0) {
            total_width = static_cast<TX>(ws.ws_col);
            total_height = static_cast<TX>(ws.ws_row);
        }
        total_width = std::max<TX>(80, total_width);
        total_height = std::max<TX>(24, total_height);

        cat_w = std::clamp<TX>((total_width * 27) / 100, 26, 36);
        right_x = cat_w;
        right_w = std::max<TX>(50, total_width - cat_w);

        TX body_h = total_height - 1;
        canvas_h = std::clamp<TX>((body_h * 58) / 100, 12, body_h - 10);
        bottom_y = 1 + canvas_h;
        bottom_h = std::max<TX>(10, total_height - bottom_y);

        insp_w = std::clamp<TX>((right_w * 46) / 100, 24, right_w - 28);
        cons_x = right_x + insp_w;
        cons_w = std::max<TX>(26, right_w - insp_w);

        clampCatalogScroll();
        clampCanvasScroll();
    }

    TX catViewRows() const { return std::max<TX>(1, (total_height - 1) - 3); }
    TX canvasViewW() const { return std::max<TX>(10, right_w - 4); }
    TX canvasViewH() const { return std::max<TX>(4, canvas_h - 5); }
    TX inspViewH()   const { return std::max<TX>(3, bottom_h - 3); }

    void resetCanvasScroll() { canvas_scroll_x = 0; canvas_scroll_y = 0; }

    void clampCatalogScroll() {
        TX vr = catViewRows();
        TX total = static_cast<TX>(visible_rows.size());
        TX max_s = std::max<TX>(0, total - vr);
        if (cat_cursor < cat_scroll) cat_scroll = cat_cursor;
        if (cat_cursor >= cat_scroll + vr) cat_scroll = cat_cursor - vr + 1;
        // Mostrar encabezado inmediatamente superior si el cursor está justo debajo
        if (cat_scroll > 0 && cat_cursor == cat_scroll &&
            visible_rows[static_cast<size_t>(cat_scroll - 1)].is_header) {
            --cat_scroll;
        }
        cat_scroll = std::clamp<TX>(cat_scroll, 0, max_s);
    }

    void clampCanvasScroll() {
        TX max_sx = std::max<TX>(0, canvas_graph_w - canvasViewW());
        TX max_sy = std::max<TX>(0, canvas_graph_h - canvasViewH());
        canvas_scroll_x = std::clamp<TX>(canvas_scroll_x, 0, max_sx);
        canvas_scroll_y = std::clamp<TX>(canvas_scroll_y, 0, max_sy);
    }

    void clampInspectorScroll() {
        TX max_s = std::max<TX>(0, insp_total_lines - inspViewH());
        insp_scroll_y = std::clamp<TX>(insp_scroll_y, 0, max_s);
    }

    void setInput(const std::string& s = "") {
        input_buffer = s;
        input_cursor = input_buffer.size();
    }

    void insertInputChar(char c) {
        if (input_buffer.size() >= 120) return;
        input_buffer.insert(input_cursor, 1, c);
        ++input_cursor;
    }

    void backspaceInputChar() {
        if (input_cursor > 0 && !input_buffer.empty()) {
            input_buffer.erase(input_cursor - 1, 1);
            --input_cursor;
        }
    }

    void deleteInputChar() {
        if (input_cursor < input_buffer.size()) {
            input_buffer.erase(input_cursor, 1);
        }
    }
};

} // namespace aedav_lab

#endif // __LAB_HELPERS_STATE_H__
