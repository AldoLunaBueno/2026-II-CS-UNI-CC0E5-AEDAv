/**
 * @file assoc_graph_sandbox.h
 * @ingroup lab
 * @brief Sandboxes interactivos para `HashTable`, `DirectedGraph` y `UndirectedGraph` (incluyendo A* y VTK 3D).
 */

#ifndef __LAB_ASSOC_GRAPH_SANDBOX_H__
#define __LAB_ASSOC_GRAPH_SANDBOX_H__

#include "../sandbox.h"
#include "../../containers/hash_table.h"
#include "../../containers/graphs/graph.h"
#include "../../containers/graphs/astar.h"
#include "../../utilities/vtk_graph_viewer.h"
#include <cstdlib>
#include <fstream>
#include <iomanip>
#include <optional>
#include <sstream>
#include <string>
#include <vector>

namespace aedav_lab {

// ============================================================================
// HashTableSandbox
// ============================================================================
class HashTableSandbox final : public IStructureSandbox {
    using Table = HashTable<HashTableTraits<std::string, TX>>;
    using Snap = std::vector<std::pair<std::string, TX>>;

    Table m_table;
    SnapshotHistory<Snap> m_hist;
    std::string m_last_event = "Preset inicial cargado (DemoHashTable).";
    std::vector<ViewModeSpec> m_views = {
        {"Tabla K↦V",      "Pares alineados [clave] ──► (valor)"},
        {"AVL Interno (V)", "BaseAVLTree interno vertical"},
        {"AVL Interno (H)", "BaseAVLTree interno horizontal"},
        {"Stream <<",       "operator<< y reversed()"}
    };
    std::vector<ActionSpec> m_actions = {
        {"set \"k\" v",   "set ",      false, "set \"<clave>\" <valor>"},
        {"? get",         "get ",      false, "get \"<clave>\""},
        {"? contains",    "contains ", false, "contains \"<clave>\""},
        {"- erase",       "erase ",    false, "erase \"<clave>\""},
        {"preset",        "preset",    true,  "Restaurar entradas demo"},
        {"clear",         "clear",     true,  "Vaciar HashTable"}
    };

    Snap takeSnap() const {
        Snap s;
        for (const auto& n : m_table) s.emplace_back(n.getValue().getKey(), n.getValue().getValue());
        return s;
    }

    void restoreSnap(const Snap& s) {
        m_table.clear();
        for (const auto& [k, v] : s) m_table[k] = v;
    }

    void loadPreset() {
        m_table.clear();
        m_table["alfa"] = 42;
        m_table["beta"] = 7;
        m_table["gamma"] = 18;
        m_table["delta"] = 99;
        m_table["uni-aeda"] = 2026;
    }

public:
    HashTableSandbox() { loadPreset(); }

    StructureId id() const override { return StructureId::HashTable; }
    std::string name() const override { return "HashTable<string, TX>"; }
    std::string subtitle() const override { return "Diccionario asociativo K↦V respaldado por un BaseAVLTree interno"; }
    std::string mixinsSummary() const override { return "Callable · Reversible · Printable · Readable · Drawable"; }

    const std::vector<ViewModeSpec>& views() const override { return m_views; }
    const std::vector<ActionSpec>& actions() const override { return m_actions; }

