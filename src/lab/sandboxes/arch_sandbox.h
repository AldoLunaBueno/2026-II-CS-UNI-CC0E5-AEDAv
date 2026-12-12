/**
 * @file arch_sandbox.h
 * @ingroup lab
 * @brief Sandboxes de solo lectura para nodos arquitectónicos C++23 (`IterableCore`, `ContainerCore`, `GeneralContainer`, `BaseView`, `Mixins`).
 */

#ifndef __LAB_ARCH_SANDBOX_H__
#define __LAB_ARCH_SANDBOX_H__

#include "../sandbox.h"
#include <string>
#include <vector>

namespace aedav_lab {

class ArchSandbox final : public IStructureSandbox {
    StructureId m_id;
    std::string m_name;
    std::string m_subtitle;
    std::string m_mixins;
    std::vector<std::string> m_contract;
    std::vector<ViewModeSpec> m_views;
    std::vector<ActionSpec> m_actions;

    struct HierarchyItem {
        std::string label;
        TX depth = 0;
        TX parent = -1;
        bool highlight = false;
    };
    std::vector<HierarchyItem> m_items;

    VisualGraph buildDiagram(bool vertical, ColorTheme theme) const {
        VisualGraph g;
        g.directed = false;
        if (m_items.empty()) return g;

        auto paint = [&](const std::string& s, bool hi) {
            if (theme == ColorTheme::Plain) return s;
            if (hi) return styled(s).pure_black().bg_bright_cyan().bold().str();
            if (theme == ColorTheme::Modular) return modularColorStr(s);
            return styled(s).bright_white().str();
        };

        if (!vertical) {
            g.routing = EdgeRouting::OrthogonalHorizontal;
            TX max_w = 0;
            for (size_t i = 0; i < m_items.size(); ++i) {
                std::string lbl = paint(m_items[i].label, m_items[i].highlight);
                TX x = m_items[i].depth * 4;
                TX y = static_cast<TX>(i);
                g.nodes.push_back(VisualNode{static_cast<TX>(i), lbl, x, y});
                max_w = std::max(max_w, x + static_cast<TX>(visible_length(lbl)));
                if (m_items[i].parent >= 0) {
                    g.edges.push_back(VisualEdge{m_items[i].parent, static_cast<TX>(i), EdgeKind::Tree});
                }
            }
            g.width = max_w + 2;
            g.height = static_cast<TX>(m_items.size());
            return g;
        }

        // Vista vertical agrupada por niveles (depth * 2)
        g.routing = EdgeRouting::OrthogonalVertical;
        TX max_d = 0;
        for (const auto& it : m_items) max_d = std::max(max_d, it.depth);

        std::vector<TX> next_x(static_cast<size_t>(max_d) + 1, 0);
        TX max_w = 0;
        for (size_t i = 0; i < m_items.size(); ++i) {
            TX d = m_items[i].depth;
            std::string lbl = paint(m_items[i].label, m_items[i].highlight);
            TX w = static_cast<TX>(visible_length(lbl));
            TX x = next_x[static_cast<size_t>(d)];
            next_x[static_cast<size_t>(d)] = x + w + 2;
            TX y = d * 2;
            g.nodes.push_back(VisualNode{static_cast<TX>(i), lbl, x, y});
            max_w = std::max(max_w, x + w);
            if (m_items[i].parent >= 0) {
                g.edges.push_back(VisualEdge{m_items[i].parent, static_cast<TX>(i), EdgeKind::Tree});
            }
        }
        g.width = max_w + 2;
        g.height = max_d * 2 + 1;
        return g;
    }

public:
    explicit ArchSandbox(StructureId id) : m_id(id) {
        m_views = {
            {"Subgrafo (H)", "Árbol ortogonal horizontal"},
            {"Subgrafo (V)", "Niveles ortogonales verticales"},
            {"Contrato C++23", "Especificación técnica y conceptos"}
        };
        m_actions = {
            {"Solo lectura", "info", true, "Nodo arquitectónico base C++23"}
        };

        switch (id) {
            case StructureId::ArchIterableCore:
                m_name = "IterableCore<Traits>";
                m_subtitle = "Interfaz raíz mínima: begin(), end(), empty(), mutex()";
                m_mixins = "virtual base de Iterable/Views/Containers";
                m_items = {
                    {"[IterableCore<Traits>]", 0, -1, true},
                    {"[BaseView<ViewTraits>]", 1, 0, false},
                    {"[Mixins Consulta]", 1, 0, false},
                    {"[ContainerCore<Traits>]", 1, 0, false},
                    {"[GeneralContainer<Traits, Mixins...>]", 2, 3, false}
                };
                m_contract = {
                    "• virtual std::recursive_mutex& mutex() const = 0;",
                    "• virtual ForwardIterator begin() const = 0;",
                    "• virtual ForwardIterator end() const = 0;",
                    "• virtual bool empty() const (sincronizado con mutex())",
                    "• Base común virtual para vistas O(1) y contenedores mutables."
                };
                break;

            case StructureId::ArchContainerCore:
                m_name = "ContainerCore<Traits>";
                m_subtitle = "Base mutable thread-safe: m_mutex, copy_from, move_from, rebuild()";
                m_mixins = "virtual public IterableCore<Traits>";
                m_items = {
                    {"[IterableCore<Traits>]", 0, -1, false},
                    {"[ContainerCore<Traits>]", 1, 0, true},
                    {"[GeneralContainer<Traits, Mixins...>]", 2, 1, false},
                    {"[Mixins Contenedor]", 2, 1, false}
                };
                m_contract = {
                    "• Posee mutable std::recursive_mutex m_mutex;",
                    "• copy_from() usa std::scoped_lock(m_mutex, other.m_mutex) sin deadlock.",
                    "• move_from() transfiere propiedad bajo bloqueo mutuo.",
                    "• Métodos virtuales puros: clear(), push_back(val, ref).",
                    "• Gancho virtual: rebuild() (usado por Heap y MerkleTree)."
                };
                break;

            case StructureId::ArchGeneralContainer:
                m_name = "GeneralContainer<BaseTraits, Mixins...>";
                m_subtitle = "Ensamblador variádico con herencia virtual y constraint IsIterableMixin";
                m_mixins = "Requires: (IsIterableMixin<Mixins, Traits> && ...)";
                m_items = {
                    {"[GeneralContainer]", 0, -1, true},
                    {"[BaseVector -> Vector]", 1, 0, false},
                    {"[BaseLinkedList -> Double/Circular]", 1, 0, false},
                    {"[BaseHeap -> MinHeap / MaxHeap]", 1, 0, false},
                    {"[BaseBinaryTree -> AVL / Merkle]", 1, 0, false},
                    {"[BaseBTree -> B* / B+]", 1, 0, false},
                    {"[BaseHashTable]", 1, 0, false},
                    {"[BaseGraph -> Dir / Undir]", 1, 0, false}
                };
                m_contract = {
                    "• Compone ContainerTraits<BaseTraits, Mixins...>.",
                    "• Hereda virtualmente de ContainerCore y cada Mixin<Traits>.",
                    "• Expone View<NodeT, Iter> = BaseView<ViewTraits<NodeT, Iter>, Mixins...>.",
                    "• Permite instanciación personalizada (DemoCustomContainer)."
                };
                break;

            case StructureId::ArchBaseView:
                m_name = "BaseView<ViewTraits, Mixins...>";
                m_subtitle = "Vista no propietaria O(1) con filtrado estático FilterViewMixin";
                m_mixins = "IsViewMixin: solo mixins que NO requieren ContainerCore";
                m_items = {
                    {"[IterableCore<ViewTraits>]", 0, -1, false},
                    {"[BaseView (O(1))]", 1, 0, true},
                    {"[✔ Callable]", 2, 1, false},
                    {"[✔ Searchable]", 2, 1, false},
                    {"[✔ Printable]", 2, 1, false},
                    {"[✘ Applicable/Readable -> IgnoredMixin]", 2, 1, false}
                };
                m_contract = {
                    "• FilterViewMixin<M, Traits> filtra mixins mutables en tiempo de compilación.",
                    "• Comparte m_rMutex con el contenedor propietario sin copiar datos.",
                    "• Usado por container.reversed() y tree.traverse<Order, Dir>()."
                };
                break;

            default:
                m_name = "Mixins (Consulta & Contenedor)";
                m_subtitle = "7 bloques ortogonales de funcionalidad con C++20/23 concepts";
                m_mixins = "Callable, Searchable, Printable, Applicable, Reversible, Readable, Drawable";
                m_items = {
                    {"[Mixins C++23]", 0, -1, true},
                    {"[Consulta: Callable]", 1, 0, false},
                    {"[Consulta: Searchable]", 2, 1, false},
                    {"[Consulta: Printable (<<)]", 1, 0, false},
                    {"[Mutación: Applicable -> rebuild()]", 1, 0, false},
                    {"[Iteración: Reversible -> BaseView]", 1, 0, false},
                    {"[Persistencia: Readable (>>)]", 1, 0, false},
                    {"[Visual: Drawable -> Layout + Renderer]", 1, 0, false}
                };
                m_contract = {
                    "• Consulta (sobre IterableCore): Callable, Searchable, Printable.",
                    "• Contenedor (sobre ContainerCore): Applicable, Reversible, Readable, Drawable.",
                    "• Drawable::draw(this Self&&, Layout&&, Renderer&&) usa deducing this (C++23)."
                };
                break;
        }
    }

