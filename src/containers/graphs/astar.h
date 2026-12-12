/**
 * @file astar.h
 * @ingroup graphs
 * @brief Búsquedas heurísticas A* secuencial, bidireccional paralela y por lotes paralelos sobre `BaseGraph`.
 */

#ifndef __GRAPH_ASTAR_H__
#define __GRAPH_ASTAR_H__

#include "../../types.h"
#include "../hash_table.h"
#include "../trees/heap.h"
#include "../vector.h"
#include "graph.h"
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <limits>
#include <mutex>
#include <optional>
#include <shared_mutex>
#include <thread>
#include <utility>
#include <vector>

/**
 * @namespace GraphHeuristics
 * @brief Catálogo de heurísticas admisibles para búsqueda A* sobre `GraphVertex`.
 */
namespace GraphHeuristics {

struct ZeroHeuristic {
	template <typename Vertex>
	double operator()(const Vertex&, const Vertex&) const noexcept {
		return 0.0;
	}
};

struct Euclidean3D {
	template <typename Vertex>
	double operator()(const Vertex& a, const Vertex& b) const noexcept {
		return a.getPos().distanceTo(b.getPos());
	}
};

struct Manhattan3D {
	template <typename Vertex>
	double operator()(const Vertex& a, const Vertex& b) const noexcept {
		return a.getPos().manhattanTo(b.getPos());
	}
};

struct Octile3D {
	template <typename Vertex>
	double operator()(const Vertex& a, const Vertex& b) const noexcept {
		double d[3] = {
			std::abs(a.getPos().x - b.getPos().x),
			std::abs(a.getPos().y - b.getPos().y),
			std::abs(a.getPos().z - b.getPos().z)
		};
		std::sort(d, d + 3, std::greater<double>{}); // d[0] >= d[1] >= d[2]
		constexpr double sqrt2 = 1.4142135623730950488;
		constexpr double sqrt3 = 1.7320508075688772935;
		return (sqrt3 - sqrt2) * d[2] + (sqrt2 - 1.0) * d[1] + d[0];
	}
};

} // namespace GraphHeuristics

/**
 * @struct AStarResult
 * @brief Resultado completo de una búsqueda A*, incluyendo camino óptimo, traza de expansión y métricas.
 */
template <typename VertexKey, typename Weight = double>
struct AStarResult {
	bool                               found               = false;
	Weight                             totalCost           = Weight{0};
	Vector<VectorAscTraits<VertexKey>> path;
	Vector<VectorAscTraits<VertexKey>> visitedOrder;
	Vector<VectorAscTraits<VertexKey>> openFrontier;
	std::optional<VertexKey>           meetingVertex       = std::nullopt;
	size_t                             expandedNodes       = 0;
	double                             elapsedMicroseconds = 0.0;
};

namespace astar_detail {

template <typename VertexKey>
struct OpenEntry {
	double    f = 0.0;
	double    g = 0.0;
	VertexKey key{};

	auto operator<=>(const OpenEntry& other) const {
		if (f < other.f) return std::strong_ordering::less;
		if (f > other.f) return std::strong_ordering::greater;
		// Desempatar a favor de mayor g para profundizar más rápido hacia la meta
		if (g > other.g) return std::strong_ordering::less;
		if (g < other.g) return std::strong_ordering::greater;
		return key <=> other.key;
	}

