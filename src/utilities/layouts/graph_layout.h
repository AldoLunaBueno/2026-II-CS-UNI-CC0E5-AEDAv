/**
 * @file graph_layout.h
 * @ingroup layouts
 * @brief Layout 2D CRTP (`GraphLayout`) y roles semánticos (`GraphNodeRole`) para renderizado en consola de `BaseGraph`.
 */

#ifndef __LAYOUTS_GRAPH_LAYOUT_H__
#define __LAYOUTS_GRAPH_LAYOUT_H__

#include <algorithm>
#include <cmath>
#include <sstream>
#include <string>
#include <type_traits>
#include <unordered_map>
#include <vector>
#include "base_layout.h"

/** @brief Roles semánticos de un vértice dentro del grafo (especialmente para trazas A*). */
enum class GraphNodeRole {
	Default,
	Start,
	Goal,
	ShortestPath,
	Visited,
	Frontier,
	Meeting
};

/** @brief Formateador por defecto para `GraphLayout`: imprime la clave del vértice entre corchetes `[clave]`. */
struct DefaultGraphFormatter {
	template <typename Node>
	std::string operator()(const Node& node) const {
		std::ostringstream oss;
		if constexpr (requires { node.getValue().getKey(); }) {
			oss << "[" << node.getValue().getKey() << "]";
		} else if constexpr (requires { node.getKey(); }) {
			oss << "[" << node.getKey() << "]";
		} else {
			oss << node;
		}
		return oss.str();
	}
};

/**
 * @class GraphLayout
 * @brief Proyecta un `BaseGraph` a un `VisualGraph` 2D para `ConsoleGraphRenderer` o `ClippedGraphRenderer`.
 *
 * Usa las coordenadas `(x, y)` de cada vértice si están pobladas, o una disposición elíptica
 * automática cuando todos los vértices están en el origen.
 *
 * @tparam Formatter Functor de formateo de nodos `(const Node&, GraphNodeRole)` o `(const Node&)`.
 */
template <typename Formatter = DefaultGraphFormatter>
class GraphLayout : public BaseLayout<GraphLayout<Formatter>, Formatter> {
public:
	using Role = GraphNodeRole;
	using Base = BaseLayout<GraphLayout<Formatter>, Formatter>;
	friend class BaseLayout<GraphLayout<Formatter>, Formatter>;

private:
	template <typename Payload>
	struct GraphDraftNode : DraftNode<Payload, GraphNodeRole> {
		double raw_x = 0.0;
		double raw_y = 0.0;
	};

	TX m_canvas_w = 56;
	TX m_canvas_h = 16;
	std::unordered_map<std::string, GraphNodeRole> m_roleByKey;

	template <typename K>
	static std::string keyToStr(const K& key) {
		std::ostringstream oss;
		oss << key;
		return oss.str();
	}

public:
	explicit GraphLayout(bool is_directed = true, TX canvas_w = 56, TX canvas_h = 16)
		: Base(is_directed), m_canvas_w(canvas_w), m_canvas_h(canvas_h) {}

	explicit GraphLayout(Formatter f, bool is_directed = true, TX canvas_w = 56, TX canvas_h = 16)
		: Base(std::move(f), is_directed), m_canvas_w(canvas_w), m_canvas_h(canvas_h) {}

	/** @brief Registra roles semánticos a partir de un `AStarResult` para colorear o etiquetar el grafo. */
	template <typename AStarRes>
	GraphLayout& highlightAStar(const AStarRes& res) {
		m_roleByKey.clear();
		for (size_t i = 0; i < res.openFrontier.size(); ++i) {
			m_roleByKey[keyToStr(res.openFrontier[i].getValue())] = GraphNodeRole::Frontier;
		}
		for (size_t i = 0; i < res.visitedOrder.size(); ++i) {
			m_roleByKey[keyToStr(res.visitedOrder[i].getValue())] = GraphNodeRole::Visited;
		}
		for (size_t i = 0; i < res.path.size(); ++i) {
			m_roleByKey[keyToStr(res.path[i].getValue())] = GraphNodeRole::ShortestPath;
		}
		if (res.meetingVertex.has_value()) {
			m_roleByKey[keyToStr(*res.meetingVertex)] = GraphNodeRole::Meeting;
		}
		if (res.path.size() > 0) {
			m_roleByKey[keyToStr(res.path[0].getValue())] = GraphNodeRole::Start;
			m_roleByKey[keyToStr(res.path[res.path.size() - 1].getValue())] = GraphNodeRole::Goal;
		}
		return *this;
	}

protected:
	template <typename GraphT>
	auto extract_topology_impl(const GraphT& graph) const;

	template <typename Draft>
	void compute_coordinates_impl(Draft& draft) const;
};

