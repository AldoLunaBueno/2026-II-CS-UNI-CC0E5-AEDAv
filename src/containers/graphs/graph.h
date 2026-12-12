/**
 * @file graph.h
 * @ingroup graphs
 * @brief Grafo genérico ponderado (`BaseGraph` / `Graph`, `DirectedGraph`, `UndirectedGraph`) con concurrencia y persistencia.
 */

#ifndef __GRAPH_H__
#define __GRAPH_H__

#include "../../types.h"
#include "../core/general_container.h"
#include "../core/mixins.h"
#include "../trees/avl_tree.h"
#include "../trees/binary_tree.h"
#include "../vector.h"
#include <algorithm>
#include <cmath>
#include <compare>
#include <iomanip>
#include <initializer_list>
#include <istream>
#include <mutex>
#include <optional>
#include <ostream>
#include <shared_mutex>
#include <stdexcept>
#include <string>
#include <type_traits>
#include <utility>

namespace graph_detail {

template <typename T>
inline decltype(auto) stream_elem(T& val) {
	if constexpr (std::is_same_v<std::remove_const_t<T>, std::string>) {
		return std::quoted(val);
	} else {
		return val;
	}
}

} // namespace graph_detail

/**
 * @struct GraphCoord3D
 * @brief Coordenadas espaciales 3D opcionales asociadas a un vértice (para heurísticas A* y visualización VTK).
 */
struct GraphCoord3D {
	double x = 0.0;
	double y = 0.0;
	double z = 0.0;

	constexpr GraphCoord3D() = default;
	constexpr GraphCoord3D(double x_, double y_, double z_ = 0.0) : x(x_), y(y_), z(z_) {}

	/** @brief Distancia euclidiana 3D hasta `other`. */
	double distanceTo(const GraphCoord3D& other) const noexcept {
		const double dx = x - other.x;
		const double dy = y - other.y;
		const double dz = z - other.z;
		return std::sqrt(dx * dx + dy * dy + dz * dz);
	}

	/** @brief Distancia Manhattan 3D hasta `other`. */
	double manhattanTo(const GraphCoord3D& other) const noexcept {
		return std::abs(x - other.x) + std::abs(y - other.y) + std::abs(z - other.z);
	}

	bool operator==(const GraphCoord3D& other) const noexcept {
		return x == other.x && y == other.y && z == other.z;
	}

	/** @brief Serializa con formato `@(x;y;z)`. */
	friend std::ostream& operator<<(std::ostream& os, const GraphCoord3D& pos) {
		return os << "@(" << pos.x << ";" << pos.y << ";" << pos.z << ")";
	}

	/** @brief Deserializa desde formato `@(x;y;z)`. */
	friend std::istream& operator>>(std::istream& is, GraphCoord3D& pos) {
		char at = 0, open_p = 0, sep1 = 0, sep2 = 0, close_p = 0;
		is >> at >> open_p >> pos.x >> sep1 >> pos.y >> sep2 >> pos.z >> close_p;
		return is;
	}
};

/**
 * @class GraphEdge
 * @brief Arista ponderada hacia un vértice destino `m_to`.
 *
 * @tparam _VertexKey Tipo identificador de vértice.
 * @tparam _Weight Tipo numérico del peso de la arista.
 */
template <typename _VertexKey, typename _Weight = double>
class GraphEdge {
public:
	using VertexKey = _VertexKey;
	using Weight    = _Weight;

private:
	VertexKey m_to{};
	Weight    m_weight{1};

public:
	GraphEdge() = default;
	GraphEdge(const VertexKey& to, Weight weight = Weight{1})
		: m_to(to), m_weight(std::move(weight)) {}
	GraphEdge(VertexKey&& to, Weight weight = Weight{1})
		: m_to(std::move(to)), m_weight(std::move(weight)) {}

	const VertexKey& getTo() const { return m_to; }
	VertexKey&       to() { return m_to; }

	Weight  getWeight() const { return m_weight; }
	Weight& weight() { return m_weight; }

	auto operator<=>(const GraphEdge& other) const {
		if (auto cmp = (m_to <=> other.m_to); cmp != 0) return cmp;
		return m_weight <=> other.m_weight;
	}

	bool operator==(const GraphEdge& other) const {
		return m_to == other.m_to && m_weight == other.m_weight;
	}