    StructureId id() const override { return m_id; }
    std::string name() const override { return m_name; }
    std::string subtitle() const override { return m_subtitle; }
    std::string mixinsSummary() const override { return m_mixins; }
    bool isReadOnly() const override { return true; }

    const std::vector<ViewModeSpec>& views() const override { return m_views; }
    const std::vector<ActionSpec>& actions() const override { return m_actions; }

    std::vector<std::string> renderCanvas(TX view_idx,
                                          ColorTheme theme,
                                          ConsoleLineStyle style,
                                          TX view_w, TX view_h,
                                          TX scroll_x, TX scroll_y,
                                          TX& out_graph_w,
                                          TX& out_graph_h) const override {
        if (view_idx == 2) {
            std::vector<std::string> raw;
            raw.push_back(styled("◆ " + m_name).bright_cyan().bold().str());
            raw.push_back(styled(m_subtitle).dim().str());
            raw.emplace_back("");
            for (const auto& c : m_contract) raw.push_back(c);
            return clipLinesToViewport(raw, view_w, view_h, scroll_x, scroll_y, out_graph_w, out_graph_h);
        }
        VisualGraph g = buildDiagram(view_idx == 1, theme);
        return renderGraphToViewport(g, style, view_w, view_h, scroll_x, scroll_y, out_graph_w, out_graph_h);
    }

    std::vector<std::string> inspectorLines() const override {
        std::vector<std::string> out;
        out.push_back(styled("Clase base / Concepto C++23 (Solo lectura)").bright_yellow().bold().str());
        for (const auto& line : m_contract) out.push_back(line);
        out.push_back(styled("Tip: Pulsa ↓ o ↑ en el Catálogo para pasar a un contenedor concreto.").dim().str());
        return out;
    }

    bool executeCommand(const std::string& raw_cmd, std::string& out_banner, bool*) override {
        std::string cmd = trimCopy(raw_cmd);
        if (cmd.empty() || toLowerCopy(cmd) == "info") {
            out_banner = m_name + ": nodo arquitectónico de solo lectura.";
            return true;
        }
        out_banner = "⚠ " + m_name + " es una clase base/concepto de solo lectura.";
        return false;
    }

    bool undo(std::string& out_banner) override {
        out_banner = "No hay historial en nodo arquitectónico.";
        return false;
    }
    bool redo(std::string& out_banner) override {
        out_banner = "No hay rehacer en nodo arquitectónico.";
        return false;
    }
    bool canUndo() const override { return false; }
    bool canRedo() const override { return false; }
};

} // namespace aedav_lab

#endif // __LAB_ARCH_SANDBOX_H__