template <typename Formatter>
template <typename GraphT>
auto GraphLayout<Formatter>::extract_topology_impl(const GraphT& graph) const {
	using NodePtr = const std::decay_t<decltype(*graph.begin())>*;
	using NodeT   = GraphDraftNode<NodePtr>;
	using Draft   = LayoutDraft<NodeT>;

	Draft draft;
	draft.margin_w = 3;

	std::unordered_map<std::string, TX> keyToId;
	TX idx = 0;
	for (const auto& node : graph) {
		const auto& v = node.getValue();
		std::string ks = keyToStr(v.getKey());
		NodeT entry;
		entry.id      = idx;
		entry.payload = &node;
		entry.raw_x   = v.getPos().x;
		entry.raw_y   = v.getPos().y;
		if (auto it = m_roleByKey.find(ks); it != m_roleByKey.end()) {
			entry.role = it->second;
		} else {
			entry.role = GraphNodeRole::Default;
		}
		keyToId[ks] = idx;
		draft.nodes.push_back(std::move(entry));
		++idx;
	}

	for (const auto& node : graph) {
		const auto& v = node.getValue();
		const TX fromId = keyToId[keyToStr(v.getKey())];
		const auto& edges = v.outEdges();
		for (size_t i = 0; i < edges.size(); ++i) {
			const auto it = keyToId.find(keyToStr(edges[i].getValue().getTo()));
			if (it == keyToId.end()) continue;
			const TX toId = it->second;
			if constexpr (!GraphT::Directed) {
				if (fromId > toId) continue;
			}
			draft.edges.push_back(VisualEdge{fromId, toId, EdgeKind::Tree});
		}
	}

	return draft;
}

template <typename Formatter>
template <typename Draft>
void GraphLayout<Formatter>::compute_coordinates_impl(Draft& draft) const {
	auto& nodes = draft.nodes;
	const size_t N = nodes.size();
	if (N == 0) return;
	if (N == 1) {
		nodes[0].x = 0;
		nodes[0].y = 0;
		return;
	}

	double minX = nodes[0].raw_x, maxX = nodes[0].raw_x;
	double minY = nodes[0].raw_y, maxY = nodes[0].raw_y;
	for (const auto& n : nodes) {
		minX = std::min(minX, n.raw_x);
		maxX = std::max(maxX, n.raw_x);
		minY = std::min(minY, n.raw_y);
		maxY = std::max(maxY, n.raw_y);
	}

	const double spanX = maxX - minX;
	const double spanY = maxY - minY;

	if (spanX < 1e-9 && spanY < 1e-9) {
		// Disposición elíptica automática cuando no hay coordenadas 2D/3D diferenciadas
		TX maxLabel = 3;
		for (const auto& n : nodes) {
			maxLabel = std::max(maxLabel, static_cast<TX>(visible_length(n.label)));
		}
		const double step = 2.0 * M_PI / static_cast<double>(N);
		const double rx   = std::max<double>(N * 1.4, maxLabel + 4);
		const double ry   = std::max<double>(N * 0.7, 3.0);
		for (size_t i = 0; i < N; ++i) {
			const double ang = static_cast<double>(i) * step;
			nodes[i].x = static_cast<TX>(std::round(rx * (1.0 + std::sin(ang))));
			nodes[i].y = static_cast<TX>(std::round(ry * (1.0 - std::cos(ang))));
		}
		return;
	}

	const TX targetW = std::max<TX>(m_canvas_w, static_cast<TX>(N) * 5);
	const TX targetH = std::max<TX>(m_canvas_h, static_cast<TX>(N) * 2);

	for (auto& n : nodes) {
		const double nx = (spanX > 1e-9) ? ((n.raw_x - minX) / spanX) : 0.5;
		const double ny = (spanY > 1e-9) ? ((maxY - n.raw_y) / spanY) : 0.5;
		n.x = static_cast<TX>(std::round(nx * static_cast<double>(targetW)));
		n.y = static_cast<TX>(std::round(ny * static_cast<double>(targetH)));
	}

	// Evitar colisiones horizontales de etiquetas en la misma fila
	std::vector<size_t> order(N);
	for (size_t i = 0; i < N; ++i) order[i] = i;
	std::sort(order.begin(), order.end(), [&](size_t a, size_t b) {
		if (nodes[a].y != nodes[b].y) return nodes[a].y < nodes[b].y;
		return nodes[a].x < nodes[b].x;
	});
	for (size_t k = 1; k < N; ++k) {
		auto& prev = nodes[order[k - 1]];
		auto& curr = nodes[order[k]];
		if (curr.y == prev.y) {
			const TX minNextX = prev.x + static_cast<TX>(visible_length(prev.label)) + 2;
			if (curr.x < minNextX) curr.x = minNextX;
		}
	}
}

// Deduction guides para GraphLayout
template <typename F>
requires (!std::is_integral_v<std::decay_t<F>> && !std::is_same_v<std::decay_t<F>, bool>)
GraphLayout(F) -> GraphLayout<std::decay_t<F>>;

template <typename F>
requires (!std::is_integral_v<std::decay_t<F>> && !std::is_same_v<std::decay_t<F>, bool>)
GraphLayout(F, bool, TX, TX) -> GraphLayout<std::decay_t<F>>;

#endif // __LAYOUTS_GRAPH_LAYOUT_H__
