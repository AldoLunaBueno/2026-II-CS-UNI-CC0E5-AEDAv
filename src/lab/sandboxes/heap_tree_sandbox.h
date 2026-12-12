/**
 * @file heap_tree_sandbox.h
 * @ingroup lab
 * @brief Sandboxes interactivos para `MinHeap`, `MaxHeap`, `BinaryTree`, `AVLTree` y `MerkleTree`.
 */

#ifndef __LAB_HEAP_TREE_SANDBOX_H__
#define __LAB_HEAP_TREE_SANDBOX_H__

#include "../sandbox.h"
#include "../../containers/trees/heap.h"
#include "../../containers/trees/binary_tree.h"
#include "../../containers/trees/avl_tree.h"
#include "../../containers/trees/merkle_tree.h"
#include <fstream>
#include <random>
#include <sstream>
#include <string>
#include <vector>

namespace aedav_lab {

// ============================================================================
// HeapSandbox<HeapT> (MinHeap / MaxHeap)
// ============================================================================
template <typename HeapT, bool IsMin>
class HeapSandbox final : public IStructureSandbox {
    using Snap = std::vector<std::pair<TX, Ref>>;

    HeapT m_heap;
    SnapshotHistory<Snap> m_hist;
    std::string m_last_event = "Preset inicial cargado (DemoHeap).";
    std::vector<ViewModeSpec> m_views = {
        {"Árbol (V)",       "Montículo binario vertical"},
        {"Árbol (H)",       "Montículo binario horizontal"},
        {"Arreglo",         "Vector contiguo subyacente"},
        {"Dual (Árb+Arr)",  "Árbol implícito + Arreglo indexado"},
        {"Stream <<",       "operator<< del montículo"}
    };
    std::vector<ActionSpec> m_actions = {
        {"+ push",   "push ",     false, "push <val> [ref]"},
        {"- pop",    "pop",       true,  "Extrae raíz y HeapifyDown"},
        {"top",      "top",       true,  "Consultar extremo sin extraer"},
        {"+1 reb",   "apply +1",  true,  "ApplyFunction(+1) + rebuild()"},
        {"mod 13",   "apply mod 13", true, "ApplyFunction(% 13) + rebuild()"},
        {"preset",   "preset",    true,  "Restaurar demo"},
        {"random",   "random",    true,  "Generar 9 claves"},
        {"clear",    "clear",     true,  "Vaciar heap"}
    };

    Snap takeSnap() const {
        Snap s;
        const auto& v = m_heap.rawVector();
        for (size_t i = 0; i < v.size(); ++i) s.emplace_back(v[i].getValue(), v[i].getRef());
        return s;
    }

    void restoreSnap(const Snap& s) {
        m_heap.clear();
        for (const auto& [val, r] : s) m_heap.push(val, r);
    }

    void loadPreset() {
        m_heap.clear();
        for (const auto& [v, r] : std::vector<std::pair<TX, Ref>>{{50, 5}, {20, 2}, {80, 8}, {10, 1}, {30, 3}, {70, 7}, {15, 4}}) {
            m_heap.push(v, r);
        }
    }

    VisualGraph buildTreeGraph(bool vertical, ColorTheme theme) const {
        auto fmt = [&](const auto& node, HeapRole role) -> std::string {
            TX val = node.getValue();
            std::string raw = std::to_string(val);
            if (theme == ColorTheme::Plain) return raw;
            if (theme == ColorTheme::Modular) return modularColorText(raw, val);
            switch (role) {
                case HeapRole::ExtremumRoot: return styled(raw).bright_magenta().bold().underline().str();
                case HeapRole::Leaf:         return styled(raw).bright_yellow().bold().str();
                default:                     return styled(raw).bright_cyan().str();
            }
        };
        if (vertical) return captureVisualGraph(m_heap, VerticalHeapLayout(fmt, 3, false));
        return captureVisualGraph(m_heap, HorizontalHeapLayout(fmt, true));
    }

    VisualGraph buildArrayGraph(ColorTheme theme) const {
        auto fmt = [&](const VectorSlot<TX>& slot, VectorRole role) -> std::string {
            std::string raw = "[" + std::to_string(slot.index) + ":" + (slot.is_spare ? "·" : std::to_string(slot.value)) + "]";
            if (theme == ColorTheme::Plain) return raw;
            if (theme == ColorTheme::Modular) return slot.is_spare ? styled(raw).dim().str() : modularColorText(raw, slot.value);
            if (role == VectorRole::Front) return styled(raw).bright_magenta().bold().str();
            if (role == VectorRole::SpareCapacity) return styled(raw).dim().str();
            return styled(raw).bright_cyan().str();
        };
        return captureVisualGraph(m_heap.rawVector(), VectorLayout(fmt, true, false));
    }

public:
    HeapSandbox() { loadPreset(); }

    StructureId id() const override { return IsMin ? StructureId::MinHeap : StructureId::MaxHeap; }
    std::string name() const override { return IsMin ? "MinHeap" : "MaxHeap"; }
    std::string subtitle() const override {
        return IsMin ? "Montículo mínimo (std::less) sobre Vector interno" : "Montículo máximo (std::greater) sobre Vector interno";
    }
    std::string mixinsSummary() const override { return "Callable · Applicable (rebuild) · Printable · Readable · Drawable"; }