	/** @brief Serializa la arista con formato `(destino:peso)`. */
	friend std::ostream& operator<<(std::ostream& os, const GraphEdge& edge) {
		return os << "(" << graph_detail::stream_elem(edge.m_to) << ":" << edge.m_weight << ")";
	}

	/** @brief Deserializa una arista con formato `(destino:peso)`. */
	friend std::istream& operator>>(std::istream& is, GraphEdge& edge) {
		char open_p = 0, sep = 0, close_p = 0;
		return is >> open_p >> graph_detail::stream_elem(edge.m_to) >> sep >> edge.m_weight >> close_p;
	}
};

/**
 * @class GraphVertex
 * @brief Vértice de grafo con clave única, coordenadas 3D y listas de adyacencia saliente y entrante.
 *
 * Las listas `m_outEdges` y `m_inEdges` se almacenan sobre `Vector` del repositorio.
 */
template <typename _VertexKey, typename _Weight = double>
class GraphVertex {
public:
	using VertexKey = _VertexKey;
	using Weight    = _Weight;
	using Edge      = GraphEdge<VertexKey, Weight>;
	using EdgeList  = Vector<VectorAscTraits<Edge>>;

private:
	VertexKey    m_key{};
	GraphCoord3D m_pos{};
	EdgeList     m_outEdges;
	EdgeList     m_inEdges;

public:
	GraphVertex() = default;
	explicit GraphVertex(const VertexKey& key, GraphCoord3D pos = {})
		: m_key(key), m_pos(pos) {}
	explicit GraphVertex(VertexKey&& key, GraphCoord3D pos = {})
		: m_key(std::move(key)), m_pos(pos) {}

	const VertexKey& getKey() const { return m_key; }
	VertexKey&       key() { return m_key; }

	const GraphCoord3D& getPos() const { return m_pos; }
	GraphCoord3D&       pos() { return m_pos; }

	const EdgeList& outEdges() const { return m_outEdges; }
	EdgeList&       outEdges() { return m_outEdges; }

	const EdgeList& inEdges() const { return m_inEdges; }
	EdgeList&       inEdges() { return m_inEdges; }

	/** @brief Ordenamiento total estricto por clave `m_key` para indexación en `BaseAVLTree`. */
	auto operator<=>(const GraphVertex& other) const {
		return m_key <=> other.m_key;
	}

	bool operator==(const GraphVertex& other) const {
		return m_key == other.m_key;
	}

	/** @brief Serializa el vértice con formato `{clave@(x;y;z)->[...aristas_salientes...]}`. */
	friend std::ostream& operator<<(std::ostream& os, const GraphVertex& v) {
		return os << "{" << graph_detail::stream_elem(v.m_key) << v.m_pos << "->" << v.m_outEdges << "}";
	}

	/** @brief Deserializa el vértice desde formato `{clave@(x;y;z)->[...aristas_salientes...]}`. */
	friend std::istream& operator>>(std::istream& is, GraphVertex& v) {
		char open_b = 0, arrow1 = 0, arrow2 = 0, close_b = 0;
		v.m_inEdges.clear();
		return is >> open_b >> graph_detail::stream_elem(v.m_key) >> v.m_pos >> arrow1 >> arrow2 >> v.m_outEdges >> close_b;
	}
};

/**
 * @struct GraphTraits
 * @brief Rasgos del grafo parametrizado por clave, peso y direccionalidad.
 */
template <typename _VertexKey, typename _Weight = double, bool _Directed = true>
struct GraphTraits : public AscendingTraits<GraphVertex<_VertexKey, _Weight>> {
	using VertexKey                = _VertexKey;
	using Weight                   = _Weight;
	using value_type               = GraphVertex<VertexKey, Weight>;
	using Node                     = BinaryTreeNode<value_type>;
	using ForwardIterator          = BinaryTreeIterator<value_type, Order::InOrder, Direction::Asc>;
	using BackwardIterator         = BinaryTreeIterator<value_type, Order::InOrder, Direction::Desc>;
	static constexpr bool Directed = _Directed;
};

template <typename VertexKey, typename Weight = double>
using DirectedGraphTraits = GraphTraits<VertexKey, Weight, true>;

template <typename VertexKey, typename Weight = double>
using UndirectedGraphTraits = GraphTraits<VertexKey, Weight, false>;

template <typename Traits, template <typename> typename... Mixins>
class BaseGraph;

/** @brief Alias estándar de grafo con todos los mixins del repositorio. */
template <typename Traits>
using Graph = BaseGraph<Traits, Callable, Applicable, Searchable, Reversible, Printable, Readable, Drawable>;

