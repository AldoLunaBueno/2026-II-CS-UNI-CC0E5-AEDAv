/**
 * @file test_btree_family.cpp
 * @brief Pruebas unitarias e invariantes estructurales para BTree, BStarTree y BPlusTree.
 */

#include "../../../src/containers/trees/b_plus_tree.h"
#include "../../../src/containers/trees/b_star_tree.h"
#include "../../../src/containers/trees/b_tree.h"
#include "../../../src/utilities/clipped_graph_renderer.h"
#include "../../../src/utilities/layouts/b_tree_layout.h"

#include <algorithm>
#include <cassert>
#include <iostream>
#include <numeric>
#include <optional>
#include <random>
#include <sstream>
#include <vector>

namespace {

enum class TreeKind { ClassicB, BStar, BPlus };

template <typename Tree>
void verifyPage(const typename Tree::Page *p, const Tree &tree, TreeKind kind, int depth,
				int &leafDepth, long &totalDataKeys,
				std::optional<typename Tree::value_type> lo,
				std::optional<typename Tree::value_type> hi,
				std::vector<const typename Tree::Page *> &dfsLeaves) {
	using Compare = typename Tree::Compare;
	Compare cmp;
	assert(p != nullptr);

	const bool isRoot = (p == tree.getRoot());
	const TX order    = tree.getOrder();
	const TX maxK     = (kind == TreeKind::BStar && isRoot) ? (2 * order + 1) : order;
	const TX minK     = isRoot ? ((kind == TreeKind::BStar && !p->isLeaf()) ? 2 : 0)
							   : ((kind == TreeKind::BStar) ? (2 * order) / 3 : order / 2);

	assert(p->m_keyCount >= minK);
	assert(p->m_keyCount <= maxK);

	// Claves ordenadas dentro de la página y dentro de (lo, hi)
	for (TX i = 0; i < p->m_keyCount; ++i) {
		const auto &k = p->m_keys[i].getValue();
		if (i > 0) {
			const auto &prev = p->m_keys[i - 1].getValue();
			if (tree.isUnique()) assert(cmp(prev, k));
			else assert(!cmp(k, prev));
		}
		if (lo.has_value()) {
			if (kind == TreeKind::BPlus) assert(!cmp(k, *lo)); // k >= *lo
			else if (tree.isUnique()) assert(cmp(*lo, k));
			else assert(!cmp(k, *lo));
		}
		if (hi.has_value()) {
			if (kind == TreeKind::BPlus && !tree.isUnique()) assert(!cmp(*hi, k));
			else if (kind == TreeKind::BPlus) assert(cmp(k, *hi)); // k < *hi
			else if (tree.isUnique()) assert(cmp(k, *hi));
			else assert(!cmp(*hi, k));
		}
	}

	if (p->isLeaf()) {
		if (leafDepth == -1) leafDepth = depth;
		assert(depth == leafDepth);
		for (TX i = 0; i <= p->m_keyCount; ++i) assert(p->m_subPages[i] == nullptr);
		totalDataKeys += p->m_keyCount;
		dfsLeaves.push_back(p);
	} else {
		if (kind != TreeKind::BPlus) totalDataKeys += p->m_keyCount;
		for (TX i = 0; i <= p->m_keyCount; ++i) {
			auto childLo = (i == 0) ? lo : std::optional<typename Tree::value_type>(p->m_keys[i - 1].getValue());
			auto childHi = (i == p->m_keyCount) ? hi : std::optional<typename Tree::value_type>(p->m_keys[i].getValue());
			verifyPage(p->m_subPages[i], tree, kind, depth + 1, leafDepth, totalDataKeys,
					   childLo, childHi, dfsLeaves);
		}
	}
}

template <typename Tree>
void verifyInvariants(const Tree &tree, TreeKind kind) {
	const auto *root = tree.getRoot();
	if (tree.size() == 0) {
		assert(tree.begin() == tree.end());
		assert(tree.rbegin() == tree.rend());
		assert(tree.height() == 1);
		return;
	}
	assert(root != nullptr);

	int leafDepth      = -1;
	long totalDataKeys = 0;
	std::vector<const typename Tree::Page *> dfsLeaves;
	verifyPage(root, tree, kind, 1, leafDepth, totalDataKeys, std::nullopt, std::nullopt, dfsLeaves);

	assert(leafDepth == tree.height());
	assert(totalDataKeys == tree.size());

	if constexpr (requires { tree.getFirstLeaf(); }) {
		const auto *first = tree.getFirstLeaf();
		const auto *last  = tree.getLastLeaf();
		assert(first != nullptr && last != nullptr);
		assert(first->m_pPrev == nullptr);
		assert(last->m_pNext == nullptr);

		std::vector<const typename Tree::Page *> chainLeaves;
		const typename Tree::Page *prev = nullptr;
		for (const auto *cur = first; cur != nullptr; cur = cur->m_pNext) {
			assert(cur->m_pPrev == prev);
			chainLeaves.push_back(cur);
			prev = cur;
		}
		assert(prev == last);
		assert(chainLeaves == dfsLeaves);
	}
}

template <typename Tree>
void testMixinsAndCopyMove(TreeKind kind, TX order) {
	const char *keys = "D1XJ2xTg8zKL9AhijOPQcEowRSp0NbW567BUfCqrs4FdtYZakHIuvGV3eMylmn";
	Tree t(order);
	std::vector<char> expected;
	for (TX i = 0; keys[i]; ++i) {
		assert(t.insert(keys[i], i * i));
		expected.push_back(keys[i]);
	}
	// Duplicado rechazado cuando unique = true
	assert(!t.insert('A', 999));

	std::sort(expected.begin(), expected.end(), typename Tree::Compare{});
	verifyInvariants(t, kind);

	// Forward & Backward iterators
	std::vector<char> fwd, bwd;
	for (const auto &n : t) fwd.push_back(n.getValue());
	for (const auto &n : t.reversed()) bwd.push_back(n.getValue());
	std::reverse(bwd.begin(), bwd.end());
	assert(fwd == expected);
	assert(bwd == expected);

	// Search
	for (TX i = 0; keys[i]; ++i) {
		assert(t.search(keys[i]) == i * i);
	}
	assert(t.search('?') == -1);

	// Callable::call & Reversible::rcall
	long sumRefs = 0;
	t.call([&](const auto &n) { sumRefs += n.getRef(); });
	long rSumRefs = 0;
	t.rcall([&](const auto &n) { rSumRefs += n.getRef(); });
	assert(sumRefs == rSumRefs);

	// Searchable::FirstThat
	auto &hit = t.FirstThat([](const auto &n) { return n.getValue() == 'Z'; });
	assert(hit.getValue() == 'Z');

	// Printable (<<) & Readable (>>) round-trip
	std::stringstream ss;
	ss << t;
	Tree fromStream(order);
	ss >> fromStream;
	assert(fromStream.size() == t.size());
	verifyInvariants(fromStream, kind);
	std::vector<char> streamVals;
	for (const auto &n : fromStream) streamVals.push_back(n.getValue());
	assert(streamVals == expected);

	// Copy & Move
	Tree copy(t);
	assert(copy.size() == t.size());
	verifyInvariants(copy, kind);

	Tree moved(std::move(copy));
	assert(moved.size() == t.size());
	assert(copy.size() == 0);
	verifyInvariants(moved, kind);

	// Move assignment + reuse of moved-from tree
	Tree movedAssign(order);
	movedAssign = std::move(moved);
	assert(movedAssign.size() == t.size());
	verifyInvariants(movedAssign, kind);
	assert(copy.insert('!', 7));
	assert(copy.search('!') == 7);
	verifyInvariants(copy, kind);

	// Applicable::ApplyFunction + rebuild()
	Tree numTree(order);
	for (int i = 1; i <= 20; ++i) numTree.insert(static_cast<char>('a' + i - 1), i);
	// Invertir orden alfabético mutando claves -> rebuild() debe restaurar orden válido
	numTree.ApplyFunction([](auto &node) {
		node.value() = static_cast<char>('z' - (node.getValue() - 'a'));
	});
	verifyInvariants(numTree, kind);
}

template <typename Tree>
void testStressOrders(TreeKind kind, const std::vector<TX> &orders) {
	using Compare = typename Tree::Compare;

	for (TX order : orders) {
		Tree t(order, true);
		std::vector<int> vals(1500);
		std::iota(vals.begin(), vals.end(), 0);
		std::mt19937 rng(100 + order);
		std::shuffle(vals.begin(), vals.end(), rng);

		for (size_t i = 0; i < vals.size(); ++i) {
			assert(t.insert(vals[i], vals[i] * 3));
			if (i % 150 == 0) verifyInvariants(t, kind);
		}
		assert(t.size() == static_cast<long>(vals.size()));
		verifyInvariants(t, kind);

		// Verificar orden completo
		std::vector<int> sortedVals = vals;
		std::sort(sortedVals.begin(), sortedVals.end(), Compare{});
		std::vector<int> got;
		got.reserve(vals.size());
		for (const auto &n : t) got.push_back(n.getValue());
		assert(got == sortedVals);

		// Eliminar TODOS los elementos en orden aleatorio diferente
		std::shuffle(vals.begin(), vals.end(), rng);
		for (size_t i = 0; i < vals.size(); ++i) {
			assert(t.remove(vals[i]));
			assert(t.search(vals[i]) == -1);
			if (i % 150 == 0) verifyInvariants(t, kind);
		}
		assert(t.size() == 0);
		assert(t.height() == 1);
		assert(!t.remove(vals[0]));
		verifyInvariants(t, kind);

		// Re-insertar después de vaciar completamente
		for (int i = 0; i < 100; ++i) assert(t.insert(i, i));
		assert(t.size() == 100);
		verifyInvariants(t, kind);
	}
}

template <typename Tree>
void testDuplicates(TreeKind kind, TX order) {
	Tree t(order, false);
	std::vector<int> expected;
	for (int rep = 0; rep < 4; ++rep) {
		for (int v = 0; v < 40; ++v) {
			assert(t.insert(v, rep * 100 + v));
			expected.push_back(v);
		}
	}
	std::sort(expected.begin(), expected.end(), typename Tree::Compare{});
	assert(t.size() == static_cast<long>(expected.size()));
	verifyInvariants(t, kind);

	std::vector<int> got;
	for (const auto &n : t) got.push_back(n.getValue());
	assert(got == expected);

	// Eliminar la mitad de las ocurrencias duplicadas
	for (int rep = 0; rep < 2; ++rep) {
		for (int v = 0; v < 40; ++v) {
			assert(t.remove(v));
		}
	}
	assert(t.size() == 80);
	verifyInvariants(t, kind);
}

void testBPlusLowerBound() {
	BPlusTree<BPlusTreeAscTraits<int>> bpt(4, true);
	assert(bpt.lower_bound(10) == bpt.end());

	for (int v = 0; v < 200; v += 2) {
		assert(bpt.insert(v, v * 10));
	}
	verifyInvariants(bpt, TreeKind::BPlus);

	// Menor al mínimo -> primer elemento (0)
	auto itMin = bpt.lower_bound(-50);
	assert(itMin != bpt.end() && (*itMin).getValue() == 0);

	// Exacto (42)
	auto itExact = bpt.lower_bound(42);
	assert(itExact != bpt.end() && (*itExact).getValue() == 42);

	// Intermedio (43 -> 44)
	auto itMid = bpt.lower_bound(43);
	assert(itMid != bpt.end() && (*itMid).getValue() == 44);

	// Mayor al máximo -> end()
	assert(bpt.lower_bound(999) == bpt.end());

	// Rango [50, 70]
	std::vector<int> range;
	for (auto it = bpt.lower_bound(50); it != bpt.end() && (*it).getValue() <= 70; ++it) {
		range.push_back((*it).getValue());
	}
	assert(range.size() == 11);
	assert(range.front() == 50 && range.back() == 70);

	// Con duplicados (unique = false) debe apuntar a la PRIMERA ocurrencia
	BPlusTree<BPlusTreeAscTraits<int>> dup(3, false);
	for (int r = 0; r < 6; ++r) {
		for (int v = 0; v < 20; ++v) dup.insert(v, r);
	}
	for (int v = 0; v < 20; ++v) {
		int count = 0;
		for (auto it = dup.lower_bound(v); it != dup.end() && (*it).getValue() == v; ++it) {
			++count;
		}
		assert(count == 6);
	}
}

template <typename Tree>
long countPages(const typename Tree::Page *p) {
	if (!p || p->m_keyCount == 0) return 0;
	long total = 1;
	if (!p->isLeaf()) {
		for (TX i = 0; i <= p->m_keyCount; ++i) {
			total += countPages<Tree>(p->m_subPages[i]);
		}
	}
	return total;
}

template <typename Tree>
void checkVisualGraphNoOverlap(const VisualGraph &g, long expectedPages, bool expectLeafLinks) {
	assert(static_cast<long>(g.nodes.size()) == expectedPages);
	if (expectedPages == 0) {
		assert(g.edges.size() == 0);
		return;
	}

	std::vector<VisualNode> nodes;
	nodes.reserve(g.nodes.size());
	for (const auto &item : g.nodes) nodes.push_back(item.getValue());

	// Agrupar por fila y verificar cero colisiones horizontales
	std::sort(nodes.begin(), nodes.end(), [](const VisualNode &a, const VisualNode &b) {
		return (a.y != b.y) ? (a.y < b.y) : (a.x < b.x);
	});
	for (size_t i = 1; i < nodes.size(); ++i) {
		if (nodes[i].y == nodes[i - 1].y) {
			TX prevRight = nodes[i - 1].x + static_cast<TX>(visible_length(nodes[i - 1].label));
			assert(prevRight < nodes[i].x);
		}
	}

	long leafLinks = 0;
	for (const auto &item : g.edges) {
		const auto &e = item.getValue();
		if (e.kind == EdgeKind::LeafLink) {
			++leafLinks;
			if (g.routing == EdgeRouting::OrthogonalVertical) {
				auto find_n = [&](TX id) -> const VisualNode & {
					for (const auto &n : nodes) {
						if (n.id == id) return n;
					}
					assert(false);
					return nodes[0];
				};
				const auto &u = find_n(e.from_id);
				const auto &v = find_n(e.to_id);
				assert(u.y == v.y);
				TX uRight = u.x + static_cast<TX>(visible_length(u.label));
				assert(v.x - uRight >= 3);
			}
		}
	}
	if (!expectLeafLinks) assert(leafLinks == 0);
}

template <typename Tree>
void testLayoutsForTree(TreeKind kind) {
	// 1. Árbol vacío
	Tree emptyTree(3);
	for (auto style : {ConsoleLineStyle::Rounded, ConsoleLineStyle::Sharp, ConsoleLineStyle::Ascii}) {
		std::ostringstream oss;
		emptyTree.draw(VerticalBTreeLayout{}, ConsoleGraphRenderer(oss, style));
		emptyTree.draw(HorizontalBTreeLayout{}, ClippedGraphRenderer(oss, 40, 6, 0, 0, 0, 0, true, style));
	}
	assert(VerticalBTreeLayout{}(emptyTree).nodes.size() == 0);

	// 2. Altura 1 (RootLeaf)
	Tree h1(3);
	h1.insert(10, 1);
	h1.insert(20, 2);
	auto g1v = VerticalBTreeLayout{}(h1);
	auto g1h = HorizontalBTreeLayout{}(h1);
	checkVisualGraphNoOverlap<Tree>(g1v, 1, false);
	checkVisualGraphNoOverlap<Tree>(g1h, 1, false);

	// 3. Árbol multinivel
	Tree t(3);
	for (int k : {10, 20, 5, 6, 12, 30, 7, 17, 3, 25, 40, 15, 22, 35, 50, 8, 18, 28}) {
		t.insert(k, k);
	}
	long pages = countPages<Tree>(t.getRoot());
	auto gv    = VerticalBTreeLayout{}(t);
	auto gh    = HorizontalBTreeLayout{}(t);
	checkVisualGraphNoOverlap<Tree>(gv, pages, kind == TreeKind::BPlus);
	checkVisualGraphNoOverlap<Tree>(gh, pages, kind == TreeKind::BPlus);

	if (kind == TreeKind::BPlus) {
		long expectedLinks = 0;
		for (const auto &item : gv.edges) {
			if (item.getValue().kind == EdgeKind::LeafLink) ++expectedLinks;
		}
		assert(expectedLinks >= 1);
	}

	// Verificar renderizado en ConsoleGraphRenderer y ClippedGraphRenderer con todos los estilos
	for (auto style : {ConsoleLineStyle::Rounded, ConsoleLineStyle::Sharp, ConsoleLineStyle::Ascii}) {
		std::ostringstream os1, os2, os3;
		t.draw(VerticalBTreeLayout{}, ConsoleGraphRenderer(os1, style));
		t.draw(HorizontalBTreeLayout{}, ConsoleGraphRenderer(os2, style));
		t.draw(VerticalBTreeLayout{}, ClippedGraphRenderer(os3, 60, 8, 4, 0, 0, 0, true, style));
		assert(!os1.str().empty());
		assert(!os2.str().empty());
		assert(!os3.str().empty());
	}
}

void testVisualLayouts() {
	testLayoutsForTree<BTree<BTreeAscTraits<int>>>(TreeKind::ClassicB);
	testLayoutsForTree<BStarTree<BStarTreeAscTraits<int>>>(TreeKind::BStar);
	testLayoutsForTree<BPlusTree<BPlusTreeAscTraits<int>>>(TreeKind::BPlus);
}

} // namespace