    const std::vector<ViewModeSpec>& views() const override { return m_views; }
    const std::vector<ActionSpec>& actions() const override { return m_actions; }

    std::vector<std::string> renderCanvas(TX view_idx, ColorTheme theme, ConsoleLineStyle style,
                                          TX view_w, TX view_h, TX scroll_x, TX scroll_y,
                                          TX& out_gw, TX& out_gh) const override {
        if (view_idx == 4) {
            std::ostringstream oss;
            oss << m_heap;
            std::vector<std::string> raw = {
                styled("Printable (operator<<):").bright_cyan().bold().str(),
                "  " + oss.str(),
                "",
                styled(std::string("Comparador: ") + (IsMin ? "std::less<TX>" : "std::greater<TX>") +
                       " | size=" + std::to_string(m_heap.size())).dim().str()
            };
            return clipLinesToViewport(raw, view_w, view_h, scroll_x, scroll_y, out_gw, out_gh);
        }
        if (view_idx == 2) {
            return renderGraphToViewport(buildArrayGraph(theme), style, view_w, view_h, scroll_x, scroll_y, out_gw, out_gh);
        }
        if (view_idx == 3) {
            VisualGraph tg = buildTreeGraph(true, theme);
            VisualGraph ag = buildArrayGraph(theme);
            TX dummy_w = 0, dummy_h = 0;
            TX th = std::max<TX>(1, tg.height);
            auto tree_lines = renderGraphToViewport(tg, style, std::max(view_w, tg.width), th, 0, 0, dummy_w, dummy_h);
            auto arr_lines  = renderGraphToViewport(ag, style, std::max(view_w, ag.width), 1, 0, 0, dummy_w, dummy_h);
            std::vector<std::string> combined = tree_lines;
            combined.emplace_back("");
            combined.push_back(styled("Arreglo implícito (padre=(i-1)/2, hijos=2i+1, 2i+2):").dim().str());
            combined.insert(combined.end(), arr_lines.begin(), arr_lines.end());
            return clipLinesToViewport(combined, view_w, view_h, scroll_x, scroll_y, out_gw, out_gh);
        }
        return renderGraphToViewport(buildTreeGraph(view_idx == 0, theme), style, view_w, view_h, scroll_x, scroll_y, out_gw, out_gh);
    }

    std::vector<std::string> inspectorLines() const override {
        std::ostringstream oss;
        oss << m_heap;
        std::string top_str = m_heap.empty() ? "∅" : std::to_string(m_heap.top().getValue());
        return {
            styled("size: ").dim().str() + std::to_string(m_heap.size()) +
                styled("  top(): ").dim().str() + styled(top_str).bright_magenta().bold().str() +
                styled("  orden: ").dim().str() + (IsMin ? "Min (std::less)" : "Max (std::greater)"),
            styled("Buffer : ").bright_cyan().str() + oss.str(),
            styled("Evento : ").dim().str() + m_last_event
        };
    }

    bool executeCommand(const std::string& raw_cmd, std::string& out_banner, bool*) override {
        auto tok = tokenizeCommand(raw_cmd);
        if (tok.empty()) return true;
        std::string op = toLowerCopy(tok[0]);

        if (op == "push" && tok.size() >= 2) {
            TX v = 0, r = 0;
            if (!parseTX(tok[1], v)) { out_banner = "⚠ Uso: push <entero> [ref]"; return false; }
            if (tok.size() >= 3) parseTX(tok[2], r);
            m_hist.push(takeSnap());
            m_heap.push(v, r);
            m_last_event = "push(" + std::to_string(v) + ") + HeapifyUp";
            out_banner = "✔ " + m_last_event;
            return true;
        }
        if (op == "pop") {
            if (m_heap.empty()) { out_banner = "⚠ Heap vacío."; return false; }
            m_hist.push(takeSnap());
            auto node = m_heap.pop();
            m_last_event = "pop() -> " + std::to_string(node.getValue()) + " + HeapifyDown";
            out_banner = "✔ " + m_last_event;
            return true;
        }
        if (op == "top") {
            if (m_heap.empty()) { out_banner = "⚠ Heap vacío."; return false; }
            m_last_event = "top() = " + std::to_string(m_heap.top().getValue());
            out_banner = "✔ " + m_last_event;
            return true;
        }
        if (op == "apply" && tok.size() >= 2) {
            std::string fn = toLowerCopy(tok[1]);
            m_hist.push(takeSnap());
            if (fn == "+1") {
                m_heap.ApplyFunction([](auto& n) { n.value() += 1; });
            } else if (fn == "mod") {
                TX m = 13;
                if (tok.size() >= 3 && (!parseTX(tok[2], m) || m == 0)) {
                    out_banner = "⚠ Divisor inválido."; return false;
                }
                m_heap.ApplyFunction([](auto& n, TX div) { n.value() %= div; }, m);
            } else if (fn.size() >= 2 && fn[0] == '+') {
                TX dx = 0;
                if (!parseTX(fn.substr(1), dx)) { out_banner = "⚠ Uso: apply +1 | mod <m>"; return false; }
                m_heap.ApplyFunction([](auto& n, TX k) { n.value() += k; }, dx);
            } else {
                out_banner = "⚠ Uso: apply +1 | mod <m>";
                return false;
            }
            m_last_event = "ApplyFunction(" + fn + ") -> rebuild() ejecutado";
            out_banner = "✔ " + m_last_event;
            return true;
        }
        if (op == "preset") {
            m_hist.push(takeSnap());
            loadPreset();
            m_last_event = "Preset restaurado.";
            out_banner = "✔ " + m_last_event;
            return true;
        }
        if (op == "random") {
            m_hist.push(takeSnap());
            m_heap.clear();
            std::mt19937 rng(std::random_device{}());
            std::uniform_int_distribution<TX> dist(5, 95);
            for (int i = 0; i < 9; ++i) m_heap.push(dist(rng), i);
            m_last_event = "9 claves aleatorias insertadas.";
            out_banner = "✔ " + m_last_event;
            return true;
        }
        if (op == "clear") {
            m_hist.push(takeSnap());
            m_heap.clear();
            m_last_event = "Heap vaciado.";
            out_banner = "✔ " + m_last_event;
            return true;
        }
        if (op == "save") {
            auto p = ensureLabDataDir() / (IsMin ? "min_heap.txt" : "max_heap.txt");
            std::ofstream ofs(p, std::ios::trunc);
            ofs << m_heap << "\n";
            m_last_event = "Guardado en " + p.string();
            out_banner = "✔ " + m_last_event;
            return true;
        }
        if (op == "load") {
            auto p = ensureLabDataDir() / (IsMin ? "min_heap.txt" : "max_heap.txt");
            std::ifstream ifs(p);
            if (!ifs) { out_banner = "⚠ No existe " + p.string(); return false; }
            m_hist.push(takeSnap());
            ifs >> m_heap;
            m_last_event = "Cargado desde " + p.string();
            out_banner = "✔ " + m_last_event;
            return true;
        }

        out_banner = "⚠ Comando no reconocido. Prueba: push, pop, top, apply +1|mod, preset, random, clear, save, load";
        return false;
    }