template <typename VertexKey, typename Weight = double>
using DirectedGraph = Graph<DirectedGraphTraits<VertexKey, Weight>>;

template <typename VertexKey, typename Weight = double>
using UndirectedGraph = Graph<UndirectedGraphTraits<VertexKey, Weight>>;

/**
 * @class BaseGraph
 * @brief Grafo genérico ponderado thread-safe basado en `GeneralContainer`, `BaseAVLTree` y `Vector`.
 *
 * Mantiene sincronización jerárquica libre de interbloqueos:
 * - `m_mutex` (`std::recursive_mutex`) protege operaciones de `ContainerCore` y mixins.
 * - `m_rwMutex` (`std::shared_mutex`) permite múltiples lectores/búsquedas A* en paralelo
 *   frente a escritores exclusivos.
 */
template <typename Traits, template <typename> typename... Mixins>
class BaseGraph : public GeneralContainer<Traits, Mixins...> {
public:
	using MySelf           = BaseGraph;
	using Parent           = GeneralContainer<Traits, Mixins...>;
	using VertexKey        = typename Traits::VertexKey;
	using Weight           = typename Traits::Weight;
	using Vertex           = typename Traits::value_type;
	using Edge             = typename Vertex::Edge;
	using EdgeList         = typename Vertex::EdgeList;
	using typename Parent::value_type;
	using typename Parent::Node;
	using typename Parent::NodePtr;
	using typename Parent::ForwardIterator;
	using BackwardIterator = typename Traits::BackwardIterator;
	static constexpr bool Directed = Traits::Directed;

protected:
	using Parent::Parent;
	using Parent::m_mutex;

	BaseAVLTree<Traits, Mixins...> m_vertices;
	mutable std::shared_mutex      m_rwMutex;
	size_t                         m_vertexCount = 0;
	size_t                         m_edgeCount   = 0;

private:
	static auto compareVertexKey(const Vertex& v, const VertexKey& k) {
		return v.getKey() <=> k;
	}

	static bool upsertEdgeInList(EdgeList& list, const VertexKey& target, const Weight& weight) {
		for (size_t i = 0; i < list.size(); ++i) {
			if (list[i].getValue().getTo() == target) {
				list[i].value().weight() = weight;
				return false;
			}
		}
		list.push_back(Edge(target, weight), 0);
		return true;
	}

	static bool removeEdgeFromList(EdgeList& list, const VertexKey& target) {
		for (size_t i = 0; i < list.size(); ++i) {
			if (list[i].getValue().getTo() == target) {
				for (size_t j = i; j + 1 < list.size(); ++j) {
					list[j] = list[j + 1];
				}
				list.pop_back();
				return true;
			}
		}
		return false;
	}

	static std::optional<Weight> findEdgeWeightInList(const EdgeList& list, const VertexKey& target) {
		for (size_t i = 0; i < list.size(); ++i) {
			if (list[i].getValue().getTo() == target) {
				return list[i].getValue().getWeight();
			}
		}
		return std::nullopt;
	}

	Vertex* findOrCreateStubUnlocked(const VertexKey& key, GraphCoord3D pos = {}, Ref ref = 0, bool* created = nullptr) {
		Vertex* v = m_vertices.find_by(key, compareVertexKey);
		if (v) {
			if (created) *created = false;
			return v;
		}
		Vertex* inserted = m_vertices.insert(Vertex(key, pos), ref);
		++m_vertexCount;
		if (created) *created = true;
		return inserted;
	}

	bool addEdgeUnlocked(const VertexKey& from, const VertexKey& to, const Weight& weight) {
		Vertex* vFrom = findOrCreateStubUnlocked(from);
		Vertex* vTo   = findOrCreateStubUnlocked(to);

		const bool inserted = upsertEdgeInList(vFrom->outEdges(), to, weight);
		upsertEdgeInList(vTo->inEdges(), from, weight);

		if constexpr (!Directed) {
			if (from != to) {
				upsertEdgeInList(vTo->outEdges(), from, weight);
				upsertEdgeInList(vFrom->inEdges(), to, weight);
			}
		}

		if (inserted) {
			++m_edgeCount;
		}
		return inserted;
	}

