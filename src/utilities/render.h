/**
 * @file render.h
 * @ingroup visualization
 * @brief Subsistema de rasterizado 2D en consola (`gotoxy`, `ConsoleGraphRenderer`) para `VisualGraph`.
 */

#ifndef __RENDER_H__
#define __RENDER_H__

#include <iostream>
#include <vector>
#include <string>
#include <algorithm>
#include <cmath>
#include "../types.h"
#include "ansi_metrics.h"
#include "gotoxy.h"
#include "layouts/visual_graph.h"


/**
 * @class GraphRenderer
 * @brief Interfaz abstracta para renderizadores de `VisualGraph`.
 *
 * @image html render_pipeline.svg "Pipeline de renderizado ASCII: Contenedor -> Layout -> VisualGraph -> ConsoleGraphRenderer"
 */
class GraphRenderer {
public:
    virtual ~GraphRenderer() = default;
    /** @brief Renderiza `graph` hacia un flujo de salida. */
    virtual std::ostream& render(const VisualGraph&) = 0;
};

/** @brief Placeholder para futuro renderizador vectorial 2D en SVG. */
class SvgGraphRenderer : public GraphRenderer {};

/** @brief Conjunto de glifos UTF-8/ASCII utilizados por `ConsoleGraphRenderer` para trazar aristas. */
struct ConsoleGlyphs {
    std::string h_dash            = "─";
    std::string v_bar             = "│";
    std::string corner_down_right = "╭"; // ╭
    std::string corner_down_left  = "╮"; // ╮
    std::string corner_up_right   = "╰"; // ╰
    std::string corner_up_left    = "╯"; // ╯
    std::string diag_up           = "╱"; // ╱
    std::string diag_down         = "╲"; // ╲
    std::string arrow             = "►"; // ►
    std::string arrow_left        = "◄"; // ◄
    std::string t_down            = "┬"; // ┬
    std::string t_up              = "┴"; // ┴
    std::string t_right           = "├"; // ├
    std::string t_left            = "┤"; // ┤
    std::string cross             = "┼"; // ┼
};

/** @brief Estilos de trazo de línea para el renderizador de consola. */
enum class ConsoleLineStyle {
    Rounded,       /**< Esquinas curvas/codos UTF-8 (`╭ ╮ ╰ ╯`) con diagonales continuas (`╱ ╲`) y flechas (`►`). */
    Sharp,         /**< Esquinas rectas UTF-8 (`┌ ┐ └ ┘`) con diagonales continuas (`╱ ╲`) y flechas (`►`). */
    DivisionSlash, /**< Usa `U+2215 (∕)` y `U+2216 (∖)` en las uniones. */
    Ascii          /**< ASCII clásico (`-`, `/`, `\`, `>`, `+`). */
};

/** @brief Construye el conjunto de glifos correspondiente a `style`. */
inline ConsoleGlyphs make_console_glyphs(ConsoleLineStyle style) {
    ConsoleGlyphs g;
    if (style == ConsoleLineStyle::Sharp) {
        g.corner_down_right = "┌";
        g.corner_down_left  = "┐";
        g.corner_up_right   = "└";
        g.corner_up_left    = "┘";
    } else if (style == ConsoleLineStyle::DivisionSlash) {
        g.corner_down_right = g.corner_up_left  = g.diag_up   = "∕";
        g.corner_down_left  = g.corner_up_right = g.diag_down = "∖";
    } else if (style == ConsoleLineStyle::Ascii) {
        g.h_dash = "-"; g.v_bar = "|"; g.arrow = ">"; g.arrow_left = "<";
        g.corner_down_right = g.corner_up_left  = g.diag_up   = "/";
        g.corner_down_left  = g.corner_up_right = g.diag_down = "\\";
        g.t_down = g.t_up = g.t_right = g.t_left = g.cross = "+";
    }
    return g;
}

/**
 * @brief Traza aristas ortogonales multicamino (`OrthogonalVertical` u `OrthogonalHorizontal`) y enlaces entre hojas (`EdgeKind::LeafLink`).
 */