    bool undo(std::string& out_banner) override {
        Snap prev;
        if (!m_hist.popUndo(takeSnap(), prev)) { out_banner = "Nada que deshacer."; return false; }
        restoreSnap(prev);
        m_last_event = "Undo aplicado.";
        out_banner = "↩ Deshacer en " + name();
        return true;
    }
    bool redo(std::string& out_banner) override {
        Snap next;
        if (!m_hist.popRedo(takeSnap(), next)) { out_banner = "Nada que rehacer."; return false; }
        restoreSnap(next);
        m_last_event = "Redo aplicado.";
        out_banner = "↪ Rehacer en " + name();
        return true;
    }
    bool canUndo() const override { return m_hist.canUndo(); }
    bool canRedo() const override { return m_hist.canRedo(); }
};

// ============================================================================
// BinaryTreeSandbox<TreeT> (BinaryTree / AVLTree)
// ============================================================================
template <typename TreeT, bool IsAVL>
class BinaryTreeSandbox final : public IStructureSandbox {
    using Snap = std::vector<std::pair<TX, Ref>>;

    TreeT m_tree;
    SnapshotHistory<Snap> m_hist;
    std::string m_last_event = "Preset inicial cargado.";
    std::string m_euler_highlight = "InOrder Asc";
    std::vector<ViewModeSpec> m_views = {
        {"Vertical",       "Contornos verticales + roles semánticos"},
        {"Horizontal ►",   "Horizontal dirigido (izquierda→derecha)"},
        {"Horizontal ─",   "Horizontal no dirigido"},
        {"14 Euler Tours", "7 órdenes × 2 direcciones en O(1)"},
        {"Stream <<",      "operator<< (InOrder) y reversed()"}
    };
    std::vector<ActionSpec> m_actions = {
        {"+ insert", "insert ",   false, "insert <clave> [ref]"},
        {"- remove", "remove ",   false, "remove <clave>"},
        {"? find",   "find ",     false, "find <clave>"},
        {"euler",    "euler ",    false, "euler <pre|in|post|prein|prepost|inpost|all> [asc|desc]"},
        {"+1 all",   "apply +1",  true,  "ApplyFunction(+1)"},
        {"preset",   "preset",    true,  "Restaurar demo"},
        {"random",   "random",    true,  "Generar 11 claves"},
        {"clear",    "clear",     true,  "Vaciar árbol"}
    };

    Snap takeSnap() const {
        Snap s;
        // Guardar en PreOrder para restaurar topología exacta en BST
        for (const auto& n : m_tree.template traverse<Order::PreOrder, Direction::Asc>()) {
            s.emplace_back(n.getValue(), n.getRef());
        }
        return s;
    }

    void restoreSnap(const Snap& s) {
        m_tree.clear();
        for (const auto& [v, r] : s) m_tree.insert(v, r);
    }

    void loadPreset() {
        m_tree.clear();
        for (const auto& [v, r] : std::vector<std::pair<TX, Ref>>{
                 {50, 5}, {20, 2}, {80, 8}, {10, 1}, {30, 3}, {70, 7}, {90, 9},
                 {25, 12}, {35, 13}, {55, 10}, {85, 18}}) {
            m_tree.insert(v, r);
        }
    }