	bool removeEdgeUnlocked(const VertexKey& from, const VertexKey& to) {
		Vertex* vFrom = findVertexMutableUnlocked(from);
		Vertex* vTo   = findVertexMutableUnlocked(to);
		if (!vFrom || !vTo) return false;

		const bool removed = removeEdgeFromList(vFrom->outEdges(), to);
		removeEdgeFromList(vTo->inEdges(), from);

		if constexpr (!Directed) {
			if (from != to) {
				removeEdgeFromList(vTo->outEdges(), from);
				removeEdgeFromList(vFrom->inEdges(), to);
			}
		}

		if (removed && m_edgeCount > 0) {
			--m_edgeCount;
		}
		return removed;
	}

	void detachOutgoingEdgesUnlocked(Vertex& v) {
		const VertexKey fromKey = v.getKey();
		for (size_t i = 0; i < v.outEdges().size(); ++i) {
			const VertexKey toKey = v.outEdges()[i].getValue().getTo();
			if (toKey == fromKey) {
				removeEdgeFromList(v.inEdges(), fromKey);
			} else if (Vertex* vTo = findVertexMutableUnlocked(toKey)) {
				removeEdgeFromList(vTo->inEdges(), fromKey);
				if constexpr (!Directed) {
					removeEdgeFromList(vTo->outEdges(), fromKey);
				}
			}
			if (m_edgeCount > 0) --m_edgeCount;
		}
		v.outEdges().clear();
	}

	void pushBackUnlocked(const value_type& v, Ref ref) {
		const VertexKey& key = v.getKey();
		Vertex* existing = findVertexMutableUnlocked(key);
		if (!existing) {
			Vertex clean(key, v.getPos());
			existing = m_vertices.insert(std::move(clean), ref);
			++m_vertexCount;
		} else {
			detachOutgoingEdgesUnlocked(*existing);
			existing->pos() = v.getPos();
		}

		for (size_t i = 0; i < v.outEdges().size(); ++i) {
			const Edge& e = v.outEdges()[i].getValue();
			addEdgeUnlocked(key, e.getTo(), e.getWeight());
		}
	}

	void clearUnlocked() {
		m_vertices.clear();
		m_vertexCount = 0;
		m_edgeCount   = 0;
	}

	void rebuildUnlocked() {
		size_t vCount = 0;
		for (auto it = m_vertices.begin(); it != m_vertices.end(); ++it) {
			(*it).value().inEdges().clear();
			++vCount;
		}
		m_vertexCount = vCount;

		size_t totalOut = 0;
		size_t selfLoops = 0;
		for (auto it = m_vertices.begin(); it != m_vertices.end(); ++it) {
			Vertex& v = (*it).value();
			const VertexKey& fromKey = v.getKey();
			for (size_t i = 0; i < v.outEdges().size(); ++i) {
				const Edge& e = v.outEdges()[i].getValue();
				Vertex* vTo = findOrCreateStubUnlocked(e.getTo());
				upsertEdgeInList(vTo->inEdges(), fromKey, e.getWeight());
				if constexpr (!Directed) {
					if (e.getTo() != fromKey) {
						upsertEdgeInList(vTo->outEdges(), fromKey, e.getWeight());
						upsertEdgeInList(v.inEdges(), e.getTo(), e.getWeight());
					} else {
						++selfLoops;
					}
				}
				++totalOut;
			}
		}

		if constexpr (Directed) {
			m_edgeCount = totalOut;
		} else {
			// Recontar por si la simetrización agregó aristas inversas
			totalOut = 0;
			selfLoops = 0;
			for (auto it = m_vertices.begin(); it != m_vertices.end(); ++it) {
				const Vertex& v = (*it).value();
				for (size_t i = 0; i < v.outEdges().size(); ++i) {
					if (v.outEdges()[i].getValue().getTo() == v.getKey()) ++selfLoops;
					++totalOut;
				}
			}
			m_edgeCount = (totalOut + selfLoops) / 2;
		}
	}

	Vertex* findVertexMutableUnlocked(const VertexKey& key) {
		return m_vertices.find_by(key, compareVertexKey);
	}

public:
	BaseGraph() = default;

	BaseGraph(const BaseGraph& other) { *this = other; }
	BaseGraph(BaseGraph&& other) noexcept { *this = std::move(other); }

	BaseGraph(std::initializer_list<std::pair<VertexKey, GraphCoord3D>> vertices) {
		for (const auto& [k, pos] : vertices) {
			addVertex(k, pos);
		}
	}

	virtual ~BaseGraph() { clear(); }