template <typename PutFn>
inline void draw_orthogonal_edges(const VisualGraph& graph,
                                  const std::vector<VisualNode>& node_list,
                                  const ConsoleGlyphs& glyphs,
                                  PutFn&& put_fn) {
    auto find_vnode = [&](TX id) -> const VisualNode* {
        for (const auto& n : node_list) {
            if (n.id == id) return &n;
        }
        return nullptr;
    };

    const bool is_ascii = (glyphs.h_dash == "-");

    // Agrupar hijos por padre preservando el orden de inserción
    struct ParentGroup {
        TX parent_id;
        std::vector<const VisualNode*> children;
    };
    std::vector<ParentGroup> groups;
    auto add_child = [&](TX pid, const VisualNode* child) {
        for (auto& g : groups) {
            if (g.parent_id == pid) {
                g.children.push_back(child);
                return;
            }
        }
        groups.push_back(ParentGroup{pid, {child}});
    };

    std::vector<std::pair<const VisualNode*, const VisualNode*>> leaf_links;
    for (const auto& item_e : graph.edges) {
        const auto& e = item_e.getValue();
        const auto* from_n = find_vnode(e.from_id);
        const auto* to_n   = find_vnode(e.to_id);
        if (!from_n || !to_n) continue;
        if (e.kind == EdgeKind::LeafLink) {
            leaf_links.emplace_back(from_n, to_n);
        } else {
            add_child(e.from_id, to_n);
        }
    }

    if (graph.routing == EdgeRouting::OrthogonalVertical) {
        for (const auto& g : groups) {
            const auto* parent = find_vnode(g.parent_id);
            if (!parent || g.children.empty()) continue;

            TX p_col   = parent->x + static_cast<TX>(visible_length(parent->label)) / 2;
            TX bus_y   = parent->y + 1;
            TX min_col = p_col;
            TX max_col = p_col;

            std::vector<TX> c_cols;
            c_cols.reserve(g.children.size());
            for (const auto* c : g.children) {
                TX c_col = c->x + static_cast<TX>(visible_length(c->label)) / 2;
                c_cols.push_back(c_col);
                if (c_col < min_col) min_col = c_col;
                if (c_col > max_col) max_col = c_col;
            }

            for (TX x = min_col; x <= max_col; ++x) {
                bool up    = (x == p_col);
                bool down  = (std::find(c_cols.begin(), c_cols.end(), x) != c_cols.end());
                bool left  = (x > min_col);
                bool right = (x < max_col);

                int mask = (up ? 8 : 0) | (down ? 4 : 0) | (left ? 2 : 0) | (right ? 1 : 0);
                std::string sym = glyphs.h_dash;
                if (mask == 12) {
                    sym = glyphs.v_bar;
                } else if (mask == 3) {
                    sym = glyphs.h_dash;
                } else if (is_ascii) {
                    sym = "+";
                } else {
                    switch (mask) {
                        case 15: sym = glyphs.cross;             break;
                        case 13: sym = glyphs.t_right;           break;
                        case 14: sym = glyphs.t_left;            break;
                        case 11: sym = glyphs.t_up;              break;
                        case 9:  sym = glyphs.corner_up_right;   break;
                        case 10: sym = glyphs.corner_up_left;    break;
                        case 7:  sym = glyphs.t_down;            break;
                        case 5:  sym = glyphs.corner_down_right; break;
                        case 6:  sym = glyphs.corner_down_left;  break;
                        default: sym = glyphs.v_bar;             break;
                    }
                }
                put_fn(x, bus_y, sym);
            }

            for (size_t i = 0; i < g.children.size(); ++i) {
                TX c_col = c_cols[i];
                for (TX y = bus_y + 1; y < g.children[i]->y; ++y) {
                    put_fn(c_col, y, glyphs.v_bar);
                }
            }
        }

        for (auto [u, v] : leaf_links) {
            if (u->y != v->y) continue;
            const auto* left_n  = (u->x <= v->x) ? u : v;
            const auto* right_n = (u->x <= v->x) ? v : u;
            TX start_x = left_n->x + static_cast<TX>(visible_length(left_n->label));
            TX end_x   = right_n->x - 1;
            TX gap     = end_x - start_x + 1;
            if (gap <= 0) continue;

            if (gap >= 5) {
                ++start_x;
                --end_x;
            }
            if (start_x == end_x) {
                put_fn(start_x, u->y, glyphs.h_dash);
            } else {
                put_fn(start_x, u->y, glyphs.arrow_left);
                for (TX x = start_x + 1; x < end_x; ++x) {
                    put_fn(x, u->y, glyphs.h_dash);
                }
                put_fn(end_x, u->y, glyphs.arrow);
            }
        }
        return;
    }

    // EdgeRouting::OrthogonalHorizontal
    for (auto& g : groups) {
        const auto* parent = find_vnode(g.parent_id);
        if (!parent || g.children.empty()) continue;

        std::sort(g.children.begin(), g.children.end(),
                  [](const VisualNode* a, const VisualNode* b) { return a->y < b->y; });

        TX trunk_x = parent->x;
        TX last_y  = g.children.back()->y;
        for (TX y = parent->y + 1; y < last_y; ++y) {
            put_fn(trunk_x, y, glyphs.v_bar);
        }

        for (size_t i = 0; i < g.children.size(); ++i) {
            const auto* c = g.children[i];
            bool is_last  = (i + 1 == g.children.size());
            std::string junc = is_ascii ? "+" : (is_last ? glyphs.corner_up_right : glyphs.t_right);
            put_fn(trunk_x, c->y, junc);

            TX h_end = (c->x - trunk_x >= 3) ? (c->x - 2) : (c->x - 1);
            for (TX x = trunk_x + 1; x <= h_end; ++x) {
                put_fn(x, c->y, glyphs.h_dash);
            }
        }
    }

    if (!leaf_links.empty()) {
        std::vector<const VisualNode*> chain_leaves;
        auto add_leaf = [&](const VisualNode* n) {
            if (std::find(chain_leaves.begin(), chain_leaves.end(), n) == chain_leaves.end()) {
                chain_leaves.push_back(n);
            }
        };
        for (auto [u, v] : leaf_links) {
            add_leaf(u);
            add_leaf(v);
        }
        std::sort(chain_leaves.begin(), chain_leaves.end(),
                  [](const VisualNode* a, const VisualNode* b) { return a->y < b->y; });

        if (chain_leaves.size() >= 2) {
            TX max_right = 0;
            for (const auto& n : node_list) {
                TX r = n.x + static_cast<TX>(visible_length(n.label));
                if (r > max_right) max_right = r;
            }
            TX rail_x = max_right + 3;

            for (TX y = chain_leaves.front()->y + 1; y < chain_leaves.back()->y; ++y) {
                put_fn(rail_x, y, glyphs.v_bar);
            }

            for (size_t i = 0; i < chain_leaves.size(); ++i) {
                const auto* l = chain_leaves[i];
                TX l_end      = l->x + static_cast<TX>(visible_length(l->label));
                put_fn(l_end + 1, l->y, glyphs.arrow_left);
                for (TX x = l_end + 2; x < rail_x; ++x) {
                    put_fn(x, l->y, glyphs.h_dash);
                }
                std::string cap = is_ascii ? "+"
                                : (i == 0) ? glyphs.corner_down_left
                                : (i + 1 == chain_leaves.size()) ? glyphs.corner_up_left
                                                                 : glyphs.t_left;
                put_fn(rail_x, l->y, cap);
            }
        }
    }
}