    template <Order Ord, Direction Dir>
    std::string formatTour() const {
        std::ostringstream oss;
        oss << m_tree.template traverse<Ord, Dir>();
        return oss.str();
    }

    std::vector<std::string> all14EulerLines() const {
        auto row = [&](const std::string& label, const std::string& asc, const std::string& desc) {
            return std::vector<std::string>{
                styled(label).bright_cyan().bold().str(),
                "  Asc : " + asc,
                "  Desc: " + desc
            };
        };
        std::vector<std::string> out;
        auto push3 = [&](std::vector<std::string> v) {
            out.insert(out.end(), v.begin(), v.end());
        };
        push3(row("1. PreOrder (Pre):",
                  formatTour<Order::PreOrder, Direction::Asc>(),
                  formatTour<Order::PreOrder, Direction::Desc>()));
        push3(row("2. InOrder (In):",
                  formatTour<Order::InOrder, Direction::Asc>(),
                  formatTour<Order::InOrder, Direction::Desc>()));
        push3(row("3. PostOrder (Post):",
                  formatTour<Order::PostOrder, Direction::Asc>(),
                  formatTour<Order::PostOrder, Direction::Desc>()));
        push3(row("4. PreInOrder (Pre+In):",
                  formatTour<Order::PreInOrder, Direction::Asc>(),
                  formatTour<Order::PreInOrder, Direction::Desc>()));
        push3(row("5. PrePostOrder (Pre+Post):",
                  formatTour<Order::PrePostOrder, Direction::Asc>(),
                  formatTour<Order::PrePostOrder, Direction::Desc>()));
        push3(row("6. InPostOrder (In+Post):",
                  formatTour<Order::InPostOrder, Direction::Asc>(),
                  formatTour<Order::InPostOrder, Direction::Desc>()));
        push3(row("7. PreInPostOrder (Contorno completo):",
                  formatTour<Order::PreInPostOrder, Direction::Asc>(),
                  formatTour<Order::PreInPostOrder, Direction::Desc>()));
        return out;
    }

public:
    BinaryTreeSandbox() { loadPreset(); }

    StructureId id() const override { return IsAVL ? StructureId::AVLTree : StructureId::BinaryTree; }
    std::string name() const override { return IsAVL ? "AVLTree<TX>" : "BinaryTree<TX>"; }
    std::string subtitle() const override {
        return IsAVL
            ? "Árbol binario autobalanceado (|bf| ≤ 1, rotate_up unificado + 14 Euler)"
            : "Árbol binario de búsqueda con máquina de estados de Euler (7 órdenes × 2 dir)";
    }
    std::string mixinsSummary() const override { return "Callable · Applicable · Searchable · Reversible · Printable · Readable · Drawable"; }

    const std::vector<ViewModeSpec>& views() const override { return m_views; }
    const std::vector<ActionSpec>& actions() const override { return m_actions; }

    std::vector<std::string> renderCanvas(TX view_idx, ColorTheme theme, ConsoleLineStyle style,
                                          TX view_w, TX view_h, TX scroll_x, TX scroll_y,
                                          TX& out_gw, TX& out_gh) const override {
        if (view_idx == 3) {
            auto lines = all14EulerLines();
            return clipLinesToViewport(lines, view_w, view_h, scroll_x, scroll_y, out_gw, out_gh);
        }
        if (view_idx == 4) {
            std::ostringstream fwd, rev;
            fwd << m_tree;
            rev << m_tree.reversed();
            std::vector<std::string> raw = {
                styled("Printable (InOrder Asc):").bright_cyan().bold().str(),
                "  " + fwd.str(),
                "",
                styled("Reversible (InOrder Desc):").bright_magenta().bold().str(),
                "  " + rev.str(),
                "",
                styled("Altura: " + std::to_string(m_tree.height())).dim().str()
            };
            return clipLinesToViewport(raw, view_w, view_h, scroll_x, scroll_y, out_gw, out_gh);
        }

        auto fmt = [&](const auto& node, TreeRole role) -> std::string {
            TX val = node.getValue();
            std::string raw = std::to_string(val);
            if (theme == ColorTheme::Plain) return raw;
            if (theme == ColorTheme::Modular) return modularColorText(raw, val);
            switch (role) {
                case TreeRole::Root:  return styled(raw).bright_magenta().bold().underline().str();
                case TreeRole::Leaf:  return styled(raw).bright_yellow().bold().str();
                case TreeRole::Left:  return styled(raw).bright_cyan().str();
                case TreeRole::Right: return styled(raw).bright_green().str();
            }
            return raw;
        };

        VisualGraph g = (view_idx == 0)
            ? captureVisualGraph(m_tree, VerticalTreeLayout(fmt, 3, false))
            : captureVisualGraph(m_tree, HorizontalTreeLayout(fmt, view_idx == 1));
        return renderGraphToViewport(g, style, view_w, view_h, scroll_x, scroll_y, out_gw, out_gh);
    }

