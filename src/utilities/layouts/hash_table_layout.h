/**
 * @file hash_table_layout.h
 * @ingroup layouts
 * @brief Layout 2D CRTP para proyectar entradas clave-valor de `BaseHashTable` en formato tabular `[clave] ──► valor`.
 */

#ifndef __LAYOUTS_HASH_TABLE_LAYOUT_H__
#define __LAYOUTS_HASH_TABLE_LAYOUT_H__

#include "base_layout.h"
#include <algorithm>
#include <sstream>
#include <string>
#include <type_traits>

/** @brief Roles semánticos para nodos de la vista asociativa de `HashTable`. */
enum class HashTableRole { KeySlot, ValueSlot };

/** @brief Descriptor de celda (clave o valor) para `HashTableLayout`. */
struct HashTableCell {
    size_t row = 0;
    std::string key_str;
    std::string val_str;
};

/** @brief Formateador por defecto para `HashTableLayout`. */
struct DefaultHashTableFormatter {
    std::string operator()(const HashTableCell& cell, HashTableRole role) const {
        if (role == HashTableRole::KeySlot) return "[" + cell.key_str + "]";
        return "(" + cell.val_str + ")";
    }
};

/**
 * @class HashTableLayout
 * @brief Proyecta un `BaseHashTable` como pares alineados `[clave] ──► (valor)`.
 * @tparam Formatter Functor de formateo `(const HashTableCell&, HashTableRole)`.
 */
template <typename Formatter = DefaultHashTableFormatter>
class HashTableLayout : public BaseLayout<HashTableLayout<Formatter>, Formatter> {
    friend class BaseLayout<HashTableLayout<Formatter>, Formatter>;

    template <typename V>
    static std::string elemToStr(const V& v) {
        std::ostringstream oss;
        oss << v;
        return oss.str();
    }

public:
    using Role = HashTableRole;
    using Base = BaseLayout<HashTableLayout<Formatter>, Formatter>;

    explicit HashTableLayout(bool is_directed = true) : Base(is_directed) {}
    explicit HashTableLayout(Formatter f, bool is_directed = true) : Base(std::move(f), is_directed) {}

protected:
    template <typename Table>
    auto extract_topology_impl(const Table& table) const;

    template <typename Draft>
    void compute_coordinates_impl(Draft& draft) const;
};

template <typename Formatter>
template <typename Table>
auto HashTableLayout<Formatter>::extract_topology_impl(const Table& table) const {
    using NodeT = DraftNode<HashTableCell, HashTableRole>;
    using Draft = LayoutDraft<NodeT>;

    Draft draft;
    draft.margin_w = 2;

    TX next_id = 0;
    size_t row = 0;
    for (const auto& node : table) {
        const auto& entry = node.getValue();
        HashTableCell cell{row++, elemToStr(entry.getKey()), elemToStr(entry.getValue())};

        NodeT key_node;
        key_node.id = next_id++;
        key_node.payload = cell;
        key_node.role = HashTableRole::KeySlot;

        NodeT val_node;
        val_node.id = next_id++;
        val_node.payload = cell;
        val_node.role = HashTableRole::ValueSlot;

        draft.edges.push_back(VisualEdge{key_node.id, val_node.id, EdgeKind::Tree});
        draft.nodes.push_back(std::move(key_node));
        draft.nodes.push_back(std::move(val_node));
    }

    return draft;
}

template <typename Formatter>
template <typename Draft>
void HashTableLayout<Formatter>::compute_coordinates_impl(Draft& draft) const {
    auto& nodes = draft.nodes;
    if (nodes.empty()) return;

    TX max_key_w = 1;
    for (const auto& n : nodes) {
        if (n.role == HashTableRole::KeySlot) {
            max_key_w = std::max(max_key_w, static_cast<TX>(visible_length(n.label)));
        }
    }

    const TX val_x = max_key_w + 5;
    for (auto& n : nodes) {
        n.y = static_cast<TX>(n.payload.row);
        n.x = (n.role == HashTableRole::KeySlot) ? 0 : val_x;
    }
}

template <typename F>
requires (!std::is_integral_v<std::decay_t<F>> && !std::is_same_v<std::decay_t<F>, bool>)
HashTableLayout(F) -> HashTableLayout<std::decay_t<F>>;

template <typename F>
requires (!std::is_integral_v<std::decay_t<F>> && !std::is_same_v<std::decay_t<F>, bool>)
HashTableLayout(F, bool) -> HashTableLayout<std::decay_t<F>>;

#endif // __LAYOUTS_HASH_TABLE_LAYOUT_H__