/**
 * @class ConsoleGraphRenderer
 * @brief Renderizador concreto que dibuja un `VisualGraph` directamente en consola usando `gotoxy`.
 */
class ConsoleGraphRenderer : public GraphRenderer {
    std::ostream& m_os;
    ConsoleLineStyle m_style;

    void put_at(TX x, TX y, const std::string& glyph) {
        if (x < 0 || y < 0 || glyph.empty()) return;
        gotoxy(m_os, x, y);
        m_os << glyph;
    }

    void draw_edge(TX x1, TX y1, TX len1,
                   TX x2, TX y2, TX len2,
                   bool horizontal_at_from,
                   const ConsoleGlyphs& glyphs,
                   bool directed = false) {
        // Caso 1: Conexión horizontal pura
        if (y1 == y2) {
            TX start_x = (x1 < x2) ? (x1 + len1) : (x2 + len2);
            TX end_x   = (x1 < x2) ? (x2 - 1) : (x1 - 1);
            for (TX x = start_x; x <= end_x; ++x) {
                bool is_arrow = directed && ((x1 < x2 && x == end_x) || (x2 < x1 && x == start_x));
                put_at(x, y1, is_arrow ? glyphs.arrow : glyphs.h_dash);
            }
            return;
        }

        // Caso 2: Conexión vertical pura (mismo centro o mismo origen X)
        TX col1 = x1 + len1 / 2;
        TX col2 = x2 + len2 / 2;
        if (col1 == col2 || x1 == x2) {
            TX y_start = std::min(y1, y2) + 1;
            TX y_end   = std::max(y1, y2) - 1;
            TX col     = (col1 == col2) ? col1 : (x1 + len1 / 2);
            for (TX y = y_start; y <= y_end; ++y) put_at(col, y, glyphs.v_bar);
            return;
        }

        // Caso 3: Combinación horizontal y diagonal a 45°
        TX h_x   = horizontal_at_from ? x1 : x2;
        TX h_y   = horizontal_at_from ? y1 : y2;
        TX h_len = horizontal_at_from ? len1 : len2;

        TX d_x   = horizontal_at_from ? x2 : x1;
        TX d_y   = horizontal_at_from ? y2 : y1;
        TX d_len = horizontal_at_from ? len2 : len1;

        TX diff_y = std::abs(d_y - h_y);
        TX step_x = (d_x > h_x) ? 1 : -1;
        TX step_y = (d_y > h_y) ? 1 : -1;
        TX corner_x = (step_x > 0) ? (d_x - diff_y) : (d_x + d_len + diff_y - 1);

        if (step_x > 0) {
            TX start_x = h_x + h_len;
            if (corner_x >= start_x) {
                for (TX x = start_x; x < corner_x; ++x) put_at(x, h_y, glyphs.h_dash);
                put_at(corner_x, h_y, (step_y > 0) ? glyphs.corner_down_left : glyphs.corner_up_left);
            }
        } else {
            TX end_x = h_x - 1;
            if (corner_x <= end_x) {
                put_at(corner_x, h_y, (step_y > 0) ? glyphs.corner_down_right : glyphs.corner_up_right);
                for (TX x = corner_x + 1; x <= end_x; ++x) {
                    bool is_arrow = (!horizontal_at_from && directed && x == end_x);
                    put_at(x, h_y, is_arrow ? glyphs.arrow : glyphs.h_dash);
                }
            }
        }

        const auto& diag_glyph = (step_x == step_y) ? glyphs.diag_down : glyphs.diag_up;
        for (TX i = 1; i < diff_y; ++i) {
            put_at(corner_x + i * step_x, h_y + i * step_y, diag_glyph);
        }
    }

public:
    explicit ConsoleGraphRenderer(std::ostream& os = std::cout, ConsoleLineStyle style = ConsoleLineStyle::Rounded)
        : m_os(os), m_style(style) {}

