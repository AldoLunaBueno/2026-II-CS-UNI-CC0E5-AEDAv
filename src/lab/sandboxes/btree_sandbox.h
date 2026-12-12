/**
 * @file btree_sandbox.h
 * @ingroup lab
 * @brief Sandboxes interactivos para la familia multicamino (`BTree`, `BStarTree`, `BPlusTree`).
 */

#ifndef __LAB_BTREE_SANDBOX_H__
#define __LAB_BTREE_SANDBOX_H__

#include "../sandbox.h"
#include "../../containers/trees/b_tree.h"
#include "../../containers/trees/b_star_tree.h"
#include "../../containers/trees/b_plus_tree.h"
#include <fstream>
#include <memory>
#include <random>
#include <sstream>
#include <string>
#include <vector>

namespace aedav_lab {

enum class BTreeFlavor { Classic, Star, Plus };

template <typename TreeT, BTreeFlavor Flavor>
class BTreeFamilySandbox final : public IStructureSandbox {
    struct Snap {
        TX order = 3;
        std::vector<std::pair<TX, Ref>> items;
    };

    std::unique_ptr<TreeT> m_tree;
    SnapshotHistory<Snap> m_hist;
    std::string m_last_event = "Preset inicial cargado (18 claves, orden 3).";
    std::string m_range_summary;
    std::vector<ViewModeSpec> m_views = {
        {"Vertical",          "Páginas con ranuras vacías ·"},
        {"Horizontal",        "Jerárquico lateral (ideal árboles anchos)"},
        {"Compacto (sin ·)",  "Vertical ocultando ranuras vacías"},
        {"Stream <<",         "operator<<, reversed() y rango"}
    };
    std::vector<ActionSpec> m_actions;

    Snap takeSnap() const {
        Snap s;
        s.order = m_tree->getOrder();
        for (const auto& e : *m_tree) s.items.emplace_back(e.getValue(), e.getRef());
        return s;
    }

    void restoreSnap(const Snap& s) {
        m_tree = std::make_unique<TreeT>(s.order);
        for (const auto& [k, r] : s.items) m_tree->insert(k, r);
    }

    void loadPreset(TX order = 3) {
        m_tree = std::make_unique<TreeT>(order);
        const TX keys[] = {10, 20, 5, 6, 12, 30, 7, 17, 3, 25, 40, 15, 22, 35, 50, 8, 18, 28};
        for (TX k : keys) m_tree->insert(k, k * 10);
        m_range_summary.clear();
    }

