/**
 * @file heap_layout.h
 * @ingroup layouts
 * @brief Layouts 2D CRTP (Vertical y Horizontal) para la estructura implícita de árbol binario de `BaseHeap`.
 */

#ifndef __LAYOUTS_HEAP_LAYOUT_H__
#define __LAYOUTS_HEAP_LAYOUT_H__

#include "tree_layout.h"
#include <algorithm>
#include <type_traits>
#include <vector>

/** @brief Roles semánticos para nodos del montículo binario (`MinHeap` / `MaxHeap`). */
enum class HeapRole { ExtremumRoot, Internal, Leaf };

/**
 * @class HeapLayoutBase
 * @brief Base CRTP compartida para extraer la topología implícita `2*i+1 / 2*i+2` de `BaseHeap`.
 */
template <typename Derived, typename Formatter = DefaultNodeFormatter>
class HeapLayoutBase : public BaseLayout<Derived, Formatter> {
    friend class BaseLayout<Derived, Formatter>;

public:
    using Role = HeapRole;
    using Base = BaseLayout<Derived, Formatter>;

protected:
    TX m_cell_width = 3;

    explicit HeapLayoutBase(bool directed = false, TX cell_w = 3)
        : Base(directed), m_cell_width(cell_w) {}
    explicit HeapLayoutBase(Formatter f, bool directed = false, TX cell_w = 3)
        : Base(std::move(f), directed), m_cell_width(cell_w) {}

    template <typename NodePtr>
    struct LayoutNode : DraftNode<NodePtr, HeapRole> {
        TX depth = 0;
        TX left_id = -1;
        TX right_id = -1;
        TX parent_id = -1;
    };

    template <typename HeapT>
    auto extract_topology_impl(const HeapT& heap) const;
};

template <typename Derived, typename Formatter>
template <typename HeapT>
auto HeapLayoutBase<Derived, Formatter>::extract_topology_impl(const HeapT& heap) const {
    const auto& vec = heap.rawVector();
    using NodePtr = const typename HeapT::Node*;
    using Draft = LayoutDraft<LayoutNode<NodePtr>>;

    Draft draft;
    draft.margin_w = 2;

    const size_t n = vec.size();
    if (n == 0) return draft;

    auto extract = [&](auto& self, size_t idx, TX depth, TX parent_id) -> TX {
        if (idx >= n) return -1;
        TX my_id = static_cast<TX>(draft.nodes.size());
        if (depth > draft.max_depth) draft.max_depth = depth;

        const size_t li = 2 * idx + 1;
        const size_t ri = 2 * idx + 2;
        const bool is_leaf = (li >= n && ri >= n);
        HeapRole role = (idx == 0) ? HeapRole::ExtremumRoot
                                   : (is_leaf ? HeapRole::Leaf : HeapRole::Internal);

        LayoutNode<NodePtr> entry;
        entry.id = my_id;
        entry.payload = &vec[idx];
        entry.role = role;
        entry.depth = depth;
        entry.parent_id = parent_id;
        draft.nodes.push_back(std::move(entry));

        if (li < n) {
            TX lid = self(self, li, depth + 1, my_id);
            draft.nodes[static_cast<size_t>(my_id)].left_id = lid;
        }
        if (ri < n) {
            TX rid = self(self, ri, depth + 1, my_id);
            draft.nodes[static_cast<size_t>(my_id)].right_id = rid;
        }
        return my_id;
    };

    extract(extract, 0, 0, -1);

    for (const auto& item : draft.nodes) {
        if (item.left_id != -1)  draft.edges.push_back(VisualEdge{item.id, item.left_id});
        if (item.right_id != -1) draft.edges.push_back(VisualEdge{item.id, item.right_id});
    }
    return draft;
}

/**
 * @class VerticalHeapLayout
 * @brief Proyecta un `BaseHeap` verticalmente como árbol binario completo usando contornos dinámicos.
 */
template <typename Formatter = DefaultNodeFormatter>
class VerticalHeapLayout : public HeapLayoutBase<VerticalHeapLayout<Formatter>, Formatter> {
    friend class BaseLayout<VerticalHeapLayout<Formatter>, Formatter>;

public:
    using Role = HeapRole;
    using Base = HeapLayoutBase<VerticalHeapLayout<Formatter>, Formatter>;
    using Base::m_cell_width;

