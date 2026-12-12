/**
 * @file vector_layout.h
 * @ingroup layouts
 * @brief Layout 2D CRTP para contenedores secuenciales contiguos (`VectorLayout`) y roles `VectorRole`.
 */

#ifndef __LAYOUTS_VECTOR_LAYOUT_H__
#define __LAYOUTS_VECTOR_LAYOUT_H__

#include "base_layout.h"
#include <algorithm>
#include <sstream>
#include <string>
#include <type_traits>
#include <vector>

/** @brief Roles semánticos para ranuras de un `Vector`. */
enum class VectorRole { Front, Element, Back, SpareCapacity };

/** @brief Descriptor de ranura indexada extraído de `BaseVector` (incluye capacidad libre opcional). */
template <typename T>
struct VectorSlot {
    size_t index = 0;
    T value{};
    Ref ref = 0;
    bool is_spare = false;

    const T& getValue() const { return value; }
    Ref getRef() const { return ref; }
    size_t getIndex() const { return index; }
    bool isSpare() const { return is_spare; }
};

/** @brief Formateador por defecto para `VectorLayout`: `[idx:val]` en horizontal o `[idx] val` en vertical. */
struct DefaultVectorFormatter {
    bool show_indices = true;

    template <typename Slot>
    std::string operator()(const Slot& slot, VectorRole role) const {
        std::ostringstream oss;
        if (role == VectorRole::SpareCapacity) {
            if (show_indices) oss << "[" << slot.index << ":·]";
            else oss << "[·]";
            return oss.str();
        }
        if (show_indices) oss << "[" << slot.index << ":" << slot.value << "]";
        else oss << "[" << slot.value << "]";
        return oss.str();
    }
};

/**
 * @class VectorLayout
 * @brief Proyecta un `BaseVector` en celdas contiguas horizontales (con ranuras de capacidad) o tabla vertical.
 * @tparam Formatter Functor de formateo `(const VectorSlot<T>&, VectorRole)`.
 */
template <typename Formatter = DefaultVectorFormatter>
class VectorLayout : public BaseLayout<VectorLayout<Formatter>, Formatter> {
    friend class BaseLayout<VectorLayout<Formatter>, Formatter>;

    bool m_horizontal = true;
    bool m_show_capacity = true;
    static constexpr size_t kMaxSpareShown = 8;

public:
    using Role = VectorRole;
    using Base = BaseLayout<VectorLayout<Formatter>, Formatter>;

    explicit VectorLayout(bool horizontal = true, bool show_capacity = true)
        : Base(false), m_horizontal(horizontal), m_show_capacity(show_capacity) {}

    explicit VectorLayout(Formatter f, bool horizontal = true, bool show_capacity = true)
        : Base(std::move(f), false), m_horizontal(horizontal), m_show_capacity(show_capacity) {}

protected:
    template <typename Container>
    auto extract_topology_impl(const Container& vec) const;

    template <typename Draft>
    void compute_coordinates_impl(Draft& draft) const;
};

template <typename Formatter>
template <typename Container>
auto VectorLayout<Formatter>::extract_topology_impl(const Container& vec) const {
    using ValueT = typename Container::value_type;
    using SlotT  = VectorSlot<ValueT>;
    using NodeT  = DraftNode<SlotT, VectorRole>;
    using Draft  = LayoutDraft<NodeT>;

    Draft draft;
    draft.margin_w = 2;

    const size_t n = vec.size();
    TX next_id = 0;
    for (size_t i = 0; i < n; ++i) {
        const auto& item = vec[i];
        VectorRole role = VectorRole::Element;
        if (i == 0) role = VectorRole::Front;
        else if (i + 1 == n) role = VectorRole::Back;

        NodeT entry;
        entry.id = next_id++;
        entry.payload = SlotT{i, item.getValue(), item.getRef(), false};
        entry.role = role;
        draft.nodes.push_back(std::move(entry));
    }

    if (m_show_capacity) {
        const size_t cap = vec.capacity();
        const size_t spare = (cap > n) ? std::min(cap - n, kMaxSpareShown) : 0;
        for (size_t s = 0; s < spare; ++s) {
            NodeT entry;
            entry.id = next_id++;
            entry.payload = SlotT{n + s, ValueT{}, 0, true};
            entry.role = VectorRole::SpareCapacity;
            draft.nodes.push_back(std::move(entry));
        }
    }

    return draft;
}

template <typename Formatter>
template <typename Draft>
void VectorLayout<Formatter>::compute_coordinates_impl(Draft& draft) const {
    auto& nodes = draft.nodes;
    if (nodes.empty()) return;

    if (m_horizontal) {
        TX cur_x = 0;
        for (auto& n : nodes) {
            n.x = cur_x;
            n.y = 0;
            cur_x += static_cast<TX>(visible_length(n.label)) + 1;
        }
        return;
    }

    TX cur_y = 0;
    for (auto& n : nodes) {
        n.x = 0;
        n.y = cur_y++;
    }
}

template <typename F>
requires (!std::is_integral_v<std::decay_t<F>> && !std::is_same_v<std::decay_t<F>, bool>)
VectorLayout(F) -> VectorLayout<std::decay_t<F>>;

template <typename F>
requires (!std::is_integral_v<std::decay_t<F>> && !std::is_same_v<std::decay_t<F>, bool>)
VectorLayout(F, bool, bool = true) -> VectorLayout<std::decay_t<F>>;

#endif // __LAYOUTS_VECTOR_LAYOUT_H__
