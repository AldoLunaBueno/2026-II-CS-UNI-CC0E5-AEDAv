/**
 * @file b_tree_layout.h
 * @ingroup layouts
 * @brief Layouts 2D para árboles multicamino (`VerticalBTreeLayout`, `HorizontalBTreeLayout`), roles (`BTreeRole`) y formateador de páginas con ranuras vacías (`DefaultBTreePageFormatter`).
 */

#ifndef __LAYOUTS_B_TREE_LAYOUT_H__
#define __LAYOUTS_B_TREE_LAYOUT_H__

#include "tree_layout.h"
#include <algorithm>
#include <sstream>
#include <string>
#include <type_traits>
#include <unordered_map>
#include <vector>

/** @brief Roles semánticos asignados a cada página de un árbol multicamino (`BTree`, `BStarTree`, `BPlusTree`). */
enum class BTreeRole {
    Root,          /**< Raíz con hijos (en B/B* contiene datos; en B+ es guía). */
    RootLeaf,      /**< Raíz que es además la única hoja (altura 1). */
    Internal,      /**< Página interna con datos (`BTree` / `BStarTree`). */
    IndexInternal, /**< Página interna solo guía (`BPlusTree`). */
    Leaf           /**< Página hoja con datos reales. */
};

/**
 * @struct DefaultBTreePageFormatter
 * @brief Formateador por defecto para páginas `BTreePage<T>`: muestra `[k0│k1│·]` evidenciando ranuras vacías.
 */
struct DefaultBTreePageFormatter {
    bool show_empty_slots = true; /**< Muestra ranuras vacías con `·` hasta `page.m_maxKeys`. */

    template <typename Page>
    std::string operator()(const Page& page) const {
        std::ostringstream oss;
        oss << "[";
        TX slots = show_empty_slots ? std::max(page.m_maxKeys, page.m_keyCount) : page.m_keyCount;
        for (TX i = 0; i < slots; ++i) {
            if (i > 0) oss << "│";
            if (i < page.m_keyCount) oss << page.m_keys[i].getValue();
            else oss << "·";
        }
        oss << "]";
        return oss.str();
    }
};

/**
 * @brief Calcula coordenadas X de un árbol multicamino ($k$-ario) fusionando contornos de izquierda a derecha.
 * @tparam NodeVec Vector de nodos con `id`, `child_ids`, `x`, `label`.
 */
template <typename NodeVec>
SubtreeLayout layout_multiway_contours(NodeVec& nodes, TX node_id, TX min_gap) {
    SubtreeLayout res;
    if (node_id == -1) return res;

    auto* node = find_node(nodes, node_id);
    if (!node) return res;

    TX label_len = static_cast<TX>(visible_length(node->label));

    // Caso 1: Hoja
    if (node->child_ids.empty()) {
        node->x = 0;
        res.node_ids.push_back(node_id);
        res.contours.push_back({0, label_len});
        return res;
    }

    // Caso 2: Nodo interno con k hijos -> calcular cada subárbol y fusionar contornos
    std::vector<TX> child_ids = node->child_ids;
    std::vector<SubtreeLayout> child_layouts;
    child_layouts.reserve(child_ids.size());
    for (TX cid : child_ids) {
        child_layouts.push_back(layout_multiway_contours(nodes, cid, min_gap));
    }

    std::vector<std::pair<TX, TX>> merged = child_layouts[0].contours;
    res.node_ids = child_layouts[0].node_ids;

    for (size_t c = 1; c < child_layouts.size(); ++c) {
        auto& cl = child_layouts[c];
        TX shift = 0;
        size_t common = std::min(merged.size(), cl.contours.size());
        for (size_t d = 0; d < common; ++d) {
            TX needed = merged[d].second + min_gap - cl.contours[d].first;
            if (needed > shift) shift = needed;
        }

        for (TX nid : cl.node_ids) {
            if (auto* n = find_node(nodes, nid)) n->x += shift;
            res.node_ids.push_back(nid);
        }

        for (size_t d = 0; d < cl.contours.size(); ++d) {
            TX c_min = cl.contours[d].first + shift;
            TX c_max = cl.contours[d].second + shift;
            if (d < merged.size()) {
                merged[d].first  = std::min(merged[d].first, c_min);
                merged[d].second = std::max(merged[d].second, c_max);
            } else {
                merged.push_back({c_min, c_max});
            }
        }
    }

    // Re-obtener el puntero al nodo actual tras cualquier posible mutación y centrarlo sobre sus hijos extremos
    node = find_node(nodes, node_id);
    const auto* first_c = find_node(nodes, child_ids.front());
    const auto* last_c  = find_node(nodes, child_ids.back());
    TX first_mid = first_c->x + static_cast<TX>(visible_length(first_c->label)) / 2;
    TX last_mid  = last_c->x + static_cast<TX>(visible_length(last_c->label)) / 2;
    node->x      = (first_mid + last_mid) / 2 - label_len / 2;

    // Si el padre sobresale horizontalmente respecto a los hijos inmediatos, el contorno en profundidad 0 lo refleja
    res.node_ids.push_back(node_id);
    res.contours.reserve(merged.size() + 1);
    res.contours.push_back({node->x, node->x + label_len});
    for (const auto& c : merged) res.contours.push_back(c);

    return res;
}