    std::vector<std::string> renderCanvas(TX view_idx, ColorTheme theme, ConsoleLineStyle style,
                                          TX view_w, TX view_h, TX scroll_x, TX scroll_y,
                                          TX& out_gw, TX& out_gh) const override {
        if (view_idx == 3) {
            std::ostringstream fwd, rev;
            fwd << m_table;
            rev << m_table.reversed();
            std::vector<std::string> raw = {
                styled("Printable (operator<<):").bright_cyan().bold().str(),
                "  " + fwd.str(),
                "",
                styled("Reversible (reversed()):").bright_magenta().bold().str(),
                "  " + rev.str()
            };
            return clipLinesToViewport(raw, view_w, view_h, scroll_x, scroll_y, out_gw, out_gh);
        }

        if (view_idx == 0) {
            auto fmt = [&](const HashTableCell& cell, HashTableRole role) -> std::string {
                std::string raw = (role == HashTableRole::KeySlot)
                    ? ("[" + cell.key_str + "]")
                    : ("(" + cell.val_str + ")");
                if (theme == ColorTheme::Plain) return raw;
                if (theme == ColorTheme::Modular) return modularColorStr(raw);
                return (role == HashTableRole::KeySlot)
                    ? styled(raw).bright_cyan().bold().str()
                    : styled(raw).bright_green().str();
            };
            VisualGraph g = captureVisualGraph(m_table, HashTableLayout(fmt, true));
            return renderGraphToViewport(g, style, view_w, view_h, scroll_x, scroll_y, out_gw, out_gh);
        }

        auto avl_fmt = [&](const auto& node, TreeRole role) -> std::string {
            const auto& kv = node.getValue();
            std::string raw = kv.getKey() + ":" + std::to_string(kv.getValue());
            if (theme == ColorTheme::Plain) return raw;
            if (theme == ColorTheme::Modular) return modularColorStr(raw);
            switch (role) {
                case TreeRole::Root:  return styled(raw).bright_magenta().bold().underline().str();
                case TreeRole::Leaf:  return styled(raw).bright_yellow().bold().str();
                case TreeRole::Left:  return styled(raw).bright_cyan().str();
                case TreeRole::Right: return styled(raw).bright_green().str();
            }
            return raw;
        };
        const auto& avl = m_table.internalTree();
        VisualGraph g = (view_idx == 1)
            ? captureVisualGraph(avl, VerticalTreeLayout(avl_fmt, 3, false))
            : captureVisualGraph(avl, HorizontalTreeLayout(avl_fmt, true));
        return renderGraphToViewport(g, style, view_w, view_h, scroll_x, scroll_y, out_gw, out_gh);
    }

    std::vector<std::string> inspectorLines() const override {
        std::ostringstream oss;
        oss << m_table;
        size_t n = 0;
        for (const auto& _ : m_table) { (void)_; ++n; }
        return {
            styled("Entradas: ").dim().str() + std::to_string(n) +
                styled("  Altura AVL interno: ").dim().str() + std::to_string(m_table.internalTree().height()),
            styled("Tabla   : ").bright_cyan().str() + oss.str(),
            styled("Evento  : ").dim().str() + m_last_event
        };
    }

    bool executeCommand(const std::string& raw_cmd, std::string& out_banner, bool*) override {
        auto tok = tokenizeCommand(raw_cmd);
        if (tok.empty()) return true;
        std::string op = toLowerCopy(tok[0]);

        if (op == "set" && tok.size() >= 3) {
            TX v = 0;
            if (!parseTX(tok[2], v)) { out_banner = "⚠ Uso: set \"<clave>\" <entero>"; return false; }
            m_hist.push(takeSnap());
            m_table[tok[1]] = v;
            m_last_event = "table[\"" + tok[1] + "\"] = " + std::to_string(v);
            out_banner = "✔ " + m_last_event;
            return true;
        }
        if (op == "get" && tok.size() >= 2) {
            const TX* pv = m_table.find(tok[1]);
            m_last_event = pv
                ? ("find(\"" + tok[1] + "\") -> " + std::to_string(*pv))
                : ("find(\"" + tok[1] + "\") -> nullptr");
            out_banner = (pv ? "✔ " : "⚠ ") + m_last_event;
            return pv != nullptr;
        }
        if (op == "contains" && tok.size() >= 2) {
            bool ok = m_table.contains(tok[1]);
            m_last_event = "contains(\"" + tok[1] + "\") -> " + (ok ? "true" : "false");
            out_banner = (ok ? "✔ " : "⚠ ") + m_last_event;
            return ok;
        }
        if (op == "erase" && tok.size() >= 2) {
            m_hist.push(takeSnap());
            bool ok = m_table.erase(tok[1]);
            m_last_event = ok
                ? ("erase(\"" + tok[1] + "\") OK")
                : ("clave \"" + tok[1] + "\" no encontrada");
            out_banner = (ok ? "✔ " : "⚠ ") + m_last_event;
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
            m_table.clear();
            m_last_event = "HashTable vaciada.";
            out_banner = "✔ " + m_last_event;
            return true;
        }
        if (op == "save") {
            auto p = ensureLabDataDir() / "hash_table.txt";
            std::ofstream ofs(p, std::ios::trunc);
            ofs << m_table << "\n";
            m_last_event = "Guardado en " + p.string();
            out_banner = "✔ " + m_last_event;
            return true;
        }
        if (op == "load") {
            auto p = ensureLabDataDir() / "hash_table.txt";
            std::ifstream ifs(p);
            if (!ifs) { out_banner = "⚠ No existe " + p.string(); return false; }
            m_hist.push(takeSnap());
            ifs >> m_table;
            m_last_event = "Cargado desde " + p.string();
            out_banner = "✔ " + m_last_event;
            return true;
        }

        out_banner = "⚠ Comando no reconocido. Prueba: set \"<k>\" <v>, get \"<k>\", contains \"<k>\", erase \"<k>\"";
        return false;
    }