    std::vector<std::string> inspectorLines() const override {
        std::ostringstream in_s, pre_s;
        in_s << m_tree;
        pre_s << m_tree.template traverse<Order::PreOrder, Direction::Asc>();
        size_t n = 0;
        for (const auto& _ : m_tree) { (void)_; ++n; }
        return {
            styled("Nodos: ").dim().str() + std::to_string(n) +
                styled("  Altura: ").dim().str() + std::to_string(m_tree.height()) +
                (IsAVL ? styled("  Invariante: |bf| ≤ 1").bright_green().str() : ""),
            styled("InOrder : ").bright_cyan().str() + in_s.str(),
            styled("PreOrder: ").bright_yellow().str() + pre_s.str(),
            styled("Último  : ").dim().str() + m_last_event
        };
    }

    bool executeCommand(const std::string& raw_cmd, std::string& out_banner, bool*) override {
        auto tok = tokenizeCommand(raw_cmd);
        if (tok.empty()) return true;
        std::string op = toLowerCopy(tok[0]);

        if (op == "insert" && tok.size() >= 2) {
            TX v = 0, r = 0;
            if (!parseTX(tok[1], v)) { out_banner = "⚠ Uso: insert <entero> [ref]"; return false; }
            if (tok.size() >= 3) parseTX(tok[2], r);
            m_hist.push(takeSnap());
            m_tree.insert(v, r);
            m_last_event = "insert(" + std::to_string(v) + ")" + (IsAVL ? " + rebalance AVL" : "");
            out_banner = "✔ " + m_last_event;
            return true;
        }
        if (op == "remove" && tok.size() >= 2) {
            TX v = 0;
            if (!parseTX(tok[1], v)) { out_banner = "⚠ Uso: remove <entero>"; return false; }
            try {
                auto& node = m_tree.FirstThat([](const auto& n, TX target) { return n.getValue() == target; }, v);
                m_hist.push(takeSnap());
                m_tree.remove(&node);
                m_last_event = "remove(" + std::to_string(v) + ")" + (IsAVL ? " + rebalance AVL" : "");
                out_banner = "✔ " + m_last_event;
                return true;
            } catch (...) {
                out_banner = "⚠ Valor " + std::to_string(v) + " no encontrado.";
                return false;
            }
        }
        if (op == "find" && tok.size() >= 2) {
            TX v = 0;
            if (!parseTX(tok[1], v)) { out_banner = "⚠ Uso: find <entero>"; return false; }
            bool ok = (m_tree.find(v) != nullptr);
            m_last_event = "find(" + std::to_string(v) + ") -> " + (ok ? "ENCONTRADO" : "NO EXISTE");
            out_banner = (ok ? "✔ " : "⚠ ") + m_last_event;
            return ok;
        }
        if (op == "euler") {
            std::string ord = (tok.size() >= 2) ? toLowerCopy(tok[1]) : "in";
            std::string dir = (tok.size() >= 3) ? toLowerCopy(tok[2]) : "asc";
            bool asc = (dir != "desc");
            std::string res;
            if (ord == "pre")           res = asc ? formatTour<Order::PreOrder, Direction::Asc>() : formatTour<Order::PreOrder, Direction::Desc>();
            else if (ord == "in")       res = asc ? formatTour<Order::InOrder, Direction::Asc>() : formatTour<Order::InOrder, Direction::Desc>();
            else if (ord == "post")     res = asc ? formatTour<Order::PostOrder, Direction::Asc>() : formatTour<Order::PostOrder, Direction::Desc>();
            else if (ord == "prein")    res = asc ? formatTour<Order::PreInOrder, Direction::Asc>() : formatTour<Order::PreInOrder, Direction::Desc>();
            else if (ord == "prepost")  res = asc ? formatTour<Order::PrePostOrder, Direction::Asc>() : formatTour<Order::PrePostOrder, Direction::Desc>();
            else if (ord == "inpost")   res = asc ? formatTour<Order::InPostOrder, Direction::Asc>() : formatTour<Order::InPostOrder, Direction::Desc>();
            else                        res = asc ? formatTour<Order::PreInPostOrder, Direction::Asc>() : formatTour<Order::PreInPostOrder, Direction::Desc>();
            m_last_event = "Euler(" + ord + ", " + (asc ? "Asc" : "Desc") + ") = " + res;
            out_banner = "✔ " + m_last_event;
            return true;
        }
        if (op == "apply" && tok.size() >= 2) {
            std::string fn = toLowerCopy(tok[1]);
            m_hist.push(takeSnap());
            if (fn == "+1") m_tree.ApplyFunction([](auto& n) { n.value() += 1; });
            else if (fn.size() >= 2 && fn[0] == '+') {
                TX dx = 0;
                if (!parseTX(fn.substr(1), dx)) { out_banner = "⚠ Uso: apply +1 | +<k>"; return false; }
                m_tree.ApplyFunction([](auto& n, TX k) { n.value() += k; }, dx);
            } else { out_banner = "⚠ Uso: apply +1 | +<k>"; return false; }
            m_last_event = "ApplyFunction(" + fn + ")";
            out_banner = "✔ " + m_last_event;
            return true;
        }
        if (op == "preset") {
            m_hist.push(takeSnap());
            loadPreset();
            m_last_event = "Preset restaurado.";
            out_banner = "✔ " + m_last_event;
            return true;
        }
        if (op == "random") {
            m_hist.push(takeSnap());
            m_tree.clear();
            std::mt19937 rng(std::random_device{}());
            std::uniform_int_distribution<TX> dist(10, 99);
            for (int i = 0; i < 11; ++i) m_tree.insert(dist(rng), i);
            m_last_event = "11 claves aleatorias insertadas.";
            out_banner = "✔ " + m_last_event;
            return true;
        }
        if (op == "clear") {
            m_hist.push(takeSnap());
            m_tree.clear();
            m_last_event = "Árbol vaciado.";
            out_banner = "✔ " + m_last_event;
            return true;
        }
        if (op == "save") {
            auto p = ensureLabDataDir() / (IsAVL ? "avl_tree.txt" : "binary_tree.txt");
            std::ofstream ofs(p, std::ios::trunc);
            ofs << m_tree << "\n";
            m_last_event = "Guardado en " + p.string();
            out_banner = "✔ " + m_last_event;
            return true;
        }
        if (op == "load") {
            auto p = ensureLabDataDir() / (IsAVL ? "avl_tree.txt" : "binary_tree.txt");
            std::ifstream ifs(p);
            if (!ifs) { out_banner = "⚠ No existe " + p.string(); return false; }
            m_hist.push(takeSnap());
            ifs >> m_tree;
            m_last_event = "Cargado desde " + p.string();
            out_banner = "✔ " + m_last_event;
            return true;
        }

        out_banner = "⚠ Comando no reconocido. Prueba: insert, remove, find, euler, apply, preset, random, clear, save, load";
        return false;
    }