    explicit VerticalHeapLayout(TX cell_w = 3, bool is_directed = false)
        : Base(is_directed, cell_w) {}
    explicit VerticalHeapLayout(Formatter f, TX cell_w = 3, bool is_directed = false)
        : Base(std::move(f), is_directed, cell_w) {}

protected:
    template <typename Draft>
    void compute_coordinates_impl(Draft& draft) const {
        auto& nodes = draft.nodes;
        if (nodes.empty()) return;

        for (auto& n : nodes) n.y = n.depth * m_cell_width;
        layout_binary_contours(nodes, 0, m_cell_width, [](auto&, auto& node, TX label_len, SubtreeLayout& res) {
            node.x = 0;
            res.node_ids.push_back(node.id);
            res.contours.push_back({0, label_len});
        });
    }
};

template <typename F>
requires (!std::is_integral_v<std::decay_t<F>> && !std::is_same_v<std::decay_t<F>, bool>)
VerticalHeapLayout(F) -> VerticalHeapLayout<std::decay_t<F>>;

template <typename F>
requires (!std::is_integral_v<std::decay_t<F>> && !std::is_same_v<std::decay_t<F>, bool>)
VerticalHeapLayout(F, TX, bool = false) -> VerticalHeapLayout<std::decay_t<F>>;

/**
 * @class HorizontalHeapLayout
 * @brief Proyecta un `BaseHeap` de izquierda a derecha usando la misma disposición In-Order que `HorizontalTreeLayout`.
 */
template <typename Formatter = DefaultNodeFormatter>
class HorizontalHeapLayout : public HeapLayoutBase<HorizontalHeapLayout<Formatter>, Formatter> {
    friend class BaseLayout<HorizontalHeapLayout<Formatter>, Formatter>;

public:
    using Role = HeapRole;
    using Base = HeapLayoutBase<HorizontalHeapLayout<Formatter>, Formatter>;

    explicit HorizontalHeapLayout(bool is_directed = true) : Base(is_directed) {}
    explicit HorizontalHeapLayout(Formatter f, bool is_directed = true) : Base(std::move(f), is_directed) {}

protected:
    template <typename Draft>
    void compute_coordinates_impl(Draft& draft) const {
        auto& nodes = draft.nodes;
        TX max_depth = draft.max_depth;
        if (nodes.empty()) return;

        TX current_row = 0;
        auto assign_in_order_y = [&](auto& self, TX id) -> void {
            if (id == -1) return;
            auto* n = find_node(nodes, id);
            if (!n) return;
            self(self, n->left_id);
            n->y = current_row++;
            self(self, n->right_id);
        };
        assign_in_order_y(assign_in_order_y, 0);

        auto center_parents = [&](auto& self, TX id) -> void {
            if (id == -1) return;
            auto* n = find_node(nodes, id);
            if (!n) return;
            self(self, n->left_id);
            self(self, n->right_id);
            if (n->left_id != -1 && n->right_id != -1) {
                auto* l = find_node(nodes, n->left_id);
                auto* r = find_node(nodes, n->right_id);
                if (l && r) {
                    TX mid = (l->y + r->y) / 2;
                    if (mid > l->y && mid < r->y) n->y = mid;
                }
            }
        };
        center_parents(center_parents, 0);

        std::vector<TX> level_x(static_cast<size_t>(max_depth) + 1, 0);
        for (TX d = 0; d < max_depth; ++d) {
            TX max_span = 0;
            for (const auto& p : nodes) {
                if (p.depth != d) continue;
                for (TX cid : {p.left_id, p.right_id}) {
                    if (cid == -1) continue;
                    if (const auto* c = find_node(nodes, cid)) {
                        TX dy = std::abs(c->y - p.y);
                        TX span = static_cast<TX>(visible_length(p.label)) + dy + (this->m_directed ? 2 : 1);
                        if (span > max_span) max_span = span;
                    }
                }
            }
            if (max_span == 0) max_span = 4;
            level_x[static_cast<size_t>(d) + 1] = level_x[static_cast<size_t>(d)] + max_span;
        }

        for (auto& item : nodes) {
            item.x = level_x[static_cast<size_t>(item.depth)];
        }
    }
};

template <typename F>
requires (!std::is_integral_v<std::decay_t<F>> && !std::is_same_v<std::decay_t<F>, bool>)
HorizontalHeapLayout(F) -> HorizontalHeapLayout<std::decay_t<F>>;

template <typename F>
requires (!std::is_integral_v<std::decay_t<F>> && !std::is_same_v<std::decay_t<F>, bool>)
HorizontalHeapLayout(F, bool) -> HorizontalHeapLayout<std::decay_t<F>>;

#endif // __LAYOUTS_HEAP_LAYOUT_H__