    bool undo(std::string& out_banner) override {
        Snap prev;
        if (!m_hist.popUndo(takeSnap(), prev)) { out_banner = "Nada que deshacer."; return false; }
        restoreSnap(prev);
        m_last_event = "Undo aplicado.";
        out_banner = "↩ Deshacer en HashTable.";
        return true;
    }
    bool redo(std::string& out_banner) override {
        Snap next;
        if (!m_hist.popRedo(takeSnap(), next)) { out_banner = "Nada que rehacer."; return false; }
        restoreSnap(next);
        m_last_event = "Redo aplicado.";
        out_banner = "↪ Rehacer en HashTable.";
        return true;
    }
    bool canUndo() const override { return m_hist.canUndo(); }
    bool canRedo() const override { return m_hist.canRedo(); }
};

// ============================================================================
// GraphSandbox<GraphT> (DirectedGraph / UndirectedGraph)
// ============================================================================
template <typename GraphT, bool IsDirected>
class GraphSandbox final : public IStructureSandbox {
    using AStarRes = AStarResult<std::string, double>;

    struct Snap {
        std::string serialized;
    };

    GraphT m_graph;
    SnapshotHistory<Snap> m_hist;
    std::optional<AStarRes> m_astar;
    std::string m_astar_summary = "A* listo: Chorrillos -> Comas";
    std::string m_last_event = "Red espacial 3D de Lima cargada (DemoGraph).";
    std::vector<ViewModeSpec> m_views = {
        {"Espacial 2D + A*", "Coordenadas (x, y) + traza A* coloreada"},
        {"Elíptico 2D",      "Disposición circular automática"},
        {"Adyacencias",      "Lista de adyacencia (outEdges / inEdges)"},
        {"Stream <<",        "Serialización Printable completa"}
    };
    std::vector<ActionSpec> m_actions = {
        {"+ vértice", "addv ",   false, "addv \"<id>\" <x> <y> <z>"},
        {"+ arista",  "adde ",   false, "adde \"<u>\" \"<v>\" <peso>"},
        {"- vértice", "rmv ",    false, "rmv \"<id>\""},
        {"- arista",  "rme ",    false, "rme \"<u>\" \"<v>\""},
        {"★ A*",      "astar ",  false, "astar \"<origen>\" \"<destino>\""},
        {"3D VTK",    "vtk",     true,  "Abrir visor 3D VTK (o PNG offscreen)"},
        {"preset",    "preset",  true,  "Restaurar red Lima 3D"},
        {"clear",     "clear",   true,  "Vaciar grafo"}
    };

    Snap takeSnap() const {
        std::ostringstream oss;
        oss << m_graph;
        return Snap{oss.str()};
    }

    void restoreSnap(const Snap& s) {
        m_graph.clear();
        std::istringstream iss(s.serialized);
        iss >> m_graph;
        m_astar.reset();
    }

    void runAStarPair(const std::string& src, const std::string& dst) {
        if (!m_graph.hasVertex(src) || !m_graph.hasVertex(dst)) {
            m_astar.reset();
            m_astar_summary = "Vértice origen o destino no existe.";
            return;
        }
        auto seq = astar(m_graph, src, dst, GraphHeuristics::Euclidean3D{});
        auto bi  = astar_bidirectional_parallel(m_graph, src, dst, GraphHeuristics::Euclidean3D{}, GraphHeuristics::Euclidean3D{});
        m_astar = bi;
        std::ostringstream oss;
        if (!bi.found) {
            oss << src << " -> " << dst << " sin ruta.";
        } else {
            oss << src << " -> " << dst << " | costo=" << std::fixed << std::setprecision(1) << bi.totalCost
                << " | seq_exp=" << seq.expandedNodes << " bidir_exp=" << bi.expandedNodes
                << " (" << bi.elapsedMicroseconds << " us) | ";
            for (size_t i = 0; i < bi.path.size(); ++i) {
                if (i > 0) oss << "→";
                oss << bi.path[i].getValue();
            }
        }
        m_astar_summary = oss.str();
    }

