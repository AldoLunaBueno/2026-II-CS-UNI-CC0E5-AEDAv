/**
 * @file catalog.h
 * @ingroup lab
 * @brief Generadores del catálogo dual: Lista por familias y Árbol de Herencia C++23 expandible.
 */

#ifndef __LAB_CATALOG_H__
#define __LAB_CATALOG_H__

#include "types.h"
#include <array>
#include <string>
#include <vector>

namespace aedav_lab {

struct InheritNodeDef {
    StructureId id;
    std::string label;
    std::string tag;
    std::vector<size_t> children;
};

inline const std::vector<InheritNodeDef>& inheritanceDefinitions() {
    static const std::vector<InheritNodeDef> defs = {
        /* 0  */ {StructureId::ArchIterableCore,      "IterableCore<Traits>",      "abstract",  {1, 2, 3}},
        /* 1  */ {StructureId::ArchBaseView,          "BaseView (O(1))",           "view",      {}},
        /* 2  */ {StructureId::ArchMixins,            "Mixins (7)",                "CRTP/virt", {}},
        /* 3  */ {StructureId::ArchContainerCore,     "ContainerCore<Traits>",     "mutex",     {4}},
        /* 4  */ {StructureId::ArchGeneralContainer,  "GeneralContainer",          "variadic",  {5, 6, 10, 13, 16, 19, 20}},
        /* 5  */ {StructureId::Vector,                "Vector<TX>",                "array",     {}},
        /* 6  */ {StructureId::LinkedList,            "LinkedList<TX>",            "list",      {7, 8}},
        /* 7  */ {StructureId::DoubleLinkedList,      "DoubleLinkedList",          "prev",      {9}},
        /* 8  */ {StructureId::CircularLinkedList,    "CircularLinkedList",        "cycle",     {9}},
        /* 9  */ {StructureId::CircularDoubleLinkedList, "CircularDoubleList",     "◆Diamante", {}},
        /* 10 */ {StructureId::MinHeap,               "BaseHeap (comp. Vector)",   "heap",      {11, 12}},
        /* 11 */ {StructureId::MinHeap,               "MinHeap",                   "std::less", {}},
        /* 12 */ {StructureId::MaxHeap,               "MaxHeap",                   "greater",   {}},
        /* 13 */ {StructureId::BinaryTree,            "BinaryTree<TX>",            "Euler",     {14, 15}},
        /* 14 */ {StructureId::AVLTree,               "AVLTree<TX>",               "bf∈[-1,1]", {}},
        /* 15 */ {StructureId::MerkleTree,            "MerkleTree<>",              "RFC6962",   {}},
        /* 16 */ {StructureId::BTree,                 "BTree<TX>",                 "1/2",       {17, 18}},
        /* 17 */ {StructureId::BStarTree,             "BStarTree<TX>",             "2/3 2→3",   {}},
        /* 18 */ {StructureId::BPlusTree,             "BPlusTree<TX>",             "leaves◄►",  {}},
        /* 19 */ {StructureId::HashTable,             "HashTable (comp. AVL)",     "K↦V",       {}},
        /* 20 */ {StructureId::DirectedGraph,         "BaseGraph (comp. AVL+Vec)", "rwMutex",   {21, 22}},
        /* 21 */ {StructureId::DirectedGraph,         "DirectedGraph",             "A* / VTK",  {}},
        /* 22 */ {StructureId::UndirectedGraph,       "UndirectedGraph",           "simétrico", {}},
    };
    return defs;
}

inline std::vector<CatalogRow> buildListCatalog() {
    std::vector<CatalogRow> rows;
    auto addHeader = [&](const std::string& title) {
        rows.push_back(CatalogRow{true, StructureId::Vector, title, "", 0, false, true});
    };
    auto addItem = [&](StructureId id, const std::string& name, const std::string& tag = "") {
        rows.push_back(CatalogRow{false, id, name, tag, 0, false, true});
    };

    addHeader("Secuenciales y Listas");
    addItem(StructureId::Vector,                   "Vector",              "array");
    addItem(StructureId::LinkedList,               "LinkedList",          "simple");
    addItem(StructureId::DoubleLinkedList,         "DoubleLinkedList",    "doble");
    addItem(StructureId::CircularLinkedList,       "CircularLinkedList",  "ciclo");
    addItem(StructureId::CircularDoubleLinkedList, "CircularDoubleList",  "◆ doble");

    addHeader("Montículos y Binarios");
    addItem(StructureId::MinHeap,    "MinHeap",    "min");
    addItem(StructureId::MaxHeap,    "MaxHeap",    "max");
    addItem(StructureId::BinaryTree, "BinaryTree", "BST");
    addItem(StructureId::AVLTree,    "AVLTree",    "AVL");
    addItem(StructureId::MerkleTree, "MerkleTree", "hash");

    addHeader("Familia B-Tree");
    addItem(StructureId::BTree,     "BTree",     "M");
    addItem(StructureId::BStarTree, "BStarTree", "2/3");
    addItem(StructureId::BPlusTree, "BPlusTree", "hojas◄►");

    addHeader("Asociativos y Grafos");
    addItem(StructureId::HashTable,       "HashTable",       "K↦V");
    addItem(StructureId::DirectedGraph,   "DirectedGraph",   "A*/VTK");
    addItem(StructureId::UndirectedGraph, "UndirectedGraph", "no-dir");

    addHeader("Arquitectura C++23");
    addItem(StructureId::ArchIterableCore,     "IterableCore",     "base");
    addItem(StructureId::ArchContainerCore,    "ContainerCore",    "mutex");
    addItem(StructureId::ArchGeneralContainer, "GeneralContainer", "mixins");
    addItem(StructureId::ArchBaseView,         "BaseView",         "O(1)");
    addItem(StructureId::ArchMixins,           "Mixins (7)",       "CRTP");

    return rows;
}

inline std::vector<CatalogRow> buildInheritanceCatalog(const std::array<bool, 24>& expanded_nodes,
                                                      std::vector<size_t>& out_node_indices) {
    const auto& defs = inheritanceDefinitions();
    std::vector<CatalogRow> rows;
    out_node_indices.clear();

    auto dfs = [&](auto& self, size_t idx, TX depth, const std::string& prefix, bool is_last, bool is_root) -> void {
        const auto& def = defs[idx];
        bool has_ch = !def.children.empty();
        bool exp = (idx < expanded_nodes.size()) ? expanded_nodes[idx] : true;

        std::string branch = is_root ? "" : (is_last ? "└─" : "├─");
        std::string caret  = has_ch ? (exp ? "▾ " : "▸ ") : "· ";
        std::string line   = prefix + branch + caret + def.label;

        rows.push_back(CatalogRow{false, def.id, std::move(line), def.tag, depth, has_ch, exp});
        out_node_indices.push_back(idx);

        if (has_ch && exp) {
            std::string next_prefix = is_root ? "" : (prefix + (is_last ? "  " : "│ "));
            for (size_t i = 0; i < def.children.size(); ++i) {
                self(self, def.children[i], depth + 1, next_prefix, (i + 1 == def.children.size()), false);
            }
        }
    };

    dfs(dfs, 0, 0, "", true, true);
    return rows;
}

} // namespace aedav_lab

#endif // __LAB_CATALOG_H__