	BaseGraph& operator=(const BaseGraph& other) {
		if (this == &other) return *this;
		std::scoped_lock lock(this->m_mutex, other.m_mutex, this->m_rwMutex, other.m_rwMutex);
		clearUnlocked();
		for (const auto& node : other) {
			pushBackUnlocked(node.getValue(), node.getRef());
		}
		return *this;
	}

	BaseGraph& operator=(BaseGraph&& other) noexcept {
		if (this == &other) return *this;
		std::scoped_lock lock(this->m_mutex, other.m_mutex, this->m_rwMutex, other.m_rwMutex);
		m_vertices    = std::move(other.m_vertices);
		m_vertexCount = std::exchange(other.m_vertexCount, 0);
		m_edgeCount   = std::exchange(other.m_edgeCount, 0);
		return *this;
	}

	static constexpr bool isDirected() noexcept { return Directed; }

	/** @brief Referencia al mutex lector-escritor para búsquedas concurrentes sin bloqueo exclusivo. */
	std::shared_mutex& rwMutex() const noexcept { return m_rwMutex; }

	/** @brief Búsqueda de solo lectura sin bloqueo interno (requiere poseer al menos `shared_lock(rwMutex())`). */
	const Vertex* findVertexUnlocked(const VertexKey& key) const {
		return m_vertices.find_by(key, compareVertexKey);
	}

	/** @brief Inserta un vértice con coordenadas 3D opcionales o actualiza su posición si ya existe. */
	bool addVertex(const VertexKey& key, GraphCoord3D pos = {}, Ref ref = 0) {
		std::lock_guard core_lk(m_mutex);
		std::unique_lock rw_lk(m_rwMutex);
		bool created = false;
		Vertex* v = findOrCreateStubUnlocked(key, pos, ref, &created);
		if (!created) {
			v->pos() = pos;
		}
		return created;
	}

	/** @brief Actualiza las coordenadas 3D de un vértice existente. */
	bool setVertexPos(const VertexKey& key, GraphCoord3D pos) {
		std::lock_guard core_lk(m_mutex);
		std::unique_lock rw_lk(m_rwMutex);
		Vertex* v = findVertexMutableUnlocked(key);
		if (!v) return false;
		v->pos() = pos;
		return true;
	}

	/** @brief Elimina un vértice junto con todas sus aristas entrantes y salientes. */
	bool removeVertex(const VertexKey& key) {
		std::lock_guard core_lk(m_mutex);
		std::unique_lock rw_lk(m_rwMutex);
		Vertex* target = findVertexMutableUnlocked(key);
		if (!target) return false;

		if constexpr (Directed) {
			size_t removedEdges = 0;
			for (size_t i = 0; i < target->outEdges().size(); ++i) {
				const VertexKey toKey = target->outEdges()[i].getValue().getTo();
				if (toKey != key) {
					if (Vertex* vTo = findVertexMutableUnlocked(toKey)) {
						removeEdgeFromList(vTo->inEdges(), key);
					}
				}
				++removedEdges;
			}
			for (size_t i = 0; i < target->inEdges().size(); ++i) {
				const VertexKey fromKey = target->inEdges()[i].getValue().getTo();
				if (fromKey != key) {
					if (Vertex* vFrom = findVertexMutableUnlocked(fromKey)) {
						removeEdgeFromList(vFrom->outEdges(), key);
					}
					++removedEdges;
				}
			}
			m_edgeCount = (m_edgeCount >= removedEdges) ? (m_edgeCount - removedEdges) : 0;
		} else {
			size_t removedEdges = 0;
			for (size_t i = 0; i < target->outEdges().size(); ++i) {
				const VertexKey nbrKey = target->outEdges()[i].getValue().getTo();
				if (nbrKey != key) {
					if (Vertex* vNbr = findVertexMutableUnlocked(nbrKey)) {
						removeEdgeFromList(vNbr->outEdges(), key);
						removeEdgeFromList(vNbr->inEdges(), key);
					}
				}
				++removedEdges;
			}
			m_edgeCount = (m_edgeCount >= removedEdges) ? (m_edgeCount - removedEdges) : 0;
		}

		m_vertices.remove_by(key, compareVertexKey);
		if (m_vertexCount > 0) --m_vertexCount;
		return true;
	}

	/** @brief Agrega o actualiza una arista ponderada `(from -> to)` creando los vértices si no existen. */
	bool addEdge(const VertexKey& from, const VertexKey& to, Weight weight = Weight{1}) {
		std::lock_guard core_lk(m_mutex);
		std::unique_lock rw_lk(m_rwMutex);
		return addEdgeUnlocked(from, to, weight);
	}

