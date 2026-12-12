/**
 * @file types.h
 * @ingroup lab
 * @brief Tipos enumerados y descriptores de UI del Laboratorio Interactivo AEDAv.
 */

#ifndef __LAB_TYPES_H__
#define __LAB_TYPES_H__

#include "../types.h"
#include <cstddef>
#include <string>
#include <vector>

namespace aedav_lab {

enum class CatalogMode : TX { List = 0, InheritanceTree = 1 };

enum class LabPane : TX { Catalog = 0, Canvas = 1, Inspector = 2, Console = 3 };

enum class ColorTheme : TX { Semantic = 0, Modular = 1, Plain = 2 };

enum class StructureId : size_t {
    ArchIterableCore = 0,
    ArchContainerCore,
    ArchGeneralContainer,
    ArchBaseView,
    ArchMixins,
    Vector,
    LinkedList,
    DoubleLinkedList,
    CircularLinkedList,
    CircularDoubleLinkedList,
    MinHeap,
    MaxHeap,
    BinaryTree,
    AVLTree,
    MerkleTree,
    BTree,
    BStarTree,
    BPlusTree,
    HashTable,
    DirectedGraph,
    UndirectedGraph,
    Count
};

inline constexpr size_t kStructureCount = static_cast<size_t>(StructureId::Count);

struct ViewModeSpec {
    std::string label;
    std::string hint;
};

struct ActionSpec {
    std::string label;
    std::string command;
    bool immediate = false;
    std::string tooltip;
};

struct CatalogRow {
    bool is_header = false;
    StructureId id = StructureId::Vector;
    std::string display;
    std::string tag;
    TX depth = 0;
    bool has_children = false;
    bool expanded = true;
};

} // namespace aedav_lab

#endif // __LAB_TYPES_H__
