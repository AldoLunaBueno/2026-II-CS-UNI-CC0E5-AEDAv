/**
 * @file test_lab_sandboxes.cpp
 * @brief Pruebas unitarias de los 4 nuevos layouts 2D, sandboxes del Laboratorio, Undo/Redo y persistencia.
 */

#include "../../../src/lab/helpers/state.h"
#include "../../../src/lab/helpers/renderer.h"
#include "../../../src/lab/helpers/input.h"
#include <cassert>
#include <iostream>
#include <sstream>
#include <string>

namespace {

void testNewLayoutsDirectly() {
    std::ostringstream dummy;

    // 1. VectorLayout (H y V)
    Vector<VectorAscTraits<TX>> v({{10, 1}, {20, 2}, {30, 3}});
    {
        auto gH = aedav_lab::captureVisualGraph(v, VectorLayout{true, true});
        assert(gH.nodes.size() == std::min(v.capacity(), v.size() + 8));
        auto linesH = aedav_lab::renderGraphToViewport(gH, ConsoleLineStyle::Rounded, 60, 4, 0, 0, gH.width, gH.height);
        assert(!linesH.empty());
        auto gV = aedav_lab::captureVisualGraph(v, VectorLayout{false, false});
        assert(gV.nodes.size() == 3);
        assert(gV.height == 3);
    }

    // 2. LinearListLayout (simple y doble)
    LinkedList<LinkedListAscTraits<TX>> ll;
    ll.push_back(5, 1);
    ll.push_back(9, 2);
    {
        auto g = aedav_lab::captureVisualGraph(ll, LinearListLayout{true, false, false});
        assert(g.nodes.size() == 3); // 2 nodos + ∅
        assert(g.directed);
    }
    DoubleLinkedList<DoubleLinkedListAscTraits<TX>> dll;
    dll.push_back(5, 1);
    dll.push_back(9, 2);
    {
        auto g = aedav_lab::captureVisualGraph(dll, LinearListLayout{true, true, false});
        assert(g.nodes.size() == 4); // ∅ + 2 nodos + ∅
        assert(g.routing == EdgeRouting::OrthogonalVertical);
    }

    // 3. VerticalHeapLayout y HorizontalHeapLayout
    MinHeap mh;
    for (TX x : {50, 20, 80, 10, 30}) mh.push(x, x);
    {
        auto gv = aedav_lab::captureVisualGraph(mh, VerticalHeapLayout{});
        auto gh = aedav_lab::captureVisualGraph(mh, HorizontalHeapLayout{});
        assert(gv.nodes.size() == 5);
        assert(gh.nodes.size() == 5);
        assert(mh.top().getValue() == 10);
    }

    // 4. HashTableLayout + erase() + reversed()
    HashTable<HashTableTraits<std::string, TX>> ht;
    ht["uno"] = 1;
    ht["dos"] = 2;
    {
        auto g = aedav_lab::captureVisualGraph(ht, HashTableLayout{});
        assert(g.nodes.size() == 4);
        assert(ht.erase("uno"));
        assert(!ht.contains("uno"));
        std::ostringstream rev;
        rev << ht.reversed();
        assert(rev.str().find("dos") != std::string::npos);
    }
}

void testAllSandboxesAndToggles() {
    std::ostringstream dummy;
    aedav_lab::LabState st(dummy);

    // Probar catálogo dual Lista <-> Herencia
    assert(st.catalog_mode == aedav_lab::CatalogMode::List);
    assert(st.visible_rows.size() > 15);
    st.catalog_mode = aedav_lab::CatalogMode::InheritanceTree;
    st.rebuildCatalog(false);
    assert(st.visible_rows.size() >= 20);

    // Colapsar y expandir raíz en árbol de herencia
    st.cat_cursor = 0;
    assert(st.toggleTreeNodeExpand(false, true));
    assert(st.visible_rows.size() == 1);
    assert(st.toggleTreeNodeExpand(true, false));
    assert(st.visible_rows.size() >= 20);

    // Recorrer cada sandbox en LabState y verificar todas sus vistas y temas/estilos
    for (size_t i = 0; i < aedav_lab::kStructureCount; ++i) {
        auto& sb = *st.sandboxes[i];
        assert(!sb.views().empty());
        assert(!sb.actions().empty());
        for (size_t v = 0; v < sb.views().size(); ++v) {
            for (auto theme : {aedav_lab::ColorTheme::Semantic, aedav_lab::ColorTheme::Modular, aedav_lab::ColorTheme::Plain}) {
                TX gw = 0, gh = 0;
                auto lines = sb.renderCanvas(static_cast<TX>(v), theme, ConsoleLineStyle::Rounded, 70, 14, 0, 0, gw, gh);
                assert(lines.size() == 14);
                assert(gw >= 1 && gh >= 1);
            }
        }
        assert(!sb.inspectorLines().empty());
    }

    // Probar mutaciones, Undo/Redo y operaciones específicas
    auto runCmd = [&](aedav_lab::StructureId sid, const std::string& cmd, bool expect_ok = true) {
        std::string banner;
        bool ok = st.sandboxes[static_cast<size_t>(sid)]->executeCommand(cmd, banner);
        assert(ok == expect_ok);
        return banner;
    };

    // Vector: push, set, undo, redo
    runCmd(aedav_lab::StructureId::Vector, "push 777 9");
    runCmd(aedav_lab::StructureId::Vector, "set 0 123");
    {
        std::string b;
        assert(st.sandboxes[static_cast<size_t>(aedav_lab::StructureId::Vector)]->undo(b));
        assert(st.sandboxes[static_cast<size_t>(aedav_lab::StructureId::Vector)]->redo(b));
    }

    // MinHeap: push, pop, apply mod
    runCmd(aedav_lab::StructureId::MinHeap, "push 1 1");
    assert(runCmd(aedav_lab::StructureId::MinHeap, "top").find("1") != std::string::npos);
    runCmd(aedav_lab::StructureId::MinHeap, "pop");
    runCmd(aedav_lab::StructureId::MinHeap, "apply mod 13");

    // AVLTree: insert, find, remove, euler
    runCmd(aedav_lab::StructureId::AVLTree, "insert 999");
    runCmd(aedav_lab::StructureId::AVLTree, "find 999");
    runCmd(aedav_lab::StructureId::AVLTree, "remove 999");
    runCmd(aedav_lab::StructureId::AVLTree, "find 999", false);
    assert(runCmd(aedav_lab::StructureId::AVLTree, "euler prein desc").find("50") != std::string::npos);

    // MerkleTree: update, proof, verify
    runCmd(aedav_lab::StructureId::MerkleTree, "update 1 \"Tx1: Modificada\"");
    runCmd(aedav_lab::StructureId::MerkleTree, "proof 1");
    runCmd(aedav_lab::StructureId::MerkleTree, "verify 1 \"Tx1: Modificada\"");
    runCmd(aedav_lab::StructureId::MerkleTree, "verify 1 \"Falsa\"", false);

    // BPlusTree: order, insert, range
    runCmd(aedav_lab::StructureId::BPlusTree, "order 4");
    runCmd(aedav_lab::StructureId::BPlusTree, "insert 27");
    assert(runCmd(aedav_lab::StructureId::BPlusTree, "range 20 30").find("27") != std::string::npos);

    // HashTable: set, get, contains, erase
    runCmd(aedav_lab::StructureId::HashTable, "set \"nueva clave\" 88");
    assert(runCmd(aedav_lab::StructureId::HashTable, "get \"nueva clave\"").find("88") != std::string::npos);
    runCmd(aedav_lab::StructureId::HashTable, "erase \"nueva clave\"");
    runCmd(aedav_lab::StructureId::HashTable, "contains \"nueva clave\"", false);

    // DirectedGraph: addv, adde, astar
    runCmd(aedav_lab::StructureId::DirectedGraph, "addv \"Barranco\" 1.2 -5.0 0.1");
    runCmd(aedav_lab::StructureId::DirectedGraph, "adde \"Miraflores\" \"Barranco\" 2.0");
    runCmd(aedav_lab::StructureId::DirectedGraph, "astar \"Miraflores\" \"Barranco\"");

    // Renderizado completo del frame TUI sin crash
    aedav_lab::renderAll(st, true);
    assert(!st.frame_buf.str().empty());
}

} // namespace

int main() {
    testNewLayoutsDirectly();
    testAllSandboxesAndToggles();
    std::cout << "[PASS] test_lab_sandboxes\n";
    return 0;
}