    bool undo(std::string& out_banner) override {
        Snap prev;
        if (!m_hist.popUndo(takeSnap(), prev)) { out_banner = "Nada que deshacer."; return false; }
        restoreSnap(prev);
        m_last_event = "Undo aplicado.";
        out_banner = "↩ Deshacer en " + name();
        return true;
    }
    bool redo(std::string& out_banner) override {
        Snap next;
        if (!m_hist.popRedo(takeSnap(), next)) { out_banner = "Nada que rehacer."; return false; }
        restoreSnap(next);
        m_last_event = "Redo aplicado.";
        out_banner = "↪ Rehacer en " + name();
        return true;
    }
    bool canUndo() const override { return m_hist.canUndo(); }
    bool canRedo() const override { return m_hist.canRedo(); }
};

// ============================================================================
// MerkleTreeSandbox
// ============================================================================
class MerkleTreeSandbox final : public IStructureSandbox {
    using Tree = MerkleTree<>;
    using Snap = std::vector<std::pair<std::string, Ref>>;

    Tree m_tree;
    SnapshotHistory<Snap> m_hist;
    size_t m_audit_idx = 2;
    std::string m_audit_summary = "Proof generado para hoja #2";
    std::string m_last_event = "4 transacciones iniciales cargadas (DemoMerkleTree).";
    std::vector<ViewModeSpec> m_views = {
        {"Merkle+Datos",   "Hashes abreviados + hojas de datos"},
        {"Hashes (V)",     "Solo árbol binario de hashes vertical"},
        {"Hashes (H)",     "Solo árbol binario de hashes horizontal"},
        {"Auditoría Proof","Ruta criptográfica y verify()"},
        {"Stream <<",      "Serialización de datos crudos"}
    };
    std::vector<ActionSpec> m_actions = {
        {"+ push",   "push ",    false, "push \"<transacción>\""},
        {"update",   "update ",  false, "update <idx> \"<nuevo_dato>\""},
        {"proof",    "proof ",   false, "proof <idx>"},
        {"verify",   "verify ",  false, "verify <idx> \"<dato>\""},
        {"preset",   "preset",   true,  "Restaurar 4 transacciones"},
        {"clear",    "clear",    true,  "Vaciar MerkleTree"}
    };

    Snap takeSnap() const {
        Snap s;
        const auto& rd = m_tree.getRawData();
        for (size_t i = 0; i < rd.size(); ++i) s.emplace_back(rd[i].getValue(), rd[i].getRef());
        return s;
    }

    void restoreSnap(const Snap& s) {
        m_tree.clear();
        for (const auto& [d, r] : s) m_tree.push_back(d, r);
        if (m_tree.size() > 0 && m_audit_idx >= m_tree.size()) m_audit_idx = m_tree.size() - 1;
    }

    void loadPreset() {
        m_tree.clear();
        m_tree.push_back("Tx0: Alice->Bob 50", 0);
        m_tree.push_back("Tx1: Bob->Carl 20", 1);
        m_tree.push_back("Tx2: Carl->Dave 10", 2);
        m_tree.push_back("Tx3: Dave->Eve 5", 3);
        m_audit_idx = 2;
        m_audit_summary = "Proof válido para hoja #2";
    }

public:
    MerkleTreeSandbox() { loadPreset(); }

    StructureId id() const override { return StructureId::MerkleTree; }
    std::string name() const override { return "MerkleTree<>"; }
    std::string subtitle() const override { return "Árbol binario de hashes RFC 6962 (leaf: / node:) con Audit Proofs"; }
    std::string mixinsSummary() const override { return "Callable · Applicable · Searchable · Reversible · Printable · Readable · Drawable"; }

    const std::vector<ViewModeSpec>& views() const override { return m_views; }
    const std::vector<ActionSpec>& actions() const override { return m_actions; }