	bool operator==(const OpenEntry& other) const {
		return f == other.f && g == other.g && key == other.key;
	}
};

template <typename T>
inline void reverseRepoVector(Vector<VectorAscTraits<T>>& vec) {
	const size_t n = vec.size();
	for (size_t i = 0; i < n / 2; ++i) {
		std::swap(vec[i], vec[n - 1 - i]);
	}
}

template <typename VertexKey>
using MinOpenHeap = BaseHeap<HeapAscTraits<OpenEntry<VertexKey>>, Callable>;

template <typename VertexKey, typename Val>
using RepoMap = BaseHashTable<HashTableTraits<VertexKey, Val>, Callable>;

template <typename VertexKey, typename Weight, typename Heuristic, typename GraphT>
AStarResult<VertexKey, Weight> runSequentialUnlocked(const GraphT& graph,
                                                     const VertexKey& start,
                                                     const VertexKey& goal,
                                                     Heuristic&& heuristic) {
	using Vertex = typename GraphT::Vertex;
	const auto t0 = std::chrono::steady_clock::now();

	AStarResult<VertexKey, Weight> result;
	const Vertex* vStart = graph.findVertexUnlocked(start);
	const Vertex* vGoal  = graph.findVertexUnlocked(goal);
	if (!vStart || !vGoal) {
		const auto t1 = std::chrono::steady_clock::now();
		result.elapsedMicroseconds = std::chrono::duration<double, std::micro>(t1 - t0).count();
		return result;
	}

	if (start == goal) {
		result.found = true;
		result.totalCost = Weight{0};
		result.path.push_back(start, 0);
		result.visitedOrder.push_back(start, 0);
		result.expandedNodes = 1;
		const auto t1 = std::chrono::steady_clock::now();
		result.elapsedMicroseconds = std::chrono::duration<double, std::micro>(t1 - t0).count();
		return result;
	}

	MinOpenHeap<VertexKey>        openSet;
	RepoMap<VertexKey, double>    gScore;
	RepoMap<VertexKey, VertexKey> parent;
	RepoMap<VertexKey, bool>      closed;

	gScore.push_back({start, 0.0}, 0);
	const double h0 = std::max(0.0, static_cast<double>(heuristic(*vStart, *vGoal)));
	openSet.push(OpenEntry<VertexKey>{h0, 0.0, start}, 0);

	while (openSet.size() > 0) {
		const OpenEntry<VertexKey> curr = openSet.pop().getValue();
		if (closed.contains(curr.key)) continue;

		const double* bestG = gScore.find_unlocked(curr.key);
		if (bestG && curr.g > *bestG + 1e-12) continue;

		closed.push_back({curr.key, true}, 0);
		result.visitedOrder.push_back(curr.key, 0);
		++result.expandedNodes;

		if (curr.key == goal) {
			result.found = true;
			result.totalCost = static_cast<Weight>(curr.g);

			VertexKey trace = goal;
			result.path.push_back(trace, 0);
			while (trace != start) {
				const VertexKey* p = parent.find_unlocked(trace);
				if (!p) break;
				trace = *p;
				result.path.push_back(trace, 0);
			}
			reverseRepoVector(result.path);
			break;
		}

		const Vertex* vCurr = graph.findVertexUnlocked(curr.key);
		if (!vCurr) continue;

		const auto& edges = vCurr->outEdges();
		for (size_t i = 0; i < edges.size(); ++i) {
			const auto& edge = edges[i].getValue();
			const VertexKey& nbrKey = edge.getTo();
			if (closed.contains(nbrKey)) continue;

			const double w = static_cast<double>(edge.getWeight());
			if (w < 0.0) continue; // A* requiere pesos no negativos

			const double tentativeG = curr.g + w;
			const double* prevG = gScore.find_unlocked(nbrKey);
			if (prevG && tentativeG >= *prevG - 1e-12) continue;

			const Vertex* vNbr = graph.findVertexUnlocked(nbrKey);
			if (!vNbr) continue;

			gScore.push_back({nbrKey, tentativeG}, 0);
			parent.push_back({nbrKey, curr.key}, 0);
			const double h = std::max(0.0, static_cast<double>(heuristic(*vNbr, *vGoal)));
			openSet.push(OpenEntry<VertexKey>{tentativeG + h, tentativeG, nbrKey}, 0);
		}
	}

	// Recolectar frontera abierta remanente sin duplicados ni nodos ya cerrados
	RepoMap<VertexKey, bool> seenFrontier;
	for (const auto& entry : openSet) {
		const VertexKey k = entry.getValue().key;
		if (!closed.contains(k) && !seenFrontier.contains(k)) {
			seenFrontier.push_back({k, true}, 0);
			result.openFrontier.push_back(k, 0);
		}
	}

	const auto t1 = std::chrono::steady_clock::now();
	result.elapsedMicroseconds = std::chrono::duration<double, std::micro>(t1 - t0).count();
	return result;
}

} // namespace astar_detail

/**
 * @brief Búsqueda heurística A* secuencial sobre `BaseGraph` bajo bloqueo compartido de lectura.
 *
 * Utiliza `Heap` (Min-Heap del repositorio) para la frontera abierta y `HashTable` (`BaseAVLTree`)
 * para los costos acumulados `g`, padres y conjunto cerrado.
 */