    ConsoleGlyphs getGlyphs() const {
        return make_console_glyphs(m_style);
    }

    std::ostream& render(const VisualGraph& graph) override {
        if (graph.nodes.empty()) return m_os;

        ConsoleGlyphs glyphs = getGlyphs();

        std::vector<VisualNode> node_list;
        node_list.reserve(graph.nodes.size());
        TX height = graph.height;
        for (const auto& item_n : graph.nodes) {
            const auto& node = item_n.getValue();
            node_list.push_back(node);
            if (node.y + 1 > height) height = node.y + 1;
        }
        if (height <= 0) return m_os;

        // Reservar espacio vertical en el flujo y guardar el origen (0, 0) del grafo
        gotoxy_origin(m_os, height);

        auto find_node = [&](TX id) -> const VisualNode* {
            for (const auto& node : node_list) {
                if (node.id == id) return &node;
            }
            return nullptr;
        };

        auto get_neighbors = [&](TX node_id) {
            std::vector<VisualNode> neighbors;
            for (const auto& item_e : graph.edges) {
                const auto& edge = item_e.getValue();
                TX other_id = (edge.from_id == node_id) ? edge.to_id :
                              (edge.to_id == node_id)   ? edge.from_id : -1;
                if (other_id != -1) {
                    if (const auto* n = find_node(other_id)) {
                        neighbors.push_back(*n);
                    }
                }
            }
            return neighbors;
        };

        auto is_valley = [](const VisualNode& n, const std::vector<VisualNode>& nbrs) {
            if (nbrs.size() < 2) return false;
            for (const auto& nbr : nbrs) if (nbr.y >= n.y) return false;
            return true;
        };

        // 1. Trazar aristas según estrategia de ruteo
        if (graph.routing != EdgeRouting::Diagonal) {
            draw_orthogonal_edges(graph, node_list, glyphs,
                                  [&](TX x, TX y, const std::string& g) { put_at(x, y, g); });
        } else {
            for (const auto& item_e : graph.edges) {
                const auto& edge = item_e.getValue();
                const auto* from_node = find_node(edge.from_id);
                const auto* to_node   = find_node(edge.to_id);
                if (!from_node || !to_node) continue;

                auto from_nbrs = get_neighbors(from_node->id);
                auto to_nbrs   = get_neighbors(to_node->id);

                bool horizontal_at_from = true;
                if (is_valley(*from_node, from_nbrs)) {
                    horizontal_at_from = true;
                } else if (is_valley(*to_node, to_nbrs)) {
                    horizontal_at_from = false;
                } else {
                    TX outgoing_right = 0;
                    for (const auto& item_other_e : graph.edges) {
                        const auto& other_e = item_other_e.getValue();
                        if (other_e.from_id == from_node->id) {
                            if (const auto* cand = find_node(other_e.to_id)) {
                                if (cand->x > from_node->x && cand->y != from_node->y) outgoing_right++;
                            }
                        }
                    }
                    horizontal_at_from = (outgoing_right >= 2) ? false : (from_node->y < to_node->y);
                }

                draw_edge(
                    from_node->x, from_node->y, static_cast<TX>(visible_length(from_node->label)),
                    to_node->x, to_node->y, static_cast<TX>(visible_length(to_node->label)),
                    horizontal_at_from, glyphs, graph.directed
                );
            }
        }

        // 2. Colocar las etiquetas de los nodos directamente en consola
        for (const auto& node : node_list) {
            put_at(node.x, node.y, node.label);
        }

        // Posicionar el cursor debajo del grafo para continuar el flujo normal
        gotoxy(m_os, 0, height);
        return m_os;
    }
};

#endif // __RENDER_H__