/**
 * @class BTreeLayoutBase
 * @brief Base CRTP compartida para extraer la topología de `BTree`, `BStarTree` y `BPlusTree`.
 */
template <typename Derived, typename Formatter = DefaultBTreePageFormatter>
class BTreeLayoutBase : public BaseLayout<Derived, Formatter> {
    friend class BaseLayout<Derived, Formatter>;

public:
    using Role = BTreeRole;
    using Base = BaseLayout<Derived, Formatter>;

protected:
    BTreeLayoutBase() = default;
    explicit BTreeLayoutBase(Formatter f) : Base(std::move(f), false) {}

    template <typename PagePtr>
    struct LayoutNode : DraftNode<PagePtr, BTreeRole> {
        TX depth = 0;
        TX parent_id = -1;
        std::vector<TX> child_ids;
    };

    template <typename PagePtr>
    struct BTreeDraft : LayoutDraft<LayoutNode<PagePtr>> {
        bool is_bplus = false;
    };

    template <typename Tree>
    auto extract_topology_impl(const Tree& tree) const;
};

template <typename Derived, typename Formatter>
template <typename Tree>
auto BTreeLayoutBase<Derived, Formatter>::extract_topology_impl(const Tree& tree) const {
    using PagePtr = const typename Tree::Page*;
    BTreeDraft<PagePtr> draft;
    draft.margin_w = 2;

    const auto* root = tree.getRoot();
    if (!root || root->m_keyCount == 0) return draft;

    constexpr bool is_bplus = requires { tree.getFirstLeaf(); };
    draft.is_bplus = is_bplus;

    std::unordered_map<PagePtr, TX> page_to_id;
    TX next_id = 0;

    auto traverse = [&](auto& self, PagePtr page, TX depth, TX parent_id) -> TX {
        TX my_id = next_id++;
        if (depth > draft.max_depth) draft.max_depth = depth;

        const bool is_root = (parent_id == -1);
        const bool is_leaf = page->isLeaf();
        BTreeRole role = is_root ? (is_leaf ? BTreeRole::RootLeaf : BTreeRole::Root)
                                 : (is_leaf ? BTreeRole::Leaf
                                            : (is_bplus ? BTreeRole::IndexInternal : BTreeRole::Internal));

        LayoutNode<PagePtr> entry;
        entry.id        = my_id;
        entry.payload   = page;
        entry.role      = role;
        entry.depth     = depth;
        entry.parent_id = parent_id;
        draft.nodes.push_back(std::move(entry));
        page_to_id[page] = my_id;

        const size_t curr_idx = draft.nodes.size() - 1;
        if (!is_leaf) {
            std::vector<TX> cids;
            cids.reserve(static_cast<size_t>(page->m_keyCount) + 1);
            for (TX i = 0; i <= page->m_keyCount; ++i) {
                if (page->m_subPages[i]) {
                    TX cid = self(self, page->m_subPages[i], depth + 1, my_id);
                    cids.push_back(cid);
                    draft.edges.push_back(VisualEdge{my_id, cid, EdgeKind::Tree});
                }
            }
            draft.nodes[curr_idx].child_ids = std::move(cids);
        }
        return my_id;
    };

    traverse(traverse, root, 0, -1);

    if constexpr (is_bplus) {
        for (const auto* cur = tree.getFirstLeaf(); cur != nullptr && cur->m_pNext != nullptr; cur = cur->m_pNext) {
            auto it_u = page_to_id.find(cur);
            auto it_v = page_to_id.find(cur->m_pNext);
            if (it_u != page_to_id.end() && it_v != page_to_id.end()) {
                draft.edges.push_back(VisualEdge{it_u->second, it_v->second, EdgeKind::LeafLink});
            }
        }
    }

    return draft;
}