    void loadPreset() {
        m_graph.clear();
        struct VSpec { const char* name; GraphCoord3D pos; Ref ref; };
        const VSpec nodes[] = {
            {"Lima Centro", { 0.0,  0.0, 0.0}, 1},
            {"Callao",      {-4.0,  1.5, 1.0}, 2},
            {"Miraflores",  { 1.5, -3.5, 0.5}, 3},
            {"San Isidro",  { 2.0, -1.0, 1.2}, 4},
            {"Surco",       { 5.5, -4.0, 2.0}, 5},
            {"La Molina",   { 8.0,  0.5, 3.5}, 6},
            {"San Borja",   { 5.0,  0.0, 1.8}, 7},
            {"Ate",         {10.5,  2.5, 4.2}, 8},
            {"Chorrillos",  { 1.0, -7.0, 0.2}, 9},
            {"UNI Rimac",   { 1.2,  4.5, 2.5}, 10},
            {"Comas",       { 0.5,  9.0, 4.0}, 11},
            {"Aeropuerto",  {-3.2,  4.8, 2.8}, 12},
        };
        for (const auto& n : nodes) m_graph.addVertex(n.name, n.pos, n.ref);

        struct ESpec { const char* u; const char* v; double w; };
        const ESpec edges[] = {
            {"Lima Centro", "Callao",     4.4},
            {"Lima Centro", "San Isidro", 2.6},
            {"Lima Centro", "UNI Rimac",  5.2},
            {"Callao",      "Aeropuerto", 3.9},
            {"Callao",      "Miraflores", 7.8},
            {"Aeropuerto",  "UNI Rimac",  4.6},
            {"Aeropuerto",  "Comas",      5.8},
            {"UNI Rimac",   "Comas",      4.8},
            {"UNI Rimac",   "San Borja",  6.2},
            {"San Isidro",  "Miraflores", 2.7},
            {"San Isidro",  "San Borja",  3.3},
            {"Miraflores",  "Chorrillos", 3.7},
            {"Miraflores",  "Surco",      4.5},
            {"Chorrillos",  "Surco",      5.8},
            {"San Borja",   "Surco",      4.2},
            {"San Borja",   "La Molina",  3.6},
            {"Surco",       "La Molina",  5.4},
            {"La Molina",   "Ate",        3.4},
            {"Comas",       "Ate",       12.2},
        };
        for (const auto& e : edges) {
            m_graph.addEdge(e.u, e.v, e.w);
            if constexpr (IsDirected) m_graph.addEdge(e.v, e.u, e.w);
        }
        runAStarPair("Chorrillos", "Comas");
    }

    auto makePainter(ColorTheme theme) const {
        return [theme](const auto& node, GraphNodeRole role) -> std::string {
            std::string text = "[" + node.getValue().getKey() + "]";
            if (theme == ColorTheme::Plain) return text;
            if (theme == ColorTheme::Modular) return modularColorStr(text);
            switch (role) {
                case GraphNodeRole::Start:        return styled(text).pure_black().bg_bright_green().bold().str();
                case GraphNodeRole::Goal:         return styled(text).bright_white().bg_red().bold().str();
                case GraphNodeRole::Meeting:      return styled(text).pure_black().bg_bright_magenta().bold().str();
                case GraphNodeRole::ShortestPath: return styled(text).pure_black().bg_bright_cyan().bold().str();
                case GraphNodeRole::Visited:      return styled(text).bright_cyan().bold().str();
                case GraphNodeRole::Frontier:     return styled(text).bright_yellow().str();
                default:                          return text;
            }
        };
    }

public:
    GraphSandbox() { loadPreset(); }

    StructureId id() const override { return IsDirected ? StructureId::DirectedGraph : StructureId::UndirectedGraph; }
    std::string name() const override { return IsDirected ? "DirectedGraph<string, double>" : "UndirectedGraph<string, double>"; }
    std::string subtitle() const override {
        return IsDirected
            ? "Grafo dirigido ponderado 3D (std::shared_mutex + A* Bidireccional + VTK)"
            : "Grafo no dirigido simétrico ponderado 3D (A* + VTK)";
    }
    std::string mixinsSummary() const override { return "Callable · Applicable · Searchable · Reversible · Printable · Readable · Drawable"; }

    const std::vector<ViewModeSpec>& views() const override { return m_views; }
    const std::vector<ActionSpec>& actions() const override { return m_actions; }