    auto makePainter(ColorTheme theme, bool show_empty) const {
        return [theme, show_empty](const auto& page, BTreeRole role) -> std::string {
            auto paint_bracket = [&](const char* s) -> std::string {
                if (theme == ColorTheme::Plain) return s;
                if (theme == ColorTheme::Modular) return styled(s).bright_white().bold().str();
                switch (role) {
                    case BTreeRole::Root:
                    case BTreeRole::RootLeaf:      return styled(s).bright_magenta().bold().str();
                    case BTreeRole::IndexInternal: return styled(s).cyan().str();
                    case BTreeRole::Internal:      return styled(s).bright_cyan().bold().str();
                    case BTreeRole::Leaf:          return styled(s).bright_green().bold().str();
                }
                return std::string(s);
            };
            auto paint_key = [&](const auto& k) -> std::string {
                std::string ks = std::to_string(k);
                if (theme == ColorTheme::Plain) return ks;
                if (theme == ColorTheme::Modular) return modularColorText(ks, k);
                switch (role) {
                    case BTreeRole::Root:
                    case BTreeRole::RootLeaf:      return styled(ks).bright_magenta().bold().str();
                    case BTreeRole::IndexInternal: return styled(ks).bright_yellow().str();
                    case BTreeRole::Internal:      return styled(ks).bright_cyan().bold().str();
                    case BTreeRole::Leaf:          return styled(ks).bright_green().bold().str();
                }
                return ks;
            };

            std::string out = paint_bracket("[");
            TX slots = show_empty ? std::max(page.m_maxKeys, page.m_keyCount) : page.m_keyCount;
            for (TX i = 0; i < slots; ++i) {
                if (i > 0) out += (theme == ColorTheme::Plain ? "|" : styled("│").dim().str());
                if (i < page.m_keyCount) out += paint_key(page.m_keys[i].getValue());
                else out += (theme == ColorTheme::Plain ? "·" : styled("·").dim().str());
            }
            out += paint_bracket("]");
            return out;
        };
    }

public:
    BTreeFamilySandbox() {
        m_actions = {
            {"+ insert", "insert ", false, "insert <clave> [ref]"},
            {"- remove", "remove ", false, "remove <clave>"},
            {"? search", "search ", false, "search <clave>"},
            {"order M",  "order ",  false, "order <M>=2..8"},
        };
        if constexpr (Flavor == BTreeFlavor::Plus) {
            m_actions.push_back({"range", "range ", false, "range <lo> <hi> (lower_bound)"});
        }
        m_actions.push_back({"+1 all", "apply +1", true, "ApplyFunction(+1) + rebuild()"});
        m_actions.push_back({"preset", "preset",   true, "Restaurar 18 claves"});
        m_actions.push_back({"random", "random",   true, "Generar 15 claves"});
        m_actions.push_back({"clear",  "clear",    true, "Vaciar árbol"});
        loadPreset(3);
    }

    StructureId id() const override {
        if constexpr (Flavor == BTreeFlavor::Classic) return StructureId::BTree;
        if constexpr (Flavor == BTreeFlavor::Star)    return StructureId::BStarTree;
        return StructureId::BPlusTree;
    }

    std::string name() const override {
        if constexpr (Flavor == BTreeFlavor::Classic) return "BTree<TX>";
        if constexpr (Flavor == BTreeFlavor::Star)    return "BStarTree<TX>";
        return "BPlusTree<TX>";
    }

    std::string subtitle() const override {
        if constexpr (Flavor == BTreeFlavor::Classic) return "Árbol B clásico multicamino (mínimo 1/2, split 1→2, merge 2→1)";
        if constexpr (Flavor == BTreeFlavor::Star)    return "Árbol B* de Knuth (raíz 2M+1, mínimo 2/3, split 2→3, merge 3→2)";
        return "Árbol B+ (índices guía internos + datos en hojas ◄─► + lower_bound)";
    }

    std::string mixinsSummary() const override { return "Callable · Applicable · Searchable · Reversible · Printable · Readable · Drawable"; }

    const std::vector<ViewModeSpec>& views() const override { return m_views; }
    const std::vector<ActionSpec>& actions() const override { return m_actions; }

    std::vector<std::string> renderCanvas(TX view_idx, ColorTheme theme, ConsoleLineStyle style,
                                          TX view_w, TX view_h, TX scroll_x, TX scroll_y,
                                          TX& out_gw, TX& out_gh) const override {
        if (view_idx == 3) {
            std::ostringstream fwd, rev;
            fwd << *m_tree;
            rev << m_tree->reversed();
            std::vector<std::string> raw = {
                styled("Printable (Ascendente):").bright_cyan().bold().str(),
                "  " + fwd.str(),
                "",
                styled("Reversible (Descendente):").bright_magenta().bold().str(),
                "  " + rev.str()
            };
            if (!m_range_summary.empty()) {
                raw.emplace_back("");
                raw.push_back(styled("Escaneo de Rango: ").bright_green().bold().str() + m_range_summary);
            }
            return clipLinesToViewport(raw, view_w, view_h, scroll_x, scroll_y, out_gw, out_gh);
        }

        const bool show_empty = (view_idx != 2);
        auto painter = makePainter(theme, show_empty);
        VisualGraph g = (view_idx == 1)
            ? captureVisualGraph(*m_tree, HorizontalBTreeLayout(painter))
            : captureVisualGraph(*m_tree, VerticalBTreeLayout(painter));
        return renderGraphToViewport(g, style, view_w, view_h, scroll_x, scroll_y, out_gw, out_gh);
    }

