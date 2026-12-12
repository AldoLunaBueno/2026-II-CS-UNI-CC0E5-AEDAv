/**
 * @file test_graph_astar_concurrency.cpp
 * @brief Pruebas de optimalidad A* (vs Dijkstra), A* bidireccional paralelo, batch paralelo y concurrencia multi-hilo.
 */

#include "../../../src/containers/graphs/astar.h"
#include "../../../src/containers/graphs/graph.h"
#include <atomic>
#include <cassert>
#include <cmath>
#include <iostream>
#include <random>
#include <thread>
#include <utility>
#include <vector>

namespace {

template <typename GraphT>
void verifyPathCost(const GraphT& g,
                    const AStarResult<typename GraphT::VertexKey, typename GraphT::Weight>& res,
                    const typename GraphT::VertexKey& start,
                    const typename GraphT::VertexKey& goal) {
	assert(res.found);
	assert(res.path.size() >= 1);
	assert(res.path[0].getValue() == start);
	assert(res.path[res.path.size() - 1].getValue() == goal);

	double sum = 0.0;
	for (size_t i = 0; i + 1 < res.path.size(); ++i) {
		auto w = g.edgeWeight(res.path[i].getValue(), res.path[i + 1].getValue());
		assert(w.has_value());
		sum += static_cast<double>(*w);
	}
	assert(std::abs(sum - static_cast<double>(res.totalCost)) < 1e-6);
}

void testAStarEdgeCasesAndHeuristics() {
	DirectedGraph<TX, double> g;
	for (int x = 0; x < 4; ++x) {
		for (int y = 0; y < 4; ++y) {
			int id = y * 4 + x;
			g.addVertex(id, {static_cast<double>(x), static_cast<double>(y), 0.0}, id);
		}
	}
	for (int x = 0; x < 4; ++x) {
		for (int y = 0; y < 4; ++y) {
			int id = y * 4 + x;
			if (x + 1 < 4) g.addEdge(id, id + 1, 1.0);
			if (y + 1 < 4) g.addEdge(id, id + 4, 1.0);
			if (x + 1 < 4 && y + 1 < 4) g.addEdge(id, id + 5, std::sqrt(2.0));
		}
	}

	// Caso start == goal
	auto selfRes = astar(g, 0, 0, GraphHeuristics::Euclidean3D{});
	assert(selfRes.found && std::abs(selfRes.totalCost) < 1e-9 && selfRes.path.size() == 1);

	auto selfBi = astar_bidirectional_parallel(g, 0, 0, GraphHeuristics::Euclidean3D{});
	assert(selfBi.found && std::abs(selfBi.totalCost) < 1e-9 && selfBi.path.size() == 1);

	// Vértice inexistente
	auto missing = astar(g, 0, 999, GraphHeuristics::Euclidean3D{});
	assert(!missing.found);

	// Inalcanzable en grafo dirigido (de 15 a 0)
	auto unreachSeq = astar(g, 15, 0, GraphHeuristics::Euclidean3D{});
	auto unreachBi  = astar_bidirectional_parallel(g, 15, 0, GraphHeuristics::Euclidean3D{});
	assert(!unreachSeq.found);
	assert(!unreachBi.found);

	// Diagonal óptima (0,0) -> (3,3) = 3 * sqrt(2)
	auto rEuc = astar(g, 0, 15, GraphHeuristics::Euclidean3D{});
	auto rOct = astar(g, 0, 15, GraphHeuristics::Octile3D{});
	auto rDij = astar(g, 0, 15, GraphHeuristics::ZeroHeuristic{});
	auto rBi  = astar_bidirectional_parallel(g, 0, 15, GraphHeuristics::Euclidean3D{});

	verifyPathCost(g, rEuc, 0, 15);
	verifyPathCost(g, rOct, 0, 15);
	verifyPathCost(g, rDij, 0, 15);
	verifyPathCost(g, rBi, 0, 15);
	assert(std::abs(rEuc.totalCost - 3.0 * std::sqrt(2.0)) < 1e-6);
	assert(std::abs(rOct.totalCost - rDij.totalCost) < 1e-6);
	assert(std::abs(rBi.totalCost - rDij.totalCost) < 1e-6);

	// Grid ortogonal 4-vecinos con Manhattan3D
	UndirectedGraph<TX, double> grid;
	for (int x = 0; x < 4; ++x) {
		for (int y = 0; y < 4; ++y) {
			int id = y * 4 + x;
			grid.addVertex(id, {static_cast<double>(x), static_cast<double>(y), 0.0}, id);
			if (x > 0) grid.addEdge(id, id - 1, 1.0);
			if (y > 0) grid.addEdge(id, id - 4, 1.0);
		}
	}
	auto rMan = astar(grid, 0, 15, GraphHeuristics::Manhattan3D{});
	verifyPathCost(grid, rMan, 0, 15);
	assert(std::abs(rMan.totalCost - 6.0) < 1e-6);
}

void testRandomGraphsOptimality() {
	std::mt19937 rng(42);
	std::uniform_real_distribution<double> coordDist(0.0, 100.0);
	std::uniform_real_distribution<double> extraDist(0.0, 25.0);
	std::uniform_int_distribution<int> nodeDist(0, 29);

	for (int trial = 0; trial < 30; ++trial) {
		DirectedGraph<TX, double> dg;
		UndirectedGraph<TX, double> ug;
		for (TX i = 0; i < 30; ++i) {
			GraphCoord3D p{coordDist(rng), coordDist(rng), coordDist(rng)};
			dg.addVertex(i, p, i);
			ug.addVertex(i, p, i);
		}
		for (int e = 0; e < 95; ++e) {
			TX u = nodeDist(rng);
			TX v = nodeDist(rng);
			if (u == v) continue;
			double dist = dg.getVertexPos(u)->distanceTo(*dg.getVertexPos(v));
			double w = dist + extraDist(rng); // >= distancia euclidiana -> heurística admisible y consistente
			dg.addEdge(u, v, w);
			ug.addEdge(u, v, w);
		}

		for (int q = 0; q < 3; ++q) {
			TX s = nodeDist(rng), t = nodeDist(rng);
			auto dijD = astar(dg, s, t, GraphHeuristics::ZeroHeuristic{});
			auto seqD = astar(dg, s, t, GraphHeuristics::Euclidean3D{});
			auto biD  = astar_bidirectional_parallel(dg, s, t, GraphHeuristics::Euclidean3D{});
			assert(dijD.found == seqD.found);
			assert(dijD.found == biD.found);
			if (dijD.found) {
				verifyPathCost(dg, seqD, s, t);
				verifyPathCost(dg, biD, s, t);
				assert(std::abs(seqD.totalCost - dijD.totalCost) < 1e-6);
				assert(std::abs(biD.totalCost - dijD.totalCost) < 1e-6);
			}

			auto dijU = astar(ug, s, t, GraphHeuristics::ZeroHeuristic{});
			auto seqU = astar(ug, s, t, GraphHeuristics::Euclidean3D{});
			auto biU  = astar_bidirectional_parallel(ug, s, t, GraphHeuristics::Euclidean3D{});
			assert(dijU.found == seqU.found);
			assert(dijU.found == biU.found);
			if (dijU.found) {
				verifyPathCost(ug, seqU, s, t);
				verifyPathCost(ug, biU, s, t);
				assert(std::abs(seqU.totalCost - dijU.totalCost) < 1e-6);
				assert(std::abs(biU.totalCost - dijU.totalCost) < 1e-6);
			}
		}
	}
}

void testConcurrencyAndBatch() {
	DirectedGraph<TX, double> g;
	constexpr int N = 120;
	constexpr int T = 6;

	std::cout << "  [3a] addVertex concurrent...\n" << std::flush;
	{
		std::vector<std::thread> workers;
		for (int t = 0; t < T; ++t) {
			workers.emplace_back([&, t]() {
				for (int i = t; i < N; i += T) {
					g.addVertex(i, {static_cast<double>(i % 12), static_cast<double>(i / 12), static_cast<double>(i % 5)}, i);
				}
			});
		}
		for (auto& w : workers) w.join();
	}
	assert(g.vertexCount() == N);
	std::cout << "  [3b] addEdge concurrent...\n" << std::flush;

	// 2. Inserción concurrente de aristas
	std::vector<std::pair<TX, TX>> edgeList;
	for (int i = 0; i + 1 < N; ++i) {
		edgeList.emplace_back(i, i + 1);
		if (i + 12 < N) edgeList.emplace_back(i, i + 12);
	}
	{
		std::vector<std::thread> workers;
		for (int t = 0; t < T; ++t) {
			workers.emplace_back([&, t]() {
				for (size_t idx = static_cast<size_t>(t); idx < edgeList.size(); idx += T) {
					auto [u, v] = edgeList[idx];
					double d = g.getVertexPos(u)->distanceTo(*g.getVertexPos(v));
					g.addEdge(u, v, d + 0.5);
				}
			});
		}
		for (auto& w : workers) w.join();
	}
	assert(g.edgeCount() == edgeList.size());
	std::cout << "  [3c] astar_batch_parallel...\n" << std::flush;

	// 3. Batch paralelo vs consultas secuenciales
	std::vector<std::pair<TX, TX>> queries;
	for (int i = 0; i < 24; ++i) {
		queries.emplace_back(i, N - 1 - (i % 7));
	}
	auto batchRes = astar_batch_parallel(g, queries, GraphHeuristics::Euclidean3D{}, 4);
	assert(batchRes.size() == queries.size());
	for (size_t i = 0; i < queries.size(); ++i) {
		auto expected = astar(g, queries[i].first, queries[i].second, GraphHeuristics::Euclidean3D{});
		assert(batchRes[i].found == expected.found);
		if (expected.found) {
			verifyPathCost(g, batchRes[i], queries[i].first, queries[i].second);
			assert(std::abs(batchRes[i].totalCost - expected.totalCost) < 1e-6);
		}
	}

	std::cout << "  [3d] concurrent readers + writer...\n" << std::flush;
	// 4. Lectores A* concurrentes y escritores concurrentes sobre el mismo grafo
	std::atomic<bool> stopReaders{false};
	std::atomic<int> readerRuns{0};
	std::vector<std::thread> readers;
	for (int r = 0; r < 3; ++r) {
		readers.emplace_back([&]() {
			while (!stopReaders.load(std::memory_order_relaxed)) {
				auto res = astar(g, 0, N - 1, GraphHeuristics::Euclidean3D{});
				if (res.found) {
					assert(res.path.size() >= 2);
				}
				readerRuns.fetch_add(1, std::memory_order_relaxed);
				std::this_thread::sleep_for(std::chrono::microseconds(150));
			}
		});
	}
	std::thread writer([&]() {
		for (int i = 0; i < 40; ++i) {
			g.addEdge(i, (i + 7) % N, 10.0 + i * 0.1);
			std::this_thread::sleep_for(std::chrono::microseconds(50));
		}
	});
	writer.join();
	stopReaders.store(true, std::memory_order_relaxed);
	for (auto& rd : readers) rd.join();
	assert(readerRuns.load() >= 0);
}

} // namespace

int main() {
	std::cout << "[1/3] A* edge cases and heuristics...\n" << std::flush;
	testAStarEdgeCasesAndHeuristics();
	std::cout << "[2/3] Random graphs optimality (A* vs Bidirectional vs Dijkstra)...\n" << std::flush;
	testRandomGraphsOptimality();
	std::cout << "[3/3] Concurrency and parallel batch A*...\n" << std::flush;
	testConcurrencyAndBatch();
	std::cout << "[PASS] test_graph_astar_concurrency\n";
	return 0;
}