	/** @brief Elimina la arista `(from -> to)` (y su recíproca si el grafo es no dirigido). */
	bool removeEdge(const VertexKey& from, const VertexKey& to) {
		std::lock_guard core_lk(m_mutex);
		std::unique_lock rw_lk(m_rwMutex);
		return removeEdgeUnlocked(from, to);
	}

	/** @brief Indica si existe el vértice `key`. */
	bool hasVertex(const VertexKey& key) const {
		std::shared_lock rw_lk(m_rwMutex);
		return findVertexUnlocked(key) != nullptr;
	}

	/** @brief Indica si existe la arista `(from -> to)`. */
	bool hasEdge(const VertexKey& from, const VertexKey& to) const {
		std::shared_lock rw_lk(m_rwMutex);
		const Vertex* v = findVertexUnlocked(from);
		if (!v) return false;
		return findEdgeWeightInList(v->outEdges(), to).has_value();
	}

	/** @brief Retorna el peso de la arista `(from -> to)`, o `std::nullopt` si no existe. */
	std::optional<Weight> edgeWeight(const VertexKey& from, const VertexKey& to) const {
		std::shared_lock rw_lk(m_rwMutex);
		const Vertex* v = findVertexUnlocked(from);
		if (!v) return std::nullopt;
		return findEdgeWeightInList(v->outEdges(), to);
	}

	/** @brief Retorna las coordenadas 3D del vértice `key`, o `std::nullopt` si no existe. */
	std::optional<GraphCoord3D> getVertexPos(const VertexKey& key) const {
		std::shared_lock rw_lk(m_rwMutex);
		const Vertex* v = findVertexUnlocked(key);
		if (!v) return std::nullopt;
		return v->getPos();
	}

	/** @brief Retorna una copia segura de las aristas salientes de `key`. */
	EdgeList outEdges(const VertexKey& key) const {
		std::shared_lock rw_lk(m_rwMutex);
		const Vertex* v = findVertexUnlocked(key);
		if (!v) return EdgeList{};
		return v->outEdges();
	}

	/** @brief Retorna una copia segura de las aristas entrantes hacia `key`. */
	EdgeList inEdges(const VertexKey& key) const {
		std::shared_lock rw_lk(m_rwMutex);
		const Vertex* v = findVertexUnlocked(key);
		if (!v) return EdgeList{};
		return v->inEdges();
	}

	/** @brief Cantidad de vértices del grafo en $O(1)$. */
	size_t vertexCount() const {
		std::shared_lock rw_lk(m_rwMutex);
		return m_vertexCount;
	}

	/** @brief Cantidad de aristas del grafo en $O(1)$. */
	size_t edgeCount() const {
		std::shared_lock rw_lk(m_rwMutex);
		return m_edgeCount;
	}

	/** @brief Grado saliente (o grado total en grafos no dirigidos) del vértice `key`. */
	size_t degree(const VertexKey& key) const {
		std::shared_lock rw_lk(m_rwMutex);
		const Vertex* v = findVertexUnlocked(key);
		return v ? v->outEdges().size() : 0;
	}

	/** @brief Elimina todos los vértices y aristas del grafo. */
	void clear() override {
		std::lock_guard core_lk(m_mutex);
		std::unique_lock rw_lk(m_rwMutex);
		clearUnlocked();
	}

	/** @brief Inserta o actualiza un vértice completo reconstruyendo adyacencias entrantes/simétricas. */
	void push_back(const value_type& value, Ref ref = 0) override {
		std::lock_guard core_lk(m_mutex);
		std::unique_lock rw_lk(m_rwMutex);
		pushBackUnlocked(value, ref);
	}

	/** @brief Reconstruye invariantes de adyacencia entrante y conteos tras mutaciones vía `ApplyFunction`. */
	void rebuild() override {
		std::lock_guard core_lk(m_mutex);
		std::unique_lock rw_lk(m_rwMutex);
		rebuildUnlocked();
	}

	ForwardIterator  begin()  const override { return m_vertices.begin();  }
	ForwardIterator  end()    const override { return m_vertices.end();    }
	BackwardIterator rbegin() const { return m_vertices.rbegin(); }
	BackwardIterator rend()   const { return m_vertices.rend();   }
};

#endif // __GRAPH_H__