    std::vector<std::string> inspectorLines() const override {
        std::ostringstream oss;
        oss << *m_tree;
        std::vector<std::string> out = {
            styled("Orden M: ").dim().str() + std::to_string(m_tree->getOrder()) +
                styled("  Claves: ").dim().str() + std::to_string(m_tree->size()) +
                styled("  Altura: ").dim().str() + std::to_string(m_tree->height()),
            styled("Claves  : ").bright_cyan().str() + oss.str()
        };
        if (!m_range_summary.empty()) {
            out.push_back(styled("Rango   : ").bright_green().str() + m_range_summary);
        }
        out.push_back(styled("Evento  : ").dim().str() + m_last_event);
        return out;
    }

    bool executeCommand(const std::string& raw_cmd, std::string& out_banner, bool*) override {
        auto tok = tokenizeCommand(raw_cmd);
        if (tok.empty()) return true;
        std::string op = toLowerCopy(tok[0]);

        if (op == "insert" && tok.size() >= 2) {
            TX k = 0, r = 0;
            if (!parseTX(tok[1], k)) { out_banner = "⚠ Uso: insert <entero> [ref]"; return false; }
            r = (tok.size() >= 3 && parseTX(tok[2], r)) ? r : k * 10;
            m_hist.push(takeSnap());
            bool ins = m_tree->insert(k, r);
            m_last_event = ins ? ("insert(" + std::to_string(k) + ")") : ("clave duplicada " + std::to_string(k));
            out_banner = (ins ? "✔ " : "⚠ ") + m_last_event;
            return ins;
        }
        if (op == "remove" && tok.size() >= 2) {
            TX k = 0;
            if (!parseTX(tok[1], k)) { out_banner = "⚠ Uso: remove <entero>"; return false; }
            m_hist.push(takeSnap());
            bool rem = m_tree->remove(k);
            m_last_event = rem ? ("remove(" + std::to_string(k) + ") + rebalance") : ("clave no encontrada " + std::to_string(k));
            out_banner = (rem ? "✔ " : "⚠ ") + m_last_event;
            return rem;
        }
        if (op == "search" && tok.size() >= 2) {
            TX k = 0;
            if (!parseTX(tok[1], k)) { out_banner = "⚠ Uso: search <entero>"; return false; }
            Ref r = m_tree->search(k);
            m_last_event = (r != -1)
                ? ("search(" + std::to_string(k) + ") -> ref=" + std::to_string(r))
                : ("search(" + std::to_string(k) + ") -> NO EXISTE");
            out_banner = (r != -1 ? "✔ " : "⚠ ") + m_last_event;
            return r != -1;
        }
        if (op == "order" && tok.size() >= 2) {
            TX m = 3;
            if (!parseTX(tok[1], m) || m < 2 || m > 12) {
                out_banner = "⚠ Uso: order <M> (entre 2 y 12)";
                return false;
            }
            if constexpr (Flavor == BTreeFlavor::Star) {
                if (m < 3) { out_banner = "⚠ BStarTree requiere orden mínimo M >= 3."; return false; }
            }
            m_hist.push(takeSnap());
            Snap cur = takeSnap();
            cur.order = m;
            restoreSnap(cur);
            m_last_event = "Reconstruido con orden M=" + std::to_string(m_tree->getOrder());
            out_banner = "✔ " + m_last_event;
            return true;
        }
        if constexpr (Flavor == BTreeFlavor::Plus) {
            if (op == "range" && tok.size() >= 3) {
                TX lo = 0, hi = 0;
                if (!parseTX(tok[1], lo) || !parseTX(tok[2], hi)) {
                    out_banner = "⚠ Uso: range <lo> <hi>"; return false;
                }
                if (lo > hi) std::swap(lo, hi);
                std::ostringstream oss;
                oss << "[" << lo << ", " << hi << "] = {";
                bool first = true;
                for (auto it = m_tree->lower_bound(lo); it != m_tree->end() && (*it).getValue() <= hi; ++it) {
                    if (!first) oss << ", ";
                    oss << (*it).getValue();
                    first = false;
                }
                oss << "}";
                m_range_summary = oss.str();
                m_last_event = "lower_bound range " + m_range_summary;
                out_banner = "✔ " + m_last_event;
                return true;
            }
        }
        if (op == "apply" && tok.size() >= 2) {
            std::string fn = toLowerCopy(tok[1]);
            m_hist.push(takeSnap());
            if (fn == "+1") m_tree->ApplyFunction([](auto& n) { n.value() += 1; });
            else if (fn.size() >= 2 && fn[0] == '+') {
                TX dx = 0;
                if (!parseTX(fn.substr(1), dx)) { out_banner = "⚠ Uso: apply +1 | +<k>"; return false; }
                m_tree->ApplyFunction([](auto& n, TX k) { n.value() += k; }, dx);
            } else { out_banner = "⚠ Uso: apply +1 | +<k>"; return false; }
            m_last_event = "ApplyFunction(" + fn + ") + rebuild()";
            out_banner = "✔ " + m_last_event;
            return true;
        }
        if (op == "preset") {
            m_hist.push(takeSnap());
            loadPreset(m_tree->getOrder());
            m_last_event = "Preset restaurado.";
            out_banner = "✔ " + m_last_event;
            return true;
        }
        if (op == "random") {
            m_hist.push(takeSnap());
            TX ord = m_tree->getOrder();
            m_tree = std::make_unique<TreeT>(ord);
            std::mt19937 rng(std::random_device{}());
            std::uniform_int_distribution<TX> dist(1, 99);
            for (int i = 0; i < 15; ++i) {
                TX k = dist(rng);
                m_tree->insert(k, k * 10);
            }
            m_last_event = "Claves aleatorias generadas (orden " + std::to_string(ord) + ").";
            out_banner = "✔ " + m_last_event;
            return true;
        }
        if (op == "clear") {
            m_hist.push(takeSnap());
            m_tree->clear();
            m_range_summary.clear();
            m_last_event = "Árbol vaciado.";
            out_banner = "✔ " + m_last_event;
            return true;
        }
        if (op == "save") {
            std::string fname = (Flavor == BTreeFlavor::Classic) ? "btree.txt"
                              : (Flavor == BTreeFlavor::Star) ? "bstar_tree.txt" : "bplus_tree.txt";
            auto p = ensureLabDataDir() / fname;
            std::ofstream ofs(p, std::ios::trunc);
            ofs << *m_tree << "\n";
            m_last_event = "Guardado en " + p.string();
            out_banner = "✔ " + m_last_event;
            return true;
        }
        if (op == "load") {
            std::string fname = (Flavor == BTreeFlavor::Classic) ? "btree.txt"
                              : (Flavor == BTreeFlavor::Star) ? "bstar_tree.txt" : "bplus_tree.txt";
            auto p = ensureLabDataDir() / fname;
            std::ifstream ifs(p);
            if (!ifs) { out_banner = "⚠ No existe " + p.string(); return false; }
            m_hist.push(takeSnap());
            ifs >> *m_tree;
            m_last_event = "Cargado desde " + p.string();
            out_banner = "✔ " + m_last_event;
            return true;
        }

        out_banner = "⚠ Comando no reconocido. Prueba: insert, remove, search, order, apply, preset, random, clear, save, load";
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

} // namespace aedav_lab

#endif // __LAB_BTREE_SANDBOX_H__