    std::vector<std::string> renderCanvas(TX view_idx, ColorTheme theme, ConsoleLineStyle style,
                                          TX view_w, TX view_h, TX scroll_x, TX scroll_y,
                                          TX& out_gw, TX& out_gh) const override {
        if (view_idx == 4) {
            std::ostringstream oss;
            oss << m_tree;
            std::vector<std::string> raw = {
                styled("Serialización Merkle (operator<<):").bright_cyan().bold().str(),
                "  " + oss.str(),
                "",
                styled("Root Hash: ").bright_green().str() + m_tree.getRootHash()
            };
            return clipLinesToViewport(raw, view_w, view_h, scroll_x, scroll_y, out_gw, out_gh);
        }

        if (view_idx == 3) {
            std::vector<std::string> raw;
            if (m_tree.empty()) {
                raw.push_back(styled("(MerkleTree vacío)").dim().str());
                return clipLinesToViewport(raw, view_w, view_h, scroll_x, scroll_y, out_gw, out_gh);
            }
            size_t idx = std::min(m_audit_idx, m_tree.size() - 1);
            auto proof = m_tree.getProof(idx);
            std::string tx = m_tree.getData(idx);
            bool ok = Tree::verify(tx, proof, m_tree.getRootHash());
            bool forged = Tree::verify(tx + " [FORGED]", proof, m_tree.getRootHash());

            raw.push_back(styled("Auditoría Criptográfica — Hoja #" + std::to_string(idx)).bright_cyan().bold().str());
            raw.push_back("  Dato original : \"" + tx + "\"");
            raw.push_back("  Hash de hoja  : " + m_tree.getLeafHash(idx));
            raw.push_back("  Merkle Root   : " + m_tree.getRootHash());
            raw.emplace_back("");
            raw.push_back(styled("Camino de Auditoría (O(log N) = " + std::to_string(proof.size()) + " pasos):").bright_yellow().str());
            for (size_t i = 0; i < proof.size(); ++i) {
                std::ostringstream ps;
                ps << "  Nivel " << (i + 1) << ": " << proof[i].getValue();
                raw.push_back(ps.str());
            }
            raw.emplace_back("");
            raw.push_back(std::string("  verify(dato auténtico) : ") + (ok ? styled("✔ VÁLIDA").bright_green().bold().str() : styled("✘ INVÁLIDA").bright_red().str()));
            raw.push_back(std::string("  verify(dato alterado)  : ") + (!forged ? styled("✔ RECHAZADA (Ataque detectado)").bright_green().bold().str() : styled("✘ FALLO").bright_red().str()));
            return clipLinesToViewport(raw, view_w, view_h, scroll_x, scroll_y, out_gw, out_gh);
        }

        if (view_idx == 0) {
            auto fmt = [&](const std::string& text, MerkleRole role) -> std::string {
                std::string short_h = (text.size() > 8) ? text.substr(0, 8) : text;
                if (theme == ColorTheme::Plain) {
                    if (role == MerkleRole::Data) return "[" + text + "]";
                    if (role == MerkleRole::CloneData) return "[" + text + " (copia)]";
                    return short_h;
                }
                if (theme == ColorTheme::Modular) {
                    if (role == MerkleRole::Data || role == MerkleRole::CloneData) return modularColorStr("[" + text + "]");
                    return modularColorStr(short_h);
                }
                switch (role) {
                    case MerkleRole::Root:      return styled(short_h).bright_green().bold().str();
                    case MerkleRole::Leaf:      return styled(short_h).bright_yellow().bold().str();
                    case MerkleRole::CloneLeaf: return styled(short_h).dim().italic().str();
                    case MerkleRole::Internal:  return styled(short_h).dim().str();
                    case MerkleRole::Data:      return styled("[" + text + "]").bright_cyan().str();
                    case MerkleRole::CloneData: return styled("[" + text + " (copia)]").dim().italic().str();
                }
                return text;
            };
            VisualGraph g = captureVisualGraph(m_tree, MerkleTreeLayout(fmt, 3, false));
            return renderGraphToViewport(g, style, view_w, view_h, scroll_x, scroll_y, out_gw, out_gh);
        }

        auto tree_fmt = [&](const auto& node, TreeRole role) -> std::string {
            std::string raw = node.getValue().substr(0, 8);
            if (theme == ColorTheme::Plain) return raw;
            if (theme == ColorTheme::Modular) return modularColorStr(raw);
            switch (role) {
                case TreeRole::Root:  return styled(raw).bright_green().bold().str();
                case TreeRole::Leaf:  return styled(raw).bright_yellow().bold().str();
                default:              return styled(raw).bright_cyan().str();
            }
        };
        VisualGraph g = (view_idx == 1)
            ? captureVisualGraph(m_tree, VerticalTreeLayout(tree_fmt, 3, false))
            : captureVisualGraph(m_tree, HorizontalTreeLayout(tree_fmt, true));
        return renderGraphToViewport(g, style, view_w, view_h, scroll_x, scroll_y, out_gw, out_gh);
    }