template <typename GraphT, typename Heuristic = GraphHeuristics::Euclidean3D>
auto astar(const GraphT& graph,
           const typename GraphT::VertexKey& start,
           const typename GraphT::VertexKey& goal,
           Heuristic heuristic = Heuristic{})
    -> AStarResult<typename GraphT::VertexKey, typename GraphT::Weight> {
	std::shared_lock rw_lk(graph.rwMutex());
	return astar_detail::runSequentialUnlocked<typename GraphT::VertexKey, typename GraphT::Weight>(
		graph, start, goal, heuristic);
}

/**
 * @brief Búsqueda A* Bidireccional Paralela con 2 hilos concurrentes bajo `shared_lock`.
 *
 * - Hilo Forward: expande desde `start` hacia `goal` recorriendo `outEdges()`.
 * - Hilo Backward: expande desde `goal` hacia `start` recorriendo `inEdges()`.
 * - Criterio de parada óptimo: detiene cada frontera cuando su menor `f` alcanza la cota
 *   incumbente compartida `bestMu` (garantizando costo óptimo idéntico a A* / Dijkstra).
 */
template <typename GraphT,
          typename ForwardHeuristic = GraphHeuristics::Euclidean3D,
          typename BackwardHeuristic = ForwardHeuristic>
auto astar_bidirectional_parallel(const GraphT& graph,
                                  const typename GraphT::VertexKey& start,
                                  const typename GraphT::VertexKey& goal,
                                  ForwardHeuristic forward_h = ForwardHeuristic{},
                                  BackwardHeuristic backward_h = BackwardHeuristic{})
    -> AStarResult<typename GraphT::VertexKey, typename GraphT::Weight> {
	using VertexKey = typename GraphT::VertexKey;
	using Weight    = typename GraphT::Weight;
	using Vertex    = typename GraphT::Vertex;
	using OpenEntry = astar_detail::OpenEntry<VertexKey>;

	const auto t0 = std::chrono::steady_clock::now();
	std::shared_lock rw_lk(graph.rwMutex());

	AStarResult<VertexKey, Weight> result;
	const Vertex* vStart = graph.findVertexUnlocked(start);
	const Vertex* vGoal  = graph.findVertexUnlocked(goal);
	if (!vStart || !vGoal) {
		const auto t1 = std::chrono::steady_clock::now();
		result.elapsedMicroseconds = std::chrono::duration<double, std::micro>(t1 - t0).count();
		return result;
	}

	if (start == goal) {
		result.found = true;
		result.totalCost = Weight{0};
		result.path.push_back(start, 0);
		result.visitedOrder.push_back(start, 0);
		result.meetingVertex = start;
		result.expandedNodes = 1;
		const auto t1 = std::chrono::steady_clock::now();
		result.elapsedMicroseconds = std::chrono::duration<double, std::micro>(t1 - t0).count();
		return result;
	}

	constexpr double kInf = std::numeric_limits<double>::infinity();

	struct DirShared {
		std::mutex                               mtx;
		astar_detail::RepoMap<VertexKey, double> gScore;
	};
	DirShared shared[2];
	shared[0].gScore.push_back({start, 0.0}, 0);
	shared[1].gScore.push_back({goal, 0.0}, 0);

	std::mutex               bestMtx;
	double                   bestMu = kInf;
	std::optional<VertexKey> meetingVertex;
	std::atomic<double>      bestMuAtomic{kInf};

	const double h0F = std::max(0.0, static_cast<double>(forward_h(*vStart, *vGoal)));
	const double h0B = std::max(0.0, static_cast<double>(backward_h(*vGoal, *vStart)));

	std::atomic<double> minF[2] = {h0F, h0B};
	std::atomic<bool>   exhausted[2] = {false, false};

	struct DirLocalOut {
		astar_detail::RepoMap<VertexKey, VertexKey> parent;
		Vector<VectorAscTraits<VertexKey>>          visited;
		Vector<VectorAscTraits<VertexKey>>          frontier;
		size_t                                      expanded = 0;
	};
	DirLocalOut localOut[2];

	auto tryUpdateMeeting = [&](const VertexKey& nodeKey, double gSelf, int dir) {
		const int opp = 1 - dir;
		double gOpp = kInf;
		{
			std::lock_guard lk(shared[opp].mtx);
			if (const double* p = shared[opp].gScore.find_unlocked(nodeKey)) {
				gOpp = *p;
			}
		}
		if (gOpp < kInf) {
			const double candidate = gSelf + gOpp;
			std::lock_guard blk(bestMtx);
			if (candidate < bestMu) {
				bestMu = candidate;
				meetingVertex = nodeKey;
				bestMuAtomic.store(candidate, std::memory_order_release);
			}
		}
	};

	auto worker = [&](int dir) {
		const int opp = 1 - dir;
		const VertexKey& origin = (dir == 0) ? start : goal;
		const Vertex*    targetVertex = (dir == 0) ? vGoal : vStart;

		astar_detail::MinOpenHeap<VertexKey>    openSet;
		astar_detail::RepoMap<VertexKey, bool>  closed;
		const double initH = (dir == 0) ? h0F : h0B;
		openSet.push(OpenEntry{initH, 0.0, origin}, 0);

		while (true) {
			if (openSet.size() == 0) {
				minF[dir].store(kInf, std::memory_order_release);
				exhausted[dir].store(true, std::memory_order_release);
				break;
			}

			const double topF = (*openSet.begin()).getValue().f;
			minF[dir].store(topF, std::memory_order_release);

			const double curMu = bestMuAtomic.load(std::memory_order_acquire);
			if (curMu < kInf && topF >= curMu - 1e-12) {
				// Ningún camino futuro desde esta dirección puede mejorar curMu
				minF[dir].store(kInf, std::memory_order_release);
				exhausted[dir].store(true, std::memory_order_release);
				break;
			}
			if (exhausted[opp].load(std::memory_order_acquire) && curMu >= kInf) {
				// El otro sentido ya recorrió todo su componente sin intersectarnos
				break;
			}

			const OpenEntry curr = openSet.pop().getValue();
			if (closed.contains(curr.key)) {
				continue;
			}

			{
				std::lock_guard lk(shared[dir].mtx);
				const double* latestG = shared[dir].gScore.find_unlocked(curr.key);
				if (latestG && curr.g > *latestG + 1e-12) {
					continue;
				}
			}

			closed.push_back({curr.key, true}, 0);
			localOut[dir].visited.push_back(curr.key, 0);
			++localOut[dir].expanded;

			// Verificar cruce en el nodo recién cerrado
			tryUpdateMeeting(curr.key, curr.g, dir);

			const Vertex* vCurr = graph.findVertexUnlocked(curr.key);
			if (vCurr) {
				const auto& edges = (dir == 0) ? vCurr->outEdges() : vCurr->inEdges();
				for (size_t i = 0; i < edges.size(); ++i) {
					const auto& edge = edges[i].getValue();
					const VertexKey& nbrKey = edge.getTo();
					if (closed.contains(nbrKey)) continue;

					const double w = static_cast<double>(edge.getWeight());
					if (w < 0.0) continue;

					const double tentativeG = curr.g + w;
					bool improved = false;
					{
						std::lock_guard lk(shared[dir].mtx);
						const double* prevG = shared[dir].gScore.find_unlocked(nbrKey);
						if (!prevG || tentativeG < *prevG - 1e-12) {
							shared[dir].gScore.push_back({nbrKey, tentativeG}, 0);
							improved = true;
						}
					}
					if (!improved) continue;

					localOut[dir].parent.push_back({nbrKey, curr.key}, 0);

					if (const Vertex* vNbr = graph.findVertexUnlocked(nbrKey)) {
						const double h = (dir == 0)
							? std::max(0.0, static_cast<double>(forward_h(*vNbr, *targetVertex)))
							: std::max(0.0, static_cast<double>(backward_h(*vNbr, *targetVertex)));
						openSet.push(OpenEntry{tentativeG + h, tentativeG, nbrKey}, 0);
					}

					tryUpdateMeeting(nbrKey, tentativeG, dir);
				}
			}
		}

		astar_detail::RepoMap<VertexKey, bool> seenFrontier;
		for (const auto& entry : openSet) {
			const VertexKey k = entry.getValue().key;
			if (!closed.contains(k) && !seenFrontier.contains(k)) {
				seenFrontier.push_back({k, true}, 0);
				localOut[dir].frontier.push_back(k, 0);
			}
		}
	};

	std::thread tForward([&] { worker(0); });
	std::thread tBackward([&] { worker(1); });
	tForward.join();
	tBackward.join();

	result.expandedNodes = localOut[0].expanded + localOut[1].expanded;

	// Combinar nodos explorados en orden intercalado y frontera abierta
	const size_t maxVis = std::max(localOut[0].visited.size(), localOut[1].visited.size());
	astar_detail::RepoMap<VertexKey, bool> seenVis;
	for (size_t i = 0; i < maxVis; ++i) {
		if (i < localOut[0].visited.size()) {
			const VertexKey& k = localOut[0].visited[i].getValue();
			if (!seenVis.contains(k)) {
				seenVis.push_back({k, true}, 0);
				result.visitedOrder.push_back(k, 0);
			}
		}
		if (i < localOut[1].visited.size()) {
			const VertexKey& k = localOut[1].visited[i].getValue();
			if (!seenVis.contains(k)) {
				seenVis.push_back({k, true}, 0);
				result.visitedOrder.push_back(k, 0);
			}
		}
	}

	astar_detail::RepoMap<VertexKey, bool> seenFront;
	for (int d = 0; d < 2; ++d) {
		for (size_t i = 0; i < localOut[d].frontier.size(); ++i) {
			const VertexKey& k = localOut[d].frontier[i].getValue();
			if (!seenVis.contains(k) && !seenFront.contains(k)) {
				seenFront.push_back({k, true}, 0);
				result.openFrontier.push_back(k, 0);
			}
		}
	}

	if (meetingVertex.has_value() && bestMu < kInf) {
		result.found         = true;
		result.totalCost     = static_cast<Weight>(bestMu);
		result.meetingVertex = meetingVertex;

		const VertexKey& meet = *meetingVertex;

		// Reconstruir segmento start -> meet
		Vector<VectorAscTraits<VertexKey>> prefix;
		VertexKey cur = meet;
		prefix.push_back(cur, 0);
		while (cur != start) {
			const VertexKey* p = localOut[0].parent.find_unlocked(cur);
			if (!p) break;
			cur = *p;
			prefix.push_back(cur, 0);
		}
		astar_detail::reverseRepoVector(prefix);
		for (size_t i = 0; i < prefix.size(); ++i) {
			result.path.push_back(prefix[i].getValue(), 0);
		}

		// Reconstruir segmento (después de meet) -> goal
		cur = meet;
		while (cur != goal) {
			const VertexKey* nextHop = localOut[1].parent.find_unlocked(cur);
			if (!nextHop) break;
			cur = *nextHop;
			result.path.push_back(cur, 0);
		}
	}

	const auto t1 = std::chrono::steady_clock::now();
	result.elapsedMicroseconds = std::chrono::duration<double, std::micro>(t1 - t0).count();
	return result;
}