/**
 * @class VerticalBTreeLayout
 * @brief Proyecta un `BTree`, `BStarTree` o `BPlusTree` de arriba hacia abajo con buses ortogonales (`╭──┬──┴──╮`).
 */
template <typename Formatter = DefaultBTreePageFormatter>
class VerticalBTreeLayout : public BTreeLayoutBase<VerticalBTreeLayout<Formatter>, Formatter> {
    friend class BaseLayout<VerticalBTreeLayout<Formatter>, Formatter>;

public:
    using Role = BTreeRole;
    using Base = BTreeLayoutBase<VerticalBTreeLayout<Formatter>, Formatter>;

private:
    TX m_row_step = 2;
    TX m_min_gap  = 2;

protected:
    template <typename Draft>
    void compute_coordinates_impl(Draft& draft) const {
        draft.routing  = EdgeRouting::OrthogonalVertical;
        draft.margin_w = 2;
        if (draft.nodes.empty()) return;

        for (auto& n : draft.nodes) {
            n.y = n.depth * m_row_step;
        }

        TX gap = draft.is_bplus ? std::max<TX>(m_min_gap, 5) : m_min_gap;
        layout_multiway_contours(draft.nodes, 0, gap);
    }

public:
    explicit VerticalBTreeLayout(TX min_gap = 2, TX row_step = 2)
        : m_row_step(std::max<TX>(2, row_step)), m_min_gap(std::max<TX>(1, min_gap)) {}

    explicit VerticalBTreeLayout(Formatter f, TX min_gap = 2, TX row_step = 2)
        : Base(std::move(f)), m_row_step(std::max<TX>(2, row_step)), m_min_gap(std::max<TX>(1, min_gap)) {}
};

template <typename F>
requires (!std::is_integral_v<std::decay_t<F>>)
VerticalBTreeLayout(F) -> VerticalBTreeLayout<std::decay_t<F>>;

template <typename F>
requires (!std::is_integral_v<std::decay_t<F>>)
VerticalBTreeLayout(F, TX, TX = 2) -> VerticalBTreeLayout<std::decay_t<F>>;

/**
 * @class HorizontalBTreeLayout
 * @brief Proyecta un `BTree`, `BStarTree` o `BPlusTree` en formato jerárquico vertical (`├──` / `└──`), ideal para árboles grandes o terminales angostas.
 */
template <typename Formatter = DefaultBTreePageFormatter>
class HorizontalBTreeLayout : public BTreeLayoutBase<HorizontalBTreeLayout<Formatter>, Formatter> {
    friend class BaseLayout<HorizontalBTreeLayout<Formatter>, Formatter>;

public:
    using Role = BTreeRole;
    using Base = BTreeLayoutBase<HorizontalBTreeLayout<Formatter>, Formatter>;

private:
    TX m_indent = 4;

protected:
    template <typename Draft>
    void compute_coordinates_impl(Draft& draft) const {
        draft.routing  = EdgeRouting::OrthogonalHorizontal;
        draft.margin_w = draft.is_bplus ? 4 : 2;
        if (draft.nodes.empty()) return;

        TX row = 0;
        for (auto& n : draft.nodes) {
            n.x = n.depth * m_indent;
            n.y = row++;
        }
    }

public:
    explicit HorizontalBTreeLayout(TX indent = 4)
        : m_indent(std::max<TX>(3, indent)) {}

    explicit HorizontalBTreeLayout(Formatter f, TX indent = 4)
        : Base(std::move(f)), m_indent(std::max<TX>(3, indent)) {}
};

template <typename F>
requires (!std::is_integral_v<std::decay_t<F>>)
HorizontalBTreeLayout(F) -> HorizontalBTreeLayout<std::decay_t<F>>;

template <typename F>
requires (!std::is_integral_v<std::decay_t<F>>)
HorizontalBTreeLayout(F, TX) -> HorizontalBTreeLayout<std::decay_t<F>>;

#endif // __LAYOUTS_B_TREE_LAYOUT_H__