    std::vector<std::string> renderCanvas(TX view_idx, ColorTheme theme, ConsoleLineStyle style,
                                          TX view_w, TX view_h, TX scroll_x, TX scroll_y,
                                          TX& out_gw, TX& out_gh) const override {
        if (view_idx == 3) {
            std::ostringstream oss;
            oss << m_graph;
            std::vector<std::string> raw = {
                styled("Printable (operator<<):").bright_cyan().bold().str(),
                "  " + oss.str()
            };
            return clipLinesToViewport(raw, view_w, view_h, scroll_x, scroll_y, out_gw, out_gh);
        }
        if (view_idx == 2) {
            std::vector<std::string> raw;
            for (const auto& node : m_graph) {
                const auto& v = node.getValue();
                std::ostringstream line;
                line << styled("[" + v.getKey() + "]").bright_cyan().bold()
                     << " @(" << v.getPos().x << ";" << v.getPos().y << ";" << v.getPos().z << ") -> ";
                const auto& edges = v.outEdges();
                if (edges.size() == 0) line << styled("∅").dim();
                for (size_t i = 0; i < edges.size(); ++i) {
                    if (i > 0) line << ", ";
                    line << edges[i].getValue().getTo() << "(" << edges[i].getValue().getWeight() << ")";
                }
                raw.push_back(line.str());
            }
            if (raw.empty()) raw.push_back(styled("(Grafo vacío)").dim().str());
            return clipLinesToViewport(raw, view_w, view_h, scroll_x, scroll_y, out_gw, out_gh);
        }

        auto painter = makePainter(theme);
        if (view_idx == 1) {
            // Forzar disposición elíptica copiando topología con coords (0,0,0)
            GraphT flat;
            for (const auto& node : m_graph) {
                flat.addVertex(node.getValue().getKey(), {0.0, 0.0, 0.0}, node.getRef());
            }
            for (const auto& node : m_graph) {
                const auto& v = node.getValue();
                for (size_t i = 0; i < v.outEdges().size(); ++i) {
                    flat.addEdge(v.getKey(), v.outEdges()[i].getValue().getTo(), v.outEdges()[i].getValue().getWeight());
                }
            }
            GraphLayout layout(painter, IsDirected, std::max<TX>(56, view_w - 4), std::max<TX>(14, view_h - 2));
            if (m_astar.has_value()) layout.highlightAStar(*m_astar);
            VisualGraph g = captureVisualGraph(flat, layout);
            return renderGraphToViewport(g, style, view_w, view_h, scroll_x, scroll_y, out_gw, out_gh);
        }

        GraphLayout layout(painter, IsDirected, std::max<TX>(58, view_w - 4), std::max<TX>(14, view_h - 2));
        if (m_astar.has_value()) layout.highlightAStar(*m_astar);
        VisualGraph g = captureVisualGraph(m_graph, layout);
        return renderGraphToViewport(g, style, view_w, view_h, scroll_x, scroll_y, out_gw, out_gh);
    }

    std::vector<std::string> inspectorLines() const override {
        return {
            styled("|V| = ").dim().str() + std::to_string(m_graph.vertexCount()) +
                styled("   |E| = ").dim().str() + std::to_string(m_graph.edgeCount()) +
                styled("   Tipo: ").dim().str() + (IsDirected ? "Dirigido" : "No dirigido"),
            styled("A* Bidir: ").bright_cyan().str() + m_astar_summary,
            styled("Leyenda : ").dim().str() +
                styled(" Start ").pure_black().bg_bright_green().str() + " " +
                styled(" Goal ").bright_white().bg_red().str() + " " +
                styled(" Ruta ").pure_black().bg_bright_cyan().str() + " " +
                styled(" Meet ").pure_black().bg_bright_magenta().str(),
            styled("Evento  : ").dim().str() + m_last_event
        };
    }

    void launchInteractiveVtk() override {
        VtkGraphOptions opts;
        opts.windowTitle = IsDirected ? "AEDAv Lab - DirectedGraph 3D (VTK 9)" : "AEDAv Lab - UndirectedGraph 3D (VTK 9)";
        const AStarRes* res_ptr = m_astar.has_value() ? &(*m_astar) : nullptr;
        const char* disp = std::getenv("DISPLAY");
        const char* wayl = std::getenv("WAYLAND_DISPLAY");
        if ((disp && *disp) || (wayl && *wayl)) {
            VtkGraphViewer::showInteractive(m_graph, res_ptr, opts);
            m_last_event = "Ventana VTK 3D interactiva cerrada.";
        } else {
            auto p = ensureLabDataDir() / (IsDirected ? "directed_graph_3d.png" : "undirected_graph_3d.png");
            bool ok = VtkGraphViewer::renderToPng(m_graph, p.string(), res_ptr, opts);
            m_last_event = ok ? ("Sin DISPLAY: PNG 3D guardado en " + p.string()) : "VTK offscreen falló.";
        }
    }