/**
 * @brief Ejecuta un lote de consultas A* en paralelo sobre múltiples hilos trabajadores.
 *
 * Adquiere un único `std::shared_lock` de lectura sobre `graph` compartido por todo el pool
 * de hilos, distribuyendo las consultas mediante un contador atómico.
 */
template <typename GraphT, typename Heuristic = GraphHeuristics::Euclidean3D>
auto astar_batch_parallel(const GraphT& graph,
                          const std::vector<std::pair<typename GraphT::VertexKey, typename GraphT::VertexKey>>& queries,
                          Heuristic heuristic = Heuristic{},
                          size_t thread_count = 0)
    -> std::vector<AStarResult<typename GraphT::VertexKey, typename GraphT::Weight>> {
	using VertexKey = typename GraphT::VertexKey;
	using Weight    = typename GraphT::Weight;

	std::vector<AStarResult<VertexKey, Weight>> results(queries.size());
	if (queries.empty()) return results;

	std::shared_lock rw_lk(graph.rwMutex());

	size_t workers = thread_count;
	if (workers == 0) {
		workers = std::clamp<size_t>(std::thread::hardware_concurrency(), 1u, 8u);
	}
	workers = std::min(workers, queries.size());

	if (workers <= 1) {
		for (size_t i = 0; i < queries.size(); ++i) {
			results[i] = astar_detail::runSequentialUnlocked<VertexKey, Weight>(
				graph, queries[i].first, queries[i].second, heuristic);
		}
		return results;
	}

	std::atomic<size_t> nextIdx{0};
	std::vector<std::thread> threads;
	threads.reserve(workers);
	for (size_t t = 0; t < workers; ++t) {
		threads.emplace_back([&]() {
			while (true) {
				const size_t idx = nextIdx.fetch_add(1, std::memory_order_relaxed);
				if (idx >= queries.size()) break;
				results[idx] = astar_detail::runSequentialUnlocked<VertexKey, Weight>(
					graph, queries[idx].first, queries[idx].second, heuristic);
			}
		});
	}
	for (auto& th : threads) {
		th.join();
	}

	return results;
}

#endif // __GRAPH_ASTAR_H__
