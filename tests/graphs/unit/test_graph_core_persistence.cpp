/**
 * @file test_graph_core_persistence.cpp
 * @brief Pruebas unitarias de CRUD, invariantes dirigido/no dirigido, mixins y persistencia Printable/Readable en BaseGraph.
 */

#include "../../../src/containers/graphs/graph.h"
#include <cassert>
#include <cmath>
#include <iostream>
#include <sstream>
#include <string>
#include <type_traits>

namespace {

template <typename View, typename Func>
concept CanCall = requires(View& v, Func f) { v.call(f); };

template <typename View, typename Func>
concept CanApply = requires(View& v, Func f) { v.ApplyFunction(f); };

void testDirectedCrudAndInvariants() {
	DirectedGraph<TX, double> g;
	assert(g.isDirected());
	assert(g.empty());
	assert(g.vertexCount() == 0);
	assert(g.edgeCount() == 0);

	assert(g.addVertex(1, {1.0, 2.0, 3.0}, 10));
	assert(!g.addVertex(1, {4.0, 5.0, 6.0}, 10)); // Actualiza coords sin duplicar
	assert(g.getVertexPos(1) == GraphCoord3D(4.0, 5.0, 6.0));

	assert(g.addEdge(1, 2, 7.5));
	assert(g.addEdge(2, 3, 2.5));
	assert(g.addEdge(1, 1, 1.0)); // Lazo
	assert(!g.addEdge(1, 2, 3.5)); // Actualiza peso sin duplicar arista

	assert(g.vertexCount() == 3);
	assert(g.edgeCount() == 3);
	assert(g.hasVertex(1) && g.hasVertex(2) && g.hasVertex(3));
	assert(g.hasEdge(1, 2) && !g.hasEdge(2, 1));
	assert(std::abs(*g.edgeWeight(1, 2) - 3.5) < 1e-9);
	assert(!g.edgeWeight(2, 1).has_value());

	assert(g.outEdges(1).size() == 2);
	assert(g.inEdges(1).size() == 1);
	assert(g.inEdges(2).size() == 1);
	assert(g.outEdges(2).size() == 1);

	assert(g.removeEdge(1, 2));
	assert(!g.removeEdge(1, 2));
	assert(!g.hasEdge(1, 2));
	assert(g.inEdges(2).size() == 0);
	assert(g.edgeCount() == 2);

	assert(g.removeVertex(2));
	assert(!g.removeVertex(2));
	assert(g.vertexCount() == 2);
	assert(g.edgeCount() == 1); // Queda solo el lazo (1 -> 1)
	assert(!g.hasVertex(2));
	assert(g.inEdges(3).size() == 0);
}

void testUndirectedCrudAndInvariants() {
	UndirectedGraph<std::string, double> g;
	assert(!g.isDirected());

	g.addVertex("Lima Centro", {0.0, 0.0, 0.0}, 1);
	g.addVertex("San Isidro", {2.0, -1.0, 0.5}, 2);
	g.addVertex("Miraflores", {1.5, -3.5, 0.0}, 3);

	assert(g.addEdge("Lima Centro", "San Isidro", 4.2));
	assert(g.addEdge("San Isidro", "Miraflores", 3.1));
	assert(g.addEdge("Miraflores", "Miraflores", 1.0)); // Lazo no dirigido
	assert(!g.addEdge("San Isidro", "Lima Centro", 5.0)); // Misma arista no dirigida, actualiza peso

	assert(g.vertexCount() == 3);
	assert(g.edgeCount() == 3);
	assert(g.hasEdge("Lima Centro", "San Isidro"));
	assert(g.hasEdge("San Isidro", "Lima Centro"));
	assert(std::abs(*g.edgeWeight("Lima Centro", "San Isidro") - 5.0) < 1e-9);
	assert(std::abs(*g.edgeWeight("San Isidro", "Lima Centro") - 5.0) < 1e-9);

	assert(g.removeVertex("San Isidro"));
	assert(g.vertexCount() == 2);
	assert(g.edgeCount() == 1); // Solo el lazo en Miraflores
	assert(!g.hasEdge("Lima Centro", "San Isidro"));
}

void testMixinsAndCopyMove() {
	DirectedGraph<TX, double> g;
	g.addVertex(10, {1, 0, 0}, 1);
	g.addVertex(20, {2, 0, 0}, 2);
	g.addVertex(30, {3, 0, 0}, 3);
	g.addEdge(10, 20, 5.0);
	g.addEdge(20, 30, 6.0);

	// Callable y Searchable
	int visited = 0;
	g.call([&](const auto&) { ++visited; });
	assert(visited == 3);

	auto& found = g.FirstThat([](const auto& node) { return node.getValue().getKey() == 20; });
	assert(found.getValue().getKey() == 20);

	// Reversible + FilterViewMixin
	auto rev = g.reversed();
	using RevView = decltype(rev);
	auto noop = [](const auto&) {};
	static_assert(CanCall<RevView, decltype(noop)>, "RevView debe conservar Callable");
	static_assert(!CanApply<RevView, decltype(noop)>, "RevView no debe permitir ApplyFunction");

	int revCount = 0;
	g.rcall([&](const auto&) { ++revCount; });
	assert(revCount == 3);

	// Applicable + rebuild()
	g.ApplyFunction([](auto& node) {
		node.value().pos().z += 10.0;
	});
	assert(std::abs(g.getVertexPos(10)->z - 10.0) < 1e-9);

	// Copia y movimiento
	DirectedGraph<TX, double> copyG(g);
	assert(copyG.vertexCount() == 3 && copyG.edgeCount() == 2);
	assert(copyG.hasEdge(10, 20));

	DirectedGraph<TX, double> movedG(std::move(copyG));
	assert(movedG.vertexCount() == 3 && movedG.edgeCount() == 2);
	assert(copyG.vertexCount() == 0);
}

void testPersistenceRoundTrip() {
	// 1. Grafo dirigido con claves std::string (espacios y UTF-8), vértice aislado y lazo
	DirectedGraph<std::string, double> orig;
	orig.addVertex("Plaza Mayor", {-1.5, 2.25, -0.5}, 101);
	orig.addVertex("Estación \"Central\"", {3.0, 4.5, 1.0}, 102);
	orig.addVertex("Parque Árboles", {7.5, -2.0, 3.25}, 103);
	orig.addVertex("Isla Aislada", {9.0, 9.0, 9.0}, 104);

	orig.addEdge("Plaza Mayor", "Estación \"Central\"", 4.75);
	orig.addEdge("Estación \"Central\"", "Parque Árboles", 8.5);
	orig.addEdge("Parque Árboles", "Parque Árboles", 1.25);

	std::stringstream ss;
	ss << orig;

	DirectedGraph<std::string, double> restored;
	ss >> restored;

	assert(restored.vertexCount() == orig.vertexCount());
	assert(restored.edgeCount() == orig.edgeCount());
	assert(restored.hasVertex("Isla Aislada"));
	assert(restored.getVertexPos("Plaza Mayor") == GraphCoord3D(-1.5, 2.25, -0.5));
	assert(std::abs(*restored.edgeWeight("Plaza Mayor", "Estación \"Central\"") - 4.75) < 1e-9);
	assert(restored.inEdges("Estación \"Central\"").size() == 1);
	assert(restored.inEdges("Parque Árboles").size() == 2);

	// 2. Grafo vacío
	DirectedGraph<TX, double> emptyG;
	std::stringstream ssEmpty;
	ssEmpty << emptyG;
	DirectedGraph<TX, double> restoredEmpty;
	restoredEmpty.addEdge(1, 2, 1.0);
	ssEmpty >> restoredEmpty;
	assert(restoredEmpty.empty());
	assert(restoredEmpty.vertexCount() == 0);
	assert(restoredEmpty.edgeCount() == 0);

	// 3. Grafo no dirigido con TX
	UndirectedGraph<TX, double> ug;
	ug.addVertex(5, {0, 0, 0}, 5);
	ug.addVertex(1, {1, 1, 1}, 1);
	ug.addVertex(9, {2, 2, 2}, 9);
	ug.addEdge(5, 1, 2.5);
	ug.addEdge(1, 9, 3.5);

	std::stringstream ssUndir;
	ssUndir << ug;
	UndirectedGraph<TX, double> ugRestored;
	ssUndir >> ugRestored;
	assert(ugRestored.vertexCount() == 3);
	assert(ugRestored.edgeCount() == 2);
	assert(ugRestored.hasEdge(1, 5) && ugRestored.hasEdge(5, 1));
	assert(ugRestored.hasEdge(9, 1) && ugRestored.hasEdge(1, 9));
}

} // namespace

int main() {
	testDirectedCrudAndInvariants();
	testUndirectedCrudAndInvariants();
	testMixinsAndCopyMove();
	testPersistenceRoundTrip();
	std::cout << "[PASS] test_graph_core_persistence\n";
	return 0;
}