int main() {
	std::cout << "[1/6] Mixins, copy/move y rebuild() en BTree, BStarTree y BPlusTree...\n";
	testMixinsAndCopyMove<BTree<BTreeAscTraits<char>>>(TreeKind::ClassicB, 3);
	testMixinsAndCopyMove<BStarTree<BStarTreeAscTraits<char>>>(TreeKind::BStar, 3);
	testMixinsAndCopyMove<BPlusTree<BPlusTreeAscTraits<char>>>(TreeKind::BPlus, 3);

	std::cout << "[2/6] Stress test AscTraits (ordenes 2..6) + invariantes estructurales...\n";
	testStressOrders<BTree<BTreeAscTraits<int>>>(TreeKind::ClassicB, {2, 3, 4, 5, 6});
	testStressOrders<BStarTree<BStarTreeAscTraits<int>>>(TreeKind::BStar, {3, 4, 5, 6});
	testStressOrders<BPlusTree<BPlusTreeAscTraits<int>>>(TreeKind::BPlus, {2, 3, 4, 5, 6});

	std::cout << "[3/6] Stress test DescTraits (std::greater) + invariantes estructurales...\n";
	testStressOrders<BTree<BTreeDescTraits<int>>>(TreeKind::ClassicB, {3, 4});
	testStressOrders<BStarTree<BStarTreeDescTraits<int>>>(TreeKind::BStar, {3, 4});
	testStressOrders<BPlusTree<BPlusTreeDescTraits<int>>>(TreeKind::BPlus, {3, 4});

	std::cout << "[4/6] Claves duplicadas (unique = false)...\n";
	testDuplicates<BTree<BTreeAscTraits<int>>>(TreeKind::ClassicB, 3);
	testDuplicates<BStarTree<BStarTreeAscTraits<int>>>(TreeKind::BStar, 3);
	testDuplicates<BPlusTree<BPlusTreeAscTraits<int>>>(TreeKind::BPlus, 3);

	std::cout << "[5/6] BPlusTree::lower_bound y escaneos por rango...\n";
	testBPlusLowerBound();

	std::cout << "[6/6] Visual layouts (VerticalBTreeLayout, HorizontalBTreeLayout) y renderizadores...\n";
	testVisualLayouts();

	std::cout << "ALL B-TREE FAMILY TESTS PASSED!\n";
	return 0;
}