    std::vector<std::string> inspectorLines() const override {
        return {
            styled("Hojas: ").dim().str() + std::to_string(m_tree.size()) +
                styled("  Altura: ").dim().str() + std::to_string(m_tree.height()) +
                styled("  Root: ").bright_green().str() + (m_tree.empty() ? "∅" : m_tree.getRootHash()),
            styled("Audit : ").bright_cyan().str() + m_audit_summary,
            styled("Evento: ").dim().str() + m_last_event
        };
    }

    bool executeCommand(const std::string& raw_cmd, std::string& out_banner, bool*) override {
        auto tok = tokenizeCommand(raw_cmd);
        if (tok.empty()) return true;
        std::string op = toLowerCopy(tok[0]);

        if (op == "push" && tok.size() >= 2) {
            m_hist.push(takeSnap());
            m_tree.push_back(tok[1], static_cast<Ref>(m_tree.size()));
            m_last_event = "push(\"" + tok[1] + "\") -> nueva Root " + m_tree.getRootHash().substr(0, 8);
            out_banner = "✔ " + m_last_event;
            return true;
        }
        if (op == "update" && tok.size() >= 3) {
            TX idx = 0;
            if (!parseTX(tok[1], idx) || idx < 0 || static_cast<size_t>(idx) >= m_tree.size()) {
                out_banner = "⚠ Índice fuera de rango."; return false;
            }
            m_hist.push(takeSnap());
            m_tree.update(static_cast<size_t>(idx), tok[2]);
            m_last_event = "update(#" + std::to_string(idx) + ") -> Root " + m_tree.getRootHash().substr(0, 8);
            out_banner = "✔ " + m_last_event;
            return true;
        }
        if (op == "proof" && tok.size() >= 2) {
            TX idx = 0;
            if (!parseTX(tok[1], idx) || idx < 0 || static_cast<size_t>(idx) >= m_tree.size()) {
                out_banner = "⚠ Índice fuera de rango."; return false;
            }
            m_audit_idx = static_cast<size_t>(idx);
            auto proof = m_tree.getProof(m_audit_idx);
            m_audit_summary = "Proof hoja #" + std::to_string(idx) + " (" + std::to_string(proof.size()) + " pasos)";
            m_last_event = m_audit_summary;
            out_banner = "✔ " + m_audit_summary;
            return true;
        }
        if (op == "verify" && tok.size() >= 3) {
            TX idx = 0;
            if (!parseTX(tok[1], idx) || idx < 0 || static_cast<size_t>(idx) >= m_tree.size()) {
                out_banner = "⚠ Índice fuera de rango."; return false;
            }
            m_audit_idx = static_cast<size_t>(idx);
            auto proof = m_tree.getProof(m_audit_idx);
            bool ok = Tree::verify(tok[2], proof, m_tree.getRootHash());
            m_audit_summary = "verify(#" + std::to_string(idx) + ", \"" + tok[2] + "\") -> " + (ok ? "VÁLIDA" : "RECHAZADA");
            m_last_event = m_audit_summary;
            out_banner = (ok ? "✔ " : "⚠ ") + m_audit_summary;
            return ok;
        }
        if (op == "preset") {
            m_hist.push(takeSnap());
            loadPreset();
            m_last_event = "Preset restaurado.";
            out_banner = "✔ " + m_last_event;
            return true;
        }
        if (op == "clear") {
            m_hist.push(takeSnap());
            m_tree.clear();
            m_last_event = "MerkleTree vaciado.";
            out_banner = "✔ " + m_last_event;
            return true;
        }
        if (op == "save") {
            auto p = ensureLabDataDir() / "merkle_tree.txt";
            std::ofstream ofs(p, std::ios::trunc);
            ofs << m_tree << "\n";
            m_last_event = "Guardado en " + p.string();
            out_banner = "✔ " + m_last_event;
            return true;
        }
        if (op == "load") {
            auto p = ensureLabDataDir() / "merkle_tree.txt";
            std::ifstream ifs(p);
            if (!ifs) { out_banner = "⚠ No existe " + p.string(); return false; }
            m_hist.push(takeSnap());
            ifs >> m_tree;
            m_last_event = "Cargado desde " + p.string();
            out_banner = "✔ " + m_last_event;
            return true;
        }

        out_banner = "⚠ Comando no reconocido. Prueba: push \"<tx>\", update <i> \"<tx>\", proof <i>, verify <i> \"<tx>\"";
        return false;
    }

    bool undo(std::string& out_banner) override {
        Snap prev;
        if (!m_hist.popUndo(takeSnap(), prev)) { out_banner = "Nada que deshacer."; return false; }
        restoreSnap(prev);
        m_last_event = "Undo aplicado.";
        out_banner = "↩ Deshacer en MerkleTree.";
        return true;
    }
    bool redo(std::string& out_banner) override {
        Snap next;
        if (!m_hist.popRedo(takeSnap(), next)) { out_banner = "Nada que rehacer."; return false; }
        restoreSnap(next);
        m_last_event = "Redo aplicado.";
        out_banner = "↪ Rehacer en MerkleTree.";
        return true;
    }
    bool canUndo() const override { return m_hist.canUndo(); }
    bool canRedo() const override { return m_hist.canRedo(); }
};

} // namespace aedav_lab

#endif // __LAB_HEAP_TREE_SANDBOX_H__