    bool executeCommand(const std::string& raw_cmd, std::string& out_banner, bool* out_request_vtk) override {
        auto tok = tokenizeCommand(raw_cmd);
        if (tok.empty()) return true;
        std::string op = toLowerCopy(tok[0]);

        if (op == "addv" && tok.size() >= 2) {
            double x = 0, y = 0, z = 0;
            if (tok.size() >= 3) parseDouble(tok[2], x);
            if (tok.size() >= 4) parseDouble(tok[3], y);
            if (tok.size() >= 5) parseDouble(tok[4], z);
            m_hist.push(takeSnap());
            m_graph.addVertex(tok[1], {x, y, z}, static_cast<Ref>(m_graph.vertexCount() + 1));
            m_last_event = "addVertex(\"" + tok[1] + "\")";
            out_banner = "✔ " + m_last_event;
            return true;
        }
        if (op == "adde" && tok.size() >= 3) {
            double w = 1.0;
            if (tok.size() >= 4 && !parseDouble(tok[3], w)) { out_banner = "⚠ Peso inválido."; return false; }
            m_hist.push(takeSnap());
            m_graph.addEdge(tok[1], tok[2], w);
            m_last_event = "addEdge(\"" + tok[1] + "\" -> \"" + tok[2] + "\", " + std::to_string(w) + ")";
            out_banner = "✔ " + m_last_event;
            return true;
        }
        if (op == "rmv" && tok.size() >= 2) {
            m_hist.push(takeSnap());
            bool ok = m_graph.removeVertex(tok[1]);
            if (ok) m_astar.reset();
            m_last_event = ok ? ("removeVertex(\"" + tok[1] + "\")") : ("Vértice no encontrado: " + tok[1]);
            out_banner = (ok ? "✔ " : "⚠ ") + m_last_event;
            return ok;
        }
        if (op == "rme" && tok.size() >= 3) {
            m_hist.push(takeSnap());
            bool ok = m_graph.removeEdge(tok[1], tok[2]);
            if (ok) m_astar.reset();
            m_last_event = ok ? ("removeEdge(\"" + tok[1] + "\", \"" + tok[2] + "\")") : "Arista no encontrada.";
            out_banner = (ok ? "✔ " : "⚠ ") + m_last_event;
            return ok;
        }
        if (op == "astar" && tok.size() >= 3) {
            runAStarPair(tok[1], tok[2]);
            m_last_event = m_astar_summary;
            out_banner = (m_astar && m_astar->found ? "✔ " : "⚠ ") + m_astar_summary;
            return m_astar && m_astar->found;
        }
        if (op == "vtk") {
            if (out_request_vtk) *out_request_vtk = true;
            out_banner = "Abriendo visor 3D VTK...";
            return true;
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
            m_graph.clear();
            m_astar.reset();
            m_astar_summary = "(sin ruta)";
            m_last_event = "Grafo vaciado.";
            out_banner = "✔ " + m_last_event;
            return true;
        }
        if (op == "save") {
            auto p = ensureLabDataDir() / (IsDirected ? "directed_graph.txt" : "undirected_graph.txt");
            std::ofstream ofs(p, std::ios::trunc);
            ofs << m_graph << "\n";
            m_last_event = "Guardado en " + p.string();
            out_banner = "✔ " + m_last_event;
            return true;
        }
        if (op == "load") {
            auto p = ensureLabDataDir() / (IsDirected ? "directed_graph.txt" : "undirected_graph.txt");
            std::ifstream ifs(p);
            if (!ifs) { out_banner = "⚠ No existe " + p.string(); return false; }
            m_hist.push(takeSnap());
            ifs >> m_graph;
            m_astar.reset();
            m_last_event = "Cargado desde " + p.string();
            out_banner = "✔ " + m_last_event;
            return true;
        }

        out_banner = "⚠ Comando no reconocido. Prueba: addv, adde, rmv, rme, astar \"<u>\" \"<v>\", vtk, preset, clear, save, load";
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

#endif // __LAB_ASSOC_GRAPH_SANDBOX_H__
