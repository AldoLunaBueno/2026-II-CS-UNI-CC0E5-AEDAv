/**
 * @file linear_list_layout.h
 * @ingroup layouts
 * @brief Layout 2D CRTP para listas enlazadas lineales simples, dobles y vista desenrollada de circulares.
 */

#ifndef __LAYOUTS_LINEAR_LIST_LAYOUT_H__
#define __LAYOUTS_LINEAR_LIST_LAYOUT_H__

#include "base_layout.h"
#include <algorithm>
#include <sstream>
#include <string>
#include <type_traits>
#include <vector>

/** @brief Roles semánticos para nodos de listas enlazadas lineales. */
enum class LinearListRole { Head, Node, Tail, NullSentinel };

/** @brief Descriptor de nodo o centinela para `LinearListLayout`. */
template <typename T>
struct LinearListSlot {
    size_t index = 0;
    T value{};
    Ref ref = 0;
    bool is_sentinel = false;
    std::string sentinel_label;

    const T& getValue() const { return value; }
    Ref getRef() const { return ref; }
    size_t getIndex() const { return index; }
    bool isSentinel() const { return is_sentinel; }
};

/** @brief Formateador por defecto para `LinearListLayout`. */
struct DefaultLinearListFormatter {
    template <typename Slot>
    std::string operator()(const Slot& slot, LinearListRole role) const {
        if (role == LinearListRole::NullSentinel || slot.is_sentinel) {
            return slot.sentinel_label.empty() ? "∅" : slot.sentinel_label;
        }
        std::ostringstream oss;
        oss << "[" << slot.value << "]";
        return oss.str();
    }
};

/**
 * @class LinearListLayout
 * @brief Proyecta listas simplemente/doblemente enlazadas en orientación horizontal o vertical.
 * @tparam Formatter Functor de formateo `(const LinearListSlot<T>&, LinearListRole)`.
 */
template <typename Formatter = DefaultLinearListFormatter>
class LinearListLayout : public BaseLayout<LinearListLayout<Formatter>, Formatter> {
    friend class BaseLayout<LinearListLayout<Formatter>, Formatter>;

    bool m_horizontal = true;
    bool m_doubly_linked = false;
    bool m_circular_hint = false;

public:
    using Role = LinearListRole;
    using Base = BaseLayout<LinearListLayout<Formatter>, Formatter>;

    explicit LinearListLayout(bool horizontal = true, bool doubly_linked = false, bool circular_hint = false)
        : Base(!doubly_linked),
          m_horizontal(horizontal),
          m_doubly_linked(doubly_linked),
          m_circular_hint(circular_hint) {}

    explicit LinearListLayout(Formatter f, bool horizontal = true, bool doubly_linked = false, bool circular_hint = false)
        : Base(std::move(f), !doubly_linked),
          m_horizontal(horizontal),
          m_doubly_linked(doubly_linked),
          m_circular_hint(circular_hint) {}

protected:
    template <typename Container>
    auto extract_topology_impl(const Container& list) const;

    template <typename Draft>
    void compute_coordinates_impl(Draft& draft) const;
};

template <typename Formatter>
template <typename Container>
auto LinearListLayout<Formatter>::extract_topology_impl(const Container& list) const {
    using ValueT = typename Container::value_type;
    using SlotT  = LinearListSlot<ValueT>;
    using NodeT  = DraftNode<SlotT, LinearListRole>;
    using Draft  = LayoutDraft<NodeT>;

    Draft draft;
    draft.margin_w = 2;

    std::vector<SlotT> raw_items;
    size_t idx = 0;
    for (const auto& item : list) {
        raw_items.push_back(SlotT{idx++, item.getValue(), item.getRef(), false, ""});
    }

    TX next_id = 0;
    if (m_doubly_linked && !raw_items.empty()) {
        NodeT left_sentinel;
        left_sentinel.id = next_id++;
        left_sentinel.payload = SlotT{0, ValueT{}, 0, true, m_circular_hint ? "↺Tail" : "∅"};
        left_sentinel.role = LinearListRole::NullSentinel;
        draft.nodes.push_back(std::move(left_sentinel));
    }

    for (size_t i = 0; i < raw_items.size(); ++i) {
        LinearListRole role = LinearListRole::Node;
        if (i == 0) role = LinearListRole::Head;
        else if (i + 1 == raw_items.size()) role = LinearListRole::Tail;

        NodeT entry;
        entry.id = next_id++;
        entry.payload = raw_items[i];
        entry.role = role;
        draft.nodes.push_back(std::move(entry));
    }

    if (!raw_items.empty()) {
        NodeT right_sentinel;
        right_sentinel.id = next_id++;
        right_sentinel.payload = SlotT{raw_items.size(), ValueT{}, 0, true, m_circular_hint ? "↺Head" : "∅"};
        right_sentinel.role = LinearListRole::NullSentinel;
        draft.nodes.push_back(std::move(right_sentinel));
    }

    const size_t N = draft.nodes.size();
    for (size_t i = 0; i + 1 < N; ++i) {
        EdgeKind ek = (m_horizontal && m_doubly_linked) ? EdgeKind::LeafLink : EdgeKind::Tree;
        draft.edges.push_back(VisualEdge{draft.nodes[i].id, draft.nodes[i + 1].id, ek});
    }
    return draft;
}

template <typename Formatter>
template <typename Draft>
void LinearListLayout<Formatter>::compute_coordinates_impl(Draft& draft) const {
    auto& nodes = draft.nodes;
    if (nodes.empty()) return;

    if (m_horizontal) {
        draft.routing = m_doubly_linked ? EdgeRouting::OrthogonalVertical : EdgeRouting::Diagonal;
        const TX gap = m_doubly_linked ? 5 : 4;
        TX cur_x = 0;
        for (auto& n : nodes) {
            n.x = cur_x;
            n.y = 0;
            cur_x += static_cast<TX>(visible_length(n.label)) + gap;
        }
        return;
    }

    draft.routing = EdgeRouting::Diagonal;
    TX max_w = 1;
    for (const auto& n : nodes) {
        max_w = std::max(max_w, static_cast<TX>(visible_length(n.label)));
    }
    const TX center_col = max_w / 2;
    TX cur_y = 0;
    for (auto& n : nodes) {
        TX len = static_cast<TX>(visible_length(n.label));
        n.x = std::max<TX>(0, center_col - len / 2);
        n.y = cur_y;
        cur_y += 2;
    }
}

template <typename F>
requires (!std::is_integral_v<std::decay_t<F>> && !std::is_same_v<std::decay_t<F>, bool>)
LinearListLayout(F) -> LinearListLayout<std::decay_t<F>>;

template <typename F>
requires (!std::is_integral_v<std::decay_t<F>> && !std::is_same_v<std::decay_t<F>, bool>)
LinearListLayout(F, bool, bool = false, bool = false) -> LinearListLayout<std::decay_t<F>>;

#endif // __LAYOUTS_LINEAR_LIST_LAYOUT_H__
