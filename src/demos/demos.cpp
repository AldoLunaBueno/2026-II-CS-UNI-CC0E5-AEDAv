/**
 * @file demos.cpp
 * @ingroup demos
 * @brief Implementación de las funciones de demostración declaradas en `demos.h`.
 */

#include <chrono>
#include <filesystem>
#include <iostream>
#include <ostream>
#include <fstream> // ofstream para escribir en archivo
#include <sstream>
#include <string>
#include <thread>
#include <vector>
#include "../containers/vector.h"
#include "../containers/lists/linked_list.h"
#include "../containers/lists/double_linked_list.h"
#include "../containers/lists/circular_linked_list.h"
#include "../containers/lists/circular_double_linked_list.h"
#include "../containers/trees/heap.h"
#include "../containers/trees/binary_tree.h"
#include "../containers/trees/avl_tree.h"
#include "../containers/hash_table.h"
#include "../containers/trees/merkle_tree.h"
#include "../containers/trees/b_tree.h"
#include "../containers/trees/b_star_tree.h"
#include "../containers/trees/b_plus_tree.h"
#include "../containers/graphs/graph.h"
#include "../containers/graphs/astar.h"
#include "../utilities/print_colored.h"
#include "../utilities/gotoxy.h"
#include "../utilities/render.h"
#include "../utilities/clipped_graph_renderer.h"
#include "../utilities/layouts.h"
#include "../utilities/vtk_graph_viewer.h"
#include "../texcel/texcel.h"
#include "demos.h"
using namespace std;

filesystem::path OUTPUT_DIR_PATH = "output";

void init_directories() {
    try {
        if (filesystem::create_directories(OUTPUT_DIR_PATH)) {
            cout << "Carpeta" << OUTPUT_DIR_PATH << " creada exitosamente.\n";
        }
    } catch (const filesystem::filesystem_error& e) {
        cout << "Error del sistema de archivos: " << e.what() << endl;
    }
}

void AddOne(GeneralNode<TX> &node) {
    node.value() += 1;
}

template <typename T>
void AddX(GeneralNode<T> &node, T x) {
    node.value() += x;
}

void Square(GeneralNode<TX> &node) {
    node.value() *= node.value();
}

template <typename T>
void ModX(GeneralNode<T> &node, T x) {
    node.value() %= x;
}

// Predicado generico para FirstThat/call: true si el valor del nodo es
// mayor que 'threshold'. Generico en Node y T para servir tanto a
// Vector<VectorAscTraits<TX>> (int) como a Vector<VectorAscTraits<string>>.
template <typename Node, typename T>
bool IsGreaterThan(Node &node, T threshold) {
    return node.getValue() > threshold;
}

template <typename Node, typename T>
bool IsEqualTo(Node &node, T target) {
    return node.getValue() == target;
}

template <typename Node>
void PrintNode(Node &node, ostream &os) {
    os << node << " ";
}
const TX NThreads = 5;

// Inserta secuencialmente cada pareja (valor, ref) de 'values' en el
// Container, una por una. La insercion concurrente queda aislada en
// DemoRaceCondition(), que es donde se estudia esa problematica.
template <typename Container>
void InsertElements(Container &container,
                     const vector<pair<typename Container::value_type, Ref>> &values) {
    for (const auto &v : values)
        container.push_back(v.first, v.second);
}

template <typename Container>
void TestContainer(Container &container,
                    const vector<pair<typename Container::value_type, Ref>> &values,
                    const string &filename) {
    init_directories();
    InsertElements(container, values);

    // Impresion usando operador de inserción
    cout << "Container using operator<<: ";
    cout << container;
    cout << endl;

    // Escritura hacia un archivo, en modo append para acumular cada estado
    // (el archivo se deja vacio una vez al inicio, ver DemoVector)
    std::filesystem::path file_path = OUTPUT_DIR_PATH / filename;
    ofstream of(file_path, ios::app);
    of << container;
    of << endl;
    of.close();

    // Escritura en pantalla usando cout directamente (operator<<)
    cout << "Container using cout directly: ";
    cout << container << endl;
}

// Prueba los recorridos del Container hacia adelante (begin/end) y hacia
// atras (rbegin/rend) solamente, imprimiendo los elementos en cada sentido.
template <typename Container>
void TestTraversal(Container &container, const typename Container::value_type &threshold) {
    using Node      = typename Container::Node;
    using ValueType = typename Container::value_type;

    cout << "Forward traversal:  [";
    container.call(PrintNode<Node>, cout);
    cout << "]" << endl;

    cout << "Backward traversal: [";
    container.rcall(PrintNode<Node>, cout);
    cout << "]" << endl;

    cout << "Vista invertida (operator<<): " << container.reversed() << endl;

    Node &found = container.FirstThat(IsGreaterThan<Node, ValueType>, threshold);
    cout << "FirstThat (primer valor > " << threshold << "): " << found << endl;

    Node &rev_found = container.reversed().FirstThat(IsGreaterThan<Node, ValueType>, threshold);
    cout << "reversed().FirstThat (ultimo valor > " << threshold << "): " << rev_found << endl;
}

// Prueba los recorridos hacia únicamente hacia adelante, especialmente para una LinkedList
template <typename Container>
void TestForwardTraversal(Container &container, const typename Container::value_type &threshold) {
    using Node      = typename Container::Node;
    using ValueType = typename Container::value_type;

    cout << "Probar call con std::cout";
    container.call(PrintNode<Node>, cout);
    cout << endl;

    cout << "Probar iterador crudo para impresión:";
    for (auto &&node : container)
        cout << node << " ";
    cout << endl;

    Node &found = container.FirstThat(IsGreaterThan<Node, ValueType>, threshold);
    cout << "FirstThat (primer valor > " << threshold << "): " << found << endl;
}

void DemoVector() {
    cout << styled(" █ Pruebas del contenedor Vector ").pure_black().bg_bright_yellow() << "\n\n";
    // Dejamos los archivos vacios para que TestContainer acumule (append)
    // el estado del container tras cada paso
    ofstream("vector.txt", ios::trunc).close();

    // Cada elemento es una pareja (valor, ref) que e guarda en un Node;
    // el constructor initializer_list arma el Vector inicial de una vez
    Vector<VectorAscTraits<TX>> vec({{0, 10}, {1, 11}, {2, 12}, {3, 13}, {4, 14}});
    TestContainer(vec, {{5, 15}, {6, 16}, {7, 17}, {8, 18}, {9, 19}}, "vector.txt");
    TestTraversal(vec, 5);

    ofstream("vector_str.txt", ios::trunc).close();
    Vector<VectorAscTraits<string>> strVec;
    TestContainer(strVec, {{"Hello", 1}, {"World", 2}}, "vector_str.txt");
    TestTraversal(strVec, "Hello");
}


// Callable
template <typename V, typename PrinterType>
concept IsCallableWith = requires(const V& v, PrinterType p) { v.call(p, std::cout); };
// Searchable
template <typename V, typename PredType, typename KeyType>
concept IsSearchableWith = requires(const V& v, PredType pred, const KeyType& key) { v.FirstThat(pred, key); };
// Applicable
template <typename V, typename MapperFunc>
concept IsApplicableWith = requires(V& v, MapperFunc f) { v.ApplyFunction(f); };
// Printable
template <typename V>
concept IsPrintable = requires(std::ostream& os, const V& v) { os << v; };

void TestCustomVector() {
    BaseVector<VectorAscTraits<TX>, Callable, Applicable, Searchable, Reversible> 
        vec({{0, 10}, {1, 11}, {2, 12}, {3, 13}, {4, 14}});
    auto rev = vec.reversed();
    using RevView = decltype(rev);
    using Node    = typename RevView::Node;

    cout << "Si a continuación no hay mensajes de error, "
         << "el contenedor ajustó sus mixins a lo pedido por el cliente." << endl;

    // Validamos Callable
    static_assert(
        IsCallableWith<RevView, decltype(&PrintNode<Node>)>,
        "Test Fallido: RevView debería ser Callable."
    );

    // Validamos Searchable
    static_assert(
        IsSearchableWith<RevView, decltype(&IsGreaterThan<Node, TX>), TX>,
        "Test Fallido: RevView debería ser Searchable con claves TX."
    );

    // Verificamos que Applicable y Printable fallan exitosamente
    static_assert(
        !IsApplicableWith<RevView, decltype(&AddOne)>,
        "Test Fallido: RevView NO debería permitir ApplyFunction."
    );
    static_assert(
        !IsPrintable<RevView>,
        "Test Fallido: RevView NO debería conservar el comportamiento Printable."
    );
}


void DemoCustomContainer() {
    TestCustomVector();
}

// Insertamos muchos elementos (generados en un loop, no a mano)
// concurrentemente y comparamos cuantos deberian haber entrado contra
// cuantos entraron realmente. Si push_back no estuviera sincronizado
// (sin el mutex/lock_guard actual) esto perderia inserciones o crashearia;
// con el mutex protegiendo push_back/resize, deberia dar siempre 0 perdidas.
void DemoRaceCondition() {
    const size_t N = 200000;

    vector<pair<TX, Ref>> values(N);
    for (size_t i = 0; i < N; ++i)
        values[i] = {static_cast<TX>(i), static_cast<Ref>(i)};

    Vector<VectorAscTraits<TX>> vec;

    // Insercion concurrente: NThreads workers insertando en paralelo sobre
    // el mismo Vector, cada uno con un subconjunto entrelazado (stride)
    size_t n = values.size();
    vector<thread> workers;
    for (size_t t = 0; t < NThreads; ++t) {
        workers.emplace_back([&vec, &values, n, t](){
            for (size_t i = t; i < n; i += NThreads)
                vec.push_back(values[i].first, values[i].second);
        });
    }
    for (auto &worker : workers)
        worker.join();

    TXX expectedSum = 0;
    for (auto &v : values) expectedSum += v.first;

    TXX actualSum = 0;
    for (size_t i = 0; i < vec.size(); ++i) actualSum += vec[i].getValue();

    cout << "DemoRaceCondition: se esperaban " << N << " elementos, "
         << "el Vector quedo con " << vec.size() << endl;
    cout << "  suma esperada = " << expectedSum
         << ", suma obtenida = " << actualSum << endl;

    if (vec.size() != N || actualSum != expectedSum)
        cout << "  *** Race condition detectada: se perdieron inserciones (push_back / resize sin sincronizar) ***" << endl;
    else
        cout << "  No se perdio ningun elemento: el mutex de push_back/resize "
             << "sincroniza correctamente las inserciones concurrentes" << endl;
}

template <typename Container>
void TestLinkedList(Container &list, const string &filename) {
    init_directories();
    std::filesystem::path file_path = OUTPUT_DIR_PATH / filename;
    ofstream(file_path, ios::trunc).close();

    // Pruebas de push_back
    TestContainer(list, {{5, 15}, {1, 11}, {8, 18}, {3, 13}}, filename);
    TestForwardTraversal(list, 5);

    InsertElements(list, {{0, 10}, {1, 11}, {2, 12}, {3, 13}, {4, 14}});

    // Pruebas de insert
    list.insert(4, 12);
    list.insert(11, 20);
    list.insert(7, 6);
    cout << "Lista luego de hacer 3 inserts: " << list << endl;

    // Prueba de ApplyFunction
    list.ApplyFunction(AddOne);
    cout << "Lista tras usar AddOne a sus elementos: " << list << endl;
    list.ApplyFunction(AddX<TX>, TX(10));
    cout << "Lista tras usar AddX(10) a sus elementos: " << list << endl;

    // Prueba de clear
    list.clear();
    cout << "Lista luego de usar clear: " << list << endl;
    list.push_back(10, 2);
    cout << "Lista luego de un nuevo push_back: " << list << endl;

    // Prueba de lectura y asignacion (operator=)
    Container new_list;
    ifstream in(file_path);
    in >> new_list;
    in.close();
    cout << "Lista leida desde archivo: " << new_list << endl;
    TestForwardTraversal(new_list, 5);

    list = new_list;
}

template <typename DoubleContainer>
void TestDoubleLinkedListSpecifics(DoubleContainer &list) {
    TestTraversal(list, 5);

    list.clear();
    list.insert(5, 50);
    list.insert(1, 10);
    list.insert(9, 90);
    list.insert(6, 60);
    cout << "Lista tras inserts en cabeza, cola y medio: " << list << endl;
    TestTraversal(list, 5);
}

void DemoLinkedList()
{
    cout << "\n";
    cout << styled(" █ Pruebas para LinkedList ").pure_black().bg_bright_yellow() << "\n\n";
    LinkedList<LinkedListAscTraits<TX>> list;
    TestLinkedList(list, "linked_list.txt");

    cout << "\n";
    cout << styled(" █ Pruebas para DoubleLinkedList ").pure_black().bg_bright_yellow() << "\n\n";
    DoubleLinkedList<DoubleLinkedListAscTraits<TX>> dlist;
    TestLinkedList(dlist, "double_linked_list.txt");
    TestDoubleLinkedListSpecifics(dlist);

    cout << "\n";
    cout << styled(" █ Pruebas para CircularLinkedList ").pure_black().bg_bright_yellow() << "\n\n";
    CircularLinkedList<LinkedListAscTraits<TX>> clist;
    TestLinkedList(clist, "circular_linked_list.txt");

    cout << styled(" ◉ Diagrama de Lista Enlazada Circular (Personalizado con Lambda y Color): ").pure_black().bg_bright_cyan() << "\n";
    istringstream ss("[(51,15),(1,11),(8,18),(3,13),(45,16),(71,1),(28,8),(32,3),(15,5),(51,15),(1,11),(8,18),(15,5),(10,21),(81,28),(13,23)]");
    ss >> clist;
    clist.draw(
        CircularListLayout{[](const auto& node) {
            auto val = node.getValue();
            if (val > 50) {
                return styled(val).bright_red().bold().str();
            } else if (val % 2 == 0) {
                return styled(val).bright_green().bold().str();
            } else {
                return styled(val).bright_yellow().str();
            }
        }},
        ConsoleGraphRenderer(cout)
    );
    cout << endl;

    cout << "\n";
    cout << styled(" █ Pruebas para CircularDoubleLinkedList ").pure_black().bg_bright_yellow() << "\n\n";
    CircularDoubleLinkedList<DoubleLinkedListAscTraits<TX>> cdlist;
    TestLinkedList(cdlist, "circular_double_linked_list.txt");
    TestDoubleLinkedListSpecifics(cdlist);

    cout << styled(" ◉ Diagrama de Lista Circular Doblemente Enlazada (Truecolor RGB / Cyan): ").pure_black().bg_bright_cyan() << "\n";
    cdlist.draw(
        CircularListLayout{[](const auto& node) {
            auto val = node.getValue();
            return styled(val).rgb(0, 220, 255).bold().str();
        }},
        ConsoleGraphRenderer(cout)
    );
    cout << endl;
}

template <typename Heap>
void InitHeap(Heap &heap) {
    heap.push(50, 5);
    heap.push(20, 2);
    heap.push(80, 8);
    heap.push(10, 1);
    heap.push(30, 3);
    heap.push(70, 7);
    cout << "Tras inserciones: " << heap << endl;
}

template <typename Heap>
void ExtractHeap(Heap &heap) {
    cout << "Tras extracción: ";
    while (!heap.empty()) {
        auto node = heap.pop();
        cout << node.getValue() << " ";
    }
    cout << endl;
}

template <typename Heap>
void TestHeap(Heap& heap) {
    InitHeap(heap);
    ExtractHeap(heap);
    InitHeap(heap);
    heap.ApplyFunction(AddOne);
    cout << "Tras aplicar AddOne: " << heap << endl;
    TX m = 13;
    heap.ApplyFunction(ModX<TX>, TX(m));
    cout << "Tras aplicar mod " << m << ": " << heap << endl;
    ExtractHeap(heap);
    cout << endl;
}

void DemoHeap() {
    cout << "\n";
    cout << styled(" █ Pruebas para MinHeap ").pure_black().bg_bright_yellow() << "\n\n";
    MinHeap minHeap;
    TestHeap(minHeap);

    cout << "\n";
    cout << styled(" █ Pruebas para MaxHeap ").pure_black().bg_bright_yellow() << "\n\n";
    MaxHeap maxHeap;
    TestHeap(maxHeap);
}

// Función que calcula un color pseudo-aleatorio consistente basado en operaciones modulares sobre el valor del nodo
template <typename T>
std::string get_modular_node_color(const T& val) {
    static const Color palette[] = {
        Color::BrightRed,
        Color::BrightGreen,
        Color::BrightYellow,
        Color::BrightBlue,
        Color::BrightMagenta,
        Color::BrightCyan,
        Color::Cyan,
        Color::Green
    };
    constexpr size_t N = sizeof(palette) / sizeof(palette[0]);
    size_t idx = static_cast<size_t>(((val * 5 + 3) % N + N) % N);
    return styled(val).add(palette[idx]).bold().str();
}

// contenedor instanciado como tipo concreto
template < typename TreeContainer >
void TestBinaryTreeGeneral(TreeContainer &tree, const string &filename) {
    init_directories();
    std::filesystem::path file_path = OUTPUT_DIR_PATH / filename;
    ofstream(file_path, ios::trunc).close();

    using ValueType = typename TreeContainer::value_type;


    // Pruebas de insercion y persistencia
    TestContainer(tree, 
        {
            {50, 5},  {20, 2},  {80, 8},  {10, 1},   {30, 3},  {70, 7},  {90, 9},
            {55, 10}, {25, 12}, {85, 18}, {100, 14}, {35, 13}, {75, 17}, {95, 19},
            {43, 20}, {33, 22}, {73, 28}, {93, 24},  {83, 23}, {71, 27}, {63, 29},
            {96, 30}
        }, 
        filename);

    cout << styled(" ◉ Diagrama de árbol (Disposición Vertical con Roles Semánticos / CSS): ").pure_black().bg_bright_cyan() << "\n";
    std::cout << "(Altura: " << tree.height() << ")" << std::endl;
    tree.draw(
        VerticalTreeLayout{[](const auto& node, TreeRole role) {
            auto val = node.getValue();
            switch (role) {
                case TreeRole::Root:  return styled(val).bright_magenta().bold().underline().str();
                case TreeRole::Leaf:  return styled(val).bright_yellow().bold().str();
                case TreeRole::Left:  return styled(val).bright_cyan().str();
                case TreeRole::Right: return styled(val).bright_green().str();
            }
            return styled(val).str();
        }},
        ConsoleGraphRenderer(cout)
    );
    std::cout << std::endl;

    cout << styled(" ◉ Diagrama de árbol (Disposición Horizontal - Dirigida): ").pure_black().bg_bright_cyan() << "\n";
    tree.draw(HorizontalTreeLayout{true}, ConsoleGraphRenderer(cout));
    std::cout << std::endl;

    cout << styled(" ◉ Diagrama de árbol (Disposición Horizontal - No dirigida): ").pure_black().bg_bright_cyan() << "\n";
    tree.draw(HorizontalTreeLayout{false}, ConsoleGraphRenderer(cout));
    std::cout << std::endl;

    // in-order
    TestTraversal(tree, 50);

    // Pruebas de eliminacion (hoja, 1 hijo, 2 hijos / raiz)
    using Node = typename TreeContainer::Node;
    vector<ValueType> to_remove = {10, 55, 20, 80, 50};
    for (const auto &val : to_remove) {
        Node &target_node = tree.FirstThat(IsEqualTo<Node, ValueType>, val);
        tree.remove(&target_node);
        string s = "Arbol tras remove(" + std::to_string(val) + "): ";
        cout << styled(" ◉ " + s).pure_black().bg_bright_red() << "\n";
        std::cout << tree << endl;
        cout << styled(" ◉ Diagrama de árbol tras eliminaciones (Colores Modulares): ").pure_black().bg_bright_red() << "\n";
        std::cout << "(Altura: " << tree.height() << ")" << std::endl;
        tree.draw(
            VerticalTreeLayout{[](const auto& node) {
                return get_modular_node_color(node.getValue());
            }},
            ConsoleGraphRenderer(cout)
        );
        std::cout << std::endl;
    }


    tree.ApplyFunction(AddOne);
    cout << "Arbol tras usar AddOne: " << tree << endl;
    tree.ApplyFunction(AddX< ValueType >, ValueType(10));
    cout << "Arbol tras usar AddX(10): " << tree << endl;

    tree.clear();
    cout << "Arbol luego de usar clear: " << tree << endl;

    // lectura
    TreeContainer new_tree;
    ifstream in(file_path);
    in >> new_tree;
    in.close();
    cout << "Arbol leido desde archivo: " << new_tree << endl;

    tree = new_tree;
    cout << "Arbol tras operator=: " << tree << endl;
}

template < Order Order, typename Tree >
void TestOneOrderTour(const Tree &tree) {
    cout << "- Ascendente:  " << tree.template traverse<Order, Direction::Asc>()  << endl;
    cout << "- Descendente: " << tree.template traverse<Order, Direction::Desc>() << endl;
}

template < template < typename > class BinaryTree >
void TestAllTours() {
    PrintColored(cout, "Probar los 14 recorridos posibles:", Color::Green);
    
    // Instanciamos un unico arbol y consultamos sus 14 vistas en O(1)
    using DefaultTree = BinaryTree<BinaryTreeAscTraits<TX>>;
    using Node        = typename DefaultTree::Node;
    DefaultTree tree;

    vector< pair< typename DefaultTree::value_type, Ref > > values = {
        {50, 5}, {20, 2}, {80, 8}, {10, 1}, {30, 3}, {70, 7}, {90, 9}
    };

    InsertElements(tree, values);
    cout << "(Altura: " << tree.height() << ")" << std::endl;
    tree.draw(VerticalTreeLayout{}, ConsoleGraphRenderer(cout));
    cout << endl;

    cout << "Recorrido in-order:" << endl;
    TestOneOrderTour<Order::InOrder>(tree);
    
    cout << "Recorrido pre-order:" << endl;
    TestOneOrderTour< Order::PreOrder>(tree);

    cout << "Recorrido post-order:" << endl;
    TestOneOrderTour<Order::PostOrder>(tree);

    cout << "Recorrido pre-in-order:" << endl;
    TestOneOrderTour<Order::PreInOrder>(tree);
    
    cout << "Recorrido pre-post-order:" << endl;
    TestOneOrderTour<Order::PrePostOrder>(tree);

    cout << "Recorrido in-post-order:" << endl;
    TestOneOrderTour<Order::InPostOrder>(tree);

    cout << "Recorrido pre-in-post-order:" << endl;
    TestOneOrderTour<Order::PreInPostOrder>(tree);

    cout << "\nPruebas adicionales de Mixins (call y FirstThat) sobre vistas .traverse<>():" << endl;
    cout << "- PreOrder con .call(PrintNode): [";
    tree.template traverse< Order::PreOrder >().call(PrintNode< Node >, cout);
    cout << "]" << endl;

    Node &post_first = tree.template traverse< Order::PostOrder >().FirstThat(IsGreaterThan< Node, TX >, TX(25));
    cout << "- PostOrder .FirstThat(> 25): " << post_first << endl;

    Node &euler_desc_first = tree.template traverse< Order::PreInPostOrder, Direction::Desc >().FirstThat(IsEqualTo< Node, TX >, TX(70));
    cout << "- PreInPostOrder (Desc) .FirstThat(== 70): " << euler_desc_first << endl;
}

template < template < typename > class TreeContainer >
void TestBinaryTree(const string &filename = "tree_test.txt") {
    init_directories();
    std::filesystem::path file_path = OUTPUT_DIR_PATH / filename;
    // instanciación con traits por defecto
    TreeContainer< BinaryTreeAscTraits< TX > > tree;
    
    TestBinaryTreeGeneral(tree, filename);
    
    // prueba de recorridos parametrizando la plantilla
    TestAllTours< TreeContainer >();
}

void DemoBinaryTree() {
    cout << styled(" █ Pruebas para BinaryTree ").pure_black().bg_bright_yellow() << "\n\n";
    TestBinaryTree<BinaryTree>("binarytree_test.txt");
    cout << endl;
    
    cout << styled(" █ Pruebas para AVLTree ").pure_black().bg_bright_yellow() << "\n\n";
    TestBinaryTree<AVLTree>("avltree_test.txt");

    cout << "\n" << styled(" █ Demo de ClippedGraphRenderer (Viewport Recortado 28x7) ").pure_black().bg_bright_yellow() << "\n\n";
    BinaryTree<BinaryTreeAscTraits<TX>> clip_tree;
    for (TX v : {50, 25, 75, 12, 37, 62, 88, 6, 18, 30, 42}) clip_tree.insert(v, v);
    cout << "Viewport Vertical (scroll_x=6, scroll_y=1, 28x7):\n";
    clip_tree.draw(VerticalTreeLayout{}, ClippedGraphRenderer(cout, 28, 7, 6, 1));
    cout << "\nViewport Horizontal (scroll_x=0, scroll_y=2, 28x7):\n";
    clip_tree.draw(HorizontalTreeLayout{}, ClippedGraphRenderer(cout, 28, 7, 0, 2));
}

void DemoHashTable() {
    cout << styled(" █ Pruebas para HashTable ").pure_black().bg_bright_yellow() << "\n\n";

    HashTable<HashTableTraits<std::string, TX>> htable;
    htable["a"] = 42;
    htable["b"] = 7;
    htable["c"] = 18;
    htable["la hermenéutica telúrica incáica"] = 9;

    cout << "HashTable usando operator<< (Printable):" << endl;
    cout << htable << endl << endl;

    cout << "Acceso con operator[]:" << endl;
    for (const auto& pair : htable) {
        auto key = pair.getValue().getKey();
        cout << "- Clave " << quoted(key) << ": " << htable[key] << endl;
    }
    cout << "Consultar si existe:" << endl;
    cout << "- contains('b'): " << (htable.contains("b") ? "true" : "false") << endl;
    cout << "- contains('z'): " << (htable.contains("z") ? "true" : "false") << endl << endl;

    // Prueba de persistencia (escritura en archivo y lectura con Readable)
    filesystem::path file_path = OUTPUT_DIR_PATH / "hashtable_test.txt";
    ofstream of(file_path , ios::trunc);
    of << htable << endl;
    of.close();

    HashTable<HashTableTraits<std::string, TX>> htable_restored;
    ifstream in(file_path );
    in >> htable_restored;
    in.close();

    PrintColored(cout, "HashTable leido desde archivo (Readable):", Color::Green);
    cout << htable_restored << endl;
    cout << "- Clave 'la hermenéutica telúrica incáica' restaurada: " 
         << htable_restored["la hermenéutica telúrica incáica"] << endl;
}

void DemoMerkleTree() {
    cout << "\n";
    cout << styled(" █ Pruebas para MerkleTree ").pure_black().bg_bright_yellow() << "\n\n";

    MerkleTree<> mtree;
    mtree.push_back("Tx0: Alice -> Bob 50 BTC", 0);
    mtree.push_back("Tx1: Bob -> Charlie 20 BTC", 1);
    mtree.push_back("Tx2: Charlie -> Dave 10 BTC", 2);
    mtree.push_back("Tx3: Dave -> Eve 5 BTC", 3);

    cout << "Cantidad de hojas: " << mtree.size() << endl;
    cout << "Altura del arbol:  " << mtree.height() << endl;
    cout << "Merkle Root Hash:  " << mtree.getRootHash() << endl << endl;

    cout << "Arbol Merkle usando operator<< (Printable - Recorrido In-Order):" << endl;
    cout << mtree << endl << endl;

    // Formateador inyectado por el cliente para pintar el árbol según sus roles semánticos
    auto merkle_painter = [](const std::string& text, MerkleRole role) {
        switch (role) {
            case MerkleRole::Root:      return styled(text.substr(0, 8)).bold().bright_green().str();
            case MerkleRole::Leaf:      return styled(text.substr(0, 8)).bold().bright_yellow().str();
            case MerkleRole::CloneLeaf: return styled(text.substr(0, 8)).dim().italic().str();
            case MerkleRole::Internal:  return styled(text.substr(0, 8)).dim().str();
            case MerkleRole::Data:      return styled("[" + text + "]").bright_cyan().str();
            case MerkleRole::CloneData: return styled("[" + text + " (copia)]").dim().italic().str();
        }
        return text;
    };

    cout << "Visualizacion del Merkle Tree (4 transacciones - Pintado por el Cliente):" << endl;
    mtree.draw(MerkleTreeLayout{merkle_painter}, ConsoleGraphRenderer(cout));
    cout << endl;

    // Recorrido Pre-Order mediante Euler Tour
    cout << "Recorrido Pre-Order sobre MerkleTree (.traverse<Order::PreOrder>()):" << endl;
    cout << "[";
    mtree.traverse<Order::PreOrder>().call([](const auto& node, ostream& os) {
        os << "(" << node.getValue() << ", ref=" << node.getRef() << ") ";
    }, cout);
    cout << "]" << endl << endl;

    // Generar y verificar Merkle Proof para la transacción 2
    size_t target_idx = 2;
    string target_tx = mtree.getData(target_idx);
    auto proof = mtree.getProof(target_idx);

    PrintColored(cout, "Generacion de Merkle Proof para hoja #" + to_string(target_idx) + ":", Color::Cyan);
    cout << "Dato original: " << quoted(target_tx) << endl;
    cout << "Hash de hoja:  " << mtree.getLeafHash(target_idx) << endl;
    cout << "Pasos en el camino de auditoria (audit path):" << endl;
    for (size_t i = 0; i < proof.size(); ++i) {
        cout << "  Nivel " << i + 1 << ": " << proof[i].getValue() << endl;
    }
    cout << endl;

    // Verificación con datos auténticos
    bool valid = MerkleTree<>::verify(target_tx, proof, mtree.getRootHash());
    cout << "Verificacion con dato autentico: ";
    if (valid) {
        PrintColored(cout, "VALIDA (Integridad confirmada)", Color::Green);
    } else {
        PrintColored(cout, "INVALIDA", Color::Red);
    }
    cout << endl;

    // Verificación con datos manipulados / alterados
    string forged_tx = "Tx2: Charlie -> Dave 9999 BTC";
    bool forged_valid = MerkleTree<>::verify(forged_tx, proof, mtree.getRootHash());
    cout << "Verificacion con dato falsificado (" << quoted(forged_tx) << "): ";
    if (!forged_valid) {
        PrintColored(cout, "RECHAZADA (Ataque detectado con exito)", Color::Green);
    } else {
        PrintColored(cout, "FALLO DE SEGURIDAD", Color::Red);
    }
    cout << endl;

    // Actualización de una hoja y verificación de cambio en la raíz
    string old_root = mtree.getRootHash();
    cout << "Actualizando hoja #" << target_idx << "..." << endl;
    mtree.update(target_idx, "Tx2: Charlie -> Dave 15 BTC");
    string new_root = mtree.getRootHash();
    cout << "Raiz anterior: " << old_root << endl;
    cout << "Nueva raiz:    " << new_root << endl;
    cout << "¿Raices distintas? " << (old_root != new_root ? "Si (Propagacion correcta)" : "No") << endl;

    cout << "\nVisualizacion tras actualizar hoja #2 (nueva raiz propagada - Pintado por el Cliente):" << endl;
    mtree.draw(MerkleTreeLayout{merkle_painter}, ConsoleGraphRenderer(cout));
    cout << endl;

    // La prueba anterior ya no debe ser válida para la nueva raíz
    bool old_proof_on_new_root = MerkleTree<>::verify(target_tx, proof, new_root);
    cout << "¿Prueba vieja valida en nueva raiz? " 
         << (old_proof_on_new_root ? "Si" : "No (Correcto, estado invalidado)") << endl << endl;

    // Prueba de número impar de transacciones (duplicación balanceada)
    PrintColored(cout, "Prueba con cantidad impar de transacciones (5 hojas):", Color::Cyan);
    mtree.push_back("Tx4: Eve -> Frank 1 BTC", 4);
    cout << "Cantidad de hojas: " << mtree.size() << endl;
    cout << "Altura del arbol:  " << mtree.height() << endl;
    cout << "Nueva Merkle Root: " << mtree.getRootHash() << endl;

    auto proof_odd = mtree.getProof(4);
    bool valid_odd = MerkleTree<>::verify(mtree.getData(4), proof_odd, mtree.getRootHash());
    cout << "Verificacion de hoja impar (#4): " 
         << (valid_odd ? "VALIDA (OK)" : "INVALIDA") << endl;

    cout << "\nVisualizacion con 5 transacciones (Layout Puro sin Pintar - Texto Plano):" << endl;
    mtree.draw(MerkleTreeLayout{}, ConsoleGraphRenderer(cout));
    cout << endl;

    cout << "Visualizacion con 5 transacciones (Pintado por el Cliente con Roles Semanticos):" << endl;
    mtree.draw(MerkleTreeLayout{merkle_painter}, ConsoleGraphRenderer(cout));
    cout << endl;

    cout << "Visualizacion con Paleta Alternativa inyectada por el Cliente:" << endl;
    mtree.draw(
        MerkleTreeLayout{[](const std::string& text, MerkleRole role) {
            switch (role) {
                case MerkleRole::Root:      return styled(text.substr(0, 8)).bold().bright_magenta().str();
                case MerkleRole::Leaf:      return styled(text.substr(0, 8)).bold().bright_cyan().str();
                case MerkleRole::CloneLeaf: return styled(text.substr(0, 8)).dim().italic().str();
                case MerkleRole::Internal:  return styled(text.substr(0, 8)).dim().str();
                case MerkleRole::Data:      return styled("<" + text + ">").bright_yellow().bold().str();
                case MerkleRole::CloneData: return styled("<" + text + " [DUP]>").dim().italic().str();
            }
            return text;
        }},
        ConsoleGraphRenderer(cout)
    );
    cout << endl;

    // Prueba de persistencia (escritura en archivo y lectura con reconstrucción exacta)
    filesystem::path merkle_path = OUTPUT_DIR_PATH / "merkle_test.txt";
    ofstream mof(merkle_path, ios::trunc);
    mof << mtree << endl;
    mof.close();

    MerkleTree<> mtree_restored;
    ifstream min(merkle_path);
    min >> mtree_restored;
    min.close();

    PrintColored(cout, "MerkleTree leido desde archivo (Persistencia):", Color::Green);
    cout << mtree_restored << endl;
    cout << "- Merkle Root original:   " << mtree.getRootHash() << endl;
    cout << "- Merkle Root restaurada: " << mtree_restored.getRootHash()
         << (mtree.getRootHash() == mtree_restored.getRootHash() ? " (IDENTICAS)" : " (DIFERENTES)")
         << endl;
}

void DemoGotoxy() {
    cout << "========================================\n";
    PrintColored(cout, "Demo Gotoxy (Coordenadas directas sin Canvas2D)", Color::Yellow);
    cout << "========================================\n\n";

    const TX box_x = 3;
    const TX box_y = 1;
    const TX box_w = 22;
    const TX box_h = 7;
    const TX word_x = 6;
    const TX word_y = 3;
    const std::string word = "hola";

    const TX total_h = box_y + box_h + 1;
    gotoxy_origin(cout, total_h);

    // Regla de coordenadas X (arriba) e Y (izquierda) para verificar visualmente
    for (TX x = box_x; x < box_x + box_w; ++x) {
        gotoxy(x, 0);
        cout << styled(x % 10).dim();
    }
    for (TX y = box_y; y < box_y + box_h; ++y) {
        gotoxy(0, y);
        cout << styled(y).dim();
    }

    // Dibujar bordes de la caja directamente con gotoxy
    gotoxy(box_x, box_y);
    cout << "┌";
    for (TX x = box_x + 1; x < box_x + box_w - 1; ++x) cout << "─";
    cout << "┐";

    for (TX y = box_y + 1; y < box_y + box_h - 1; ++y) {
        gotoxy(box_x, y);
        cout << "│";
        gotoxy(box_x + box_w - 1, y);
        cout << "│";
    }

    gotoxy(box_x, box_y + box_h - 1);
    cout << "└";
    for (TX x = box_x + 1; x < box_x + box_w - 1; ++x) cout << "─";
    cout << "┘";

    // Imprimir "hola" en una coordenada explícita (no centrada) dentro de la caja
    gotoxy(word_x, word_y);
    cout << styled(word).bright_green().bold();

    // Posicionar cursor debajo de la caja e informar la coordenada exacta
    gotoxy(0, total_h);
    cout << "Palabra '" << word << "' impresa con gotoxy(" << word_x << ", " << word_y << ")"
         << " dentro de la caja [" << box_x << ".." << (box_x + box_w - 1)
         << ", " << box_y << ".." << (box_y + box_h - 1) << "].\n\n";
}

void DemoBTree() {
    cout << "\n";
    cout << styled(" █ Pruebas para Familia B-Tree (BTree, BStarTree, BPlusTree) ").pure_black().bg_bright_yellow() << "\n\n";

    auto btree_painter = [](const auto& page, BTreeRole role) {
        auto paint_bracket = [&](const char* s) {
            switch (role) {
                case BTreeRole::Root:
                case BTreeRole::RootLeaf:      return styled(s).bright_magenta().bold().str();
                case BTreeRole::IndexInternal: return styled(s).cyan().str();
                case BTreeRole::Internal:      return styled(s).bright_cyan().bold().str();
                case BTreeRole::Leaf:          return styled(s).bright_green().bold().str();
            }
            return std::string(s);
        };
        auto paint_key = [&](const auto& k) {
            switch (role) {
                case BTreeRole::Root:
                case BTreeRole::RootLeaf:      return styled(k).bright_magenta().bold().str();
                case BTreeRole::IndexInternal: return styled(k).bright_yellow().str();
                case BTreeRole::Internal:      return styled(k).bright_cyan().bold().str();
                case BTreeRole::Leaf:          return styled(k).bright_green().bold().str();
            }
            return std::string{};
        };

        std::string out = paint_bracket("[");
        TX slots = std::max(page.m_maxKeys, page.m_keyCount);
        for (TX i = 0; i < slots; ++i) {
            if (i > 0) out += styled("│").dim().str();
            if (i < page.m_keyCount) out += paint_key(page.m_keys[i].getValue());
            else out += styled("·").dim().str();
        }
        out += paint_bracket("]");
        return out;
    };

    // 1. Comparativa Vertical con 18 claves (orden 3) mostrando ranuras vacías, densidad B* y hojas enlazadas B+
    const TX order = 3;
    const TX sample_keys[] = {10, 20, 5, 6, 12, 30, 7, 17, 3, 25, 40, 15, 22, 35, 50, 8, 18, 28};

    BTree<BTreeAscTraits<TX>> bt(order);
    BStarTree<BStarTreeAscTraits<TX>> bst(order);
    BPlusTree<BPlusTreeAscTraits<TX>> bpt(order);

    for (TX k : sample_keys) {
        bt.insert(k, k * 10);
        bst.insert(k, k * 10);
        bpt.insert(k, k * 10);
    }

    cout << styled(" ◉ BTree Clasico (Vertical, orden 3, min 1/2): ").pure_black().bg_bright_cyan()
         << " size=" << bt.size() << ", height=" << bt.height() << "\n";
    bt.draw(VerticalBTreeLayout{btree_painter}, ConsoleGraphRenderer(cout));
    cout << "\n";

    cout << styled(" ◉ BStarTree (Vertical, orden 3, raiz 2M+1, min 2/3, split 2->3): ").pure_black().bg_bright_cyan()
         << " size=" << bst.size() << ", height=" << bst.height() << "\n";
    bst.draw(VerticalBTreeLayout{btree_painter}, ConsoleGraphRenderer(cout));
    cout << "\n";

    cout << styled(" ◉ BPlusTree (Vertical, orden 3, guias internas + hojas ◄─►): ").pure_black().bg_bright_cyan()
         << " size=" << bpt.size() << ", height=" << bpt.height() << "\n";
    bpt.draw(VerticalBTreeLayout{btree_painter}, ConsoleGraphRenderer(cout));
    cout << "\n";

    // 2. Comparativa Horizontal (ideal para arboles amplios o terminales angostas)
    BStarTree<BStarTreeAscTraits<TX>> bst_wide(order);
    BPlusTree<BPlusTreeAscTraits<TX>> bpt_wide(order);
    for (TX k : {10, 20, 30, 40, 50, 60, 70, 80, 5, 15, 25, 35, 45, 55, 65, 75, 85, 90}) {
        bst_wide.insert(k, k);
        bpt_wide.insert(k, k);
    }

    cout << styled(" ◉ BStarTree (Horizontal): ").pure_black().bg_bright_green() << "\n";
    bst_wide.draw(HorizontalBTreeLayout{btree_painter}, ConsoleGraphRenderer(cout));
    cout << "\n";

    cout << styled(" ◉ BPlusTree (Horizontal con cadena de hojas): ").pure_black().bg_bright_green() << "\n";
    bpt_wide.draw(HorizontalBTreeLayout{btree_painter}, ConsoleGraphRenderer(cout));
    cout << "\n";

    // 3. Viewport recortado con ClippedGraphRenderer
    cout << styled(" ◉ BPlusTree (Viewport Recortado 56x5 con scroll_x=8): ").pure_black().bg_bright_magenta() << "\n";
    bpt.draw(VerticalBTreeLayout{btree_painter}, ClippedGraphRenderer(cout, 56, 5, 8, 0));
    cout << "\n";

    // 4. Recorridos y Mixins
    cout << "BPlusTree rango [12, 28] via lower_bound O(log N + K): [";
    bool first = true;
    for (auto it = bpt.lower_bound(12); it != bpt.end() && (*it).getValue() <= 28; ++it) {
        if (!first) cout << ",";
        cout << *it;
        first = false;
    }
    cout << "]\n";

    auto& found = bt.FirstThat([](const auto& n) { return n.getValue() == 25; });
    cout << "BTree FirstThat(25): " << found << "\n";
    cout << "BPlusTree reversed() (primeros 5): ";
    TX shown = 0;
    for (const auto& n : bpt.reversed()) {
        if (shown++ >= 5) break;
        cout << n << " ";
    }
    cout << "\n\n";
}

void DemoSpreadsheet() {
    cout << "\n";
    cout << styled(" █ Pruebas para Texcel (Hoja de Calculo TUI Multi-Ventana) ").pure_black().bg_bright_yellow() << "\n\n";

    SpreadsheetEngine engine;
    SpreadsheetTUI tui(engine, cout);
    // Si hay TTY ejecuta con pausa visual breve; en CI/redirección corre instantáneo
    TX delay_ms = isatty(STDOUT_FILENO) ? 180 : 0;
    tui.initScreen();
    struct DemoStep {
        SpreadsheetFocusMode mode; TX col; TX row;
        string typing; bool commit; string banner;
    };
    const DemoStep steps[] = {
        {SpreadsheetFocusMode::CommandConsole, 0, 0, "A1 = 5",       true,  "Paso 1: Ingresando valor directo A1 = 5"},
        {SpreadsheetFocusMode::CommandConsole, 1, 0, "B1 = A1 + 4",  false, "Paso 2: Tipeando formula dependiente B1 = A1 + 4 (Preview en vivo)"},
        {SpreadsheetFocusMode::CommandConsole, 1, 0, "B1 = A1 + 4",  true,  "Paso 2: B1 muestra 9 y guarda detras fx: A1 + 4"},
        {SpreadsheetFocusMode::CommandConsole, 3, 3, "D4 = A1 + B1", false, "Paso 3: Encadenando operacion D4 = A1 + B1 (Preview en vivo)"},
        {SpreadsheetFocusMode::CommandConsole, 3, 3, "D4 = A1 + B1", true,  "Paso 3: D4 muestra 14 y el Inspector dibuja su BinaryTree AST"},
        {SpreadsheetFocusMode::GridNavigation, 0, 0, "",             false, "Modo Navegacion: Inspeccionando A1 y sus dependientes (B1, D4)"},
        {SpreadsheetFocusMode::CommandConsole, 0, 0, "A1 = 8",       true,  "Paso 4: Actualizando A1 = 8 -> Propagacion automatica a B1(12) y D4(20)"},
        {SpreadsheetFocusMode::GridNavigation, 3, 3, "",             false, "Demo completada: D4 = 20 (fx: A1 + B1)."}
    };

    tui.renderAll();
    auto& st = tui.state();
    for (const auto& step : steps) {
        st.mode          = step.mode;
        st.cursor        = {step.col, step.row, true};
        st.input_buffer  = step.typing;
        st.status_banner = step.banner;
        tui.renderAll();
        if (delay_ms > 0) this_thread::sleep_for(chrono::milliseconds(delay_ms));
        if (step.commit) {
            texcel_tui::handleCommandSubmit(st, step.typing);
            st.input_buffer.clear();
            tui.renderAll();
            if (delay_ms > 0) this_thread::sleep_for(chrono::milliseconds(delay_ms));
        }
    }

    // Verificar persistencia con los mixins Printable / Readable de HashTable
    init_directories();
    filesystem::path sheet_path = OUTPUT_DIR_PATH / "spreadsheet_test.txt";
    {
        ofstream ofs(sheet_path, ios::trunc);
        ofs << engine.rawTable() << endl;
    }

    SpreadsheetEngine restored;
    {
        ifstream ifs(sheet_path);
        ifs >> restored.rawTable();
        restored.recalculateAll();
    }

    cout << "\n";
    PrintColored(cout, "Verificacion de estado y persistencia (HashTable + BinaryTree PostOrder):", Color::Green);
    cout << "- Formulas serializadas: " << restored.rawTable() << endl;
    cout << "- Celda A1: valor = " << restored.getCell("A1").displayValue()
         << " | detras (fx) = " << quoted(restored.getCell("A1").raw_expression) << endl;
    cout << "- Celda B1: valor = " << restored.getCell("B1").displayValue()
         << " | detras (fx) = " << quoted(restored.getCell("B1").raw_expression)
         << " | PostOrder = " << restored.getCell("B1").postorder_rpn << endl;
    cout << "- Celda D4: valor = " << restored.getCell("D4").displayValue()
         << " | detras (fx) = " << quoted(restored.getCell("D4").raw_expression)
         << " | PostOrder = " << restored.getCell("D4").postorder_rpn << endl;
    cout << styled("Tip: Ejecuta 'make excel' o './main --excel' para abrir la TUI interactiva en vivo.").bright_cyan() << "\n\n";
}

void RunInteractiveSpreadsheet() {
    SpreadsheetEngine engine;
    SpreadsheetTUI tui(engine, cout);
    tui.runInteractive();
}

void DemoGraph(bool interactive_vtk) {
    cout << "\n";
    cout << styled(" █ Pruebas para Graph (Persistencia + Concurrencia + A* + VTK 3D) ").pure_black().bg_bright_cyan() << "\n\n";

    // 1. Construccion concurrente de una red espacial 3D ponderada
    DirectedGraph<string, double> g;
    struct VSpec { string name; GraphCoord3D pos; Ref ref; };
    const vector<VSpec> nodes = {
        {"Lima Centro",  { 0.0,  0.0,  0.0}, 1},
        {"Callao",       {-4.0,  1.5,  1.0}, 2},
        {"Miraflores",   { 1.5, -3.5,  0.5}, 3},
        {"San Isidro",   { 2.0, -1.0,  1.2}, 4},
        {"Surco",        { 5.5, -4.0,  2.0}, 5},
        {"La Molina",    { 8.0,  0.5,  3.5}, 6},
        {"San Borja",    { 5.0,  0.0,  1.8}, 7},
        {"Ate",          {10.5,  2.5,  4.2}, 8},
        {"Chorrillos",   { 1.0, -7.0,  0.2}, 9},
        {"UNI Rimac",    { 1.2,  4.5,  2.5}, 10},
        {"Comas",        { 0.5,  9.0,  4.0}, 11},
        {"Aeropuerto",   {-3.2,  4.8,  2.8}, 12},
    };

    {
        vector<thread> workers;
        const size_t nThreads = 4;
        for (size_t t = 0; t < nThreads; ++t) {
            workers.emplace_back([&, t]() {
                for (size_t i = t; i < nodes.size(); i += nThreads) {
                    g.addVertex(nodes[i].name, nodes[i].pos, nodes[i].ref);
                }
            });
        }
        for (auto& w : workers) w.join();
    }

    struct ESpec { string u; string v; double w; };
    const vector<ESpec> edges = {
        {"Lima Centro", "Callao",       4.4},
        {"Lima Centro", "San Isidro",   2.6},
        {"Lima Centro", "UNI Rimac",    5.2},
        {"Callao",      "Aeropuerto",   3.9},
        {"Callao",      "Miraflores",   7.8},
        {"Aeropuerto",  "UNI Rimac",    4.6},
        {"Aeropuerto",  "Comas",        5.8},
        {"UNI Rimac",   "Comas",        4.8},
        {"UNI Rimac",   "San Borja",    6.2},
        {"San Isidro",  "Miraflores",   2.7},
        {"San Isidro",  "San Borja",    3.3},
        {"Miraflores",  "Chorrillos",   3.7},
        {"Miraflores",  "Surco",        4.5},
        {"Chorrillos",  "Surco",        5.8},
        {"San Borja",   "Surco",        4.2},
        {"San Borja",   "La Molina",    3.6},
        {"Surco",       "La Molina",    5.4},
        {"La Molina",   "Ate",          3.4},
        {"Comas",       "Ate",         12.2},
    };

    {
        vector<thread> workers;
        const size_t nThreads = 4;
        for (size_t t = 0; t < nThreads; ++t) {
            workers.emplace_back([&, t]() {
                for (size_t i = t; i < edges.size(); i += nThreads) {
                    g.addEdge(edges[i].u, edges[i].v, edges[i].w);
                    g.addEdge(edges[i].v, edges[i].u, edges[i].w);
                }
            });
        }
        for (auto& w : workers) w.join();
    }

    cout << "- Vertices insertados concurrentemente: " << g.vertexCount()
         << " | Aristas dirigidas: " << g.edgeCount() << "\n";

    // 2. Persistencia estandar Printable / Readable hacia output/graph_test.txt
    init_directories();
    filesystem::path graph_file = OUTPUT_DIR_PATH / "graph_test.txt";
    {
        ofstream ofs(graph_file, ios::trunc);
        ofs << g << "\n";
    }

    DirectedGraph<string, double> restored;
    {
        ifstream ifs(graph_file);
        ifs >> restored;
    }

    cout << "- Persistencia Printable/Readable verificada: |V|=" << restored.vertexCount()
         << ", |E|=" << restored.edgeCount()
         << " (archivo: " << graph_file.string() << ")\n";

    // 3. Busquedas A*: Secuencial vs Bidireccional Paralela vs Lote Paralelo
    const string origin = "Chorrillos";
    const string target = "Comas";

    auto seq_res = astar(restored, origin, target, GraphHeuristics::Euclidean3D{});
    auto bi_res  = astar_bidirectional_parallel(restored, origin, target,
                                                GraphHeuristics::Euclidean3D{},
                                                GraphHeuristics::Euclidean3D{});
    auto dij_res = astar(restored, origin, target, GraphHeuristics::ZeroHeuristic{});

    cout << "\n" << styled(" ◉ A* Secuencial vs Bidireccional Paralelo vs Dijkstra: ").pure_black().bg_bright_green() << "\n";
    auto print_route = [](const string& label, const auto& r) {
        cout << "  " << label << ": found=" << (r.found ? "true" : "false")
             << ", cost=" << r.totalCost
             << ", expanded=" << r.expandedNodes
             << ", time=" << fixed << setprecision(1) << r.elapsedMicroseconds << " us\n"
             << "    ruta: ";
        for (size_t i = 0; i < r.path.size(); ++i) {
            if (i > 0) cout << " -> ";
            cout << r.path[i].getValue();
        }
        cout << "\n";
    };
    print_route("Dijkstra (h=0)   ", dij_res);
    print_route("A* Secuencial    ", seq_res);
    print_route("A* Bidir Paralelo", bi_res);

    vector<pair<string, string>> batchQueries = {
        {"Chorrillos", "Comas"},
        {"Callao",     "Ate"},
        {"Miraflores", "Aeropuerto"},
        {"Surco",      "UNI Rimac"},
    };
    auto batchRes = astar_batch_parallel(restored, batchQueries, GraphHeuristics::Euclidean3D{});
    cout << "  A* Lote Paralelo (" << batchRes.size() << " consultas concurrentes):";
    for (size_t i = 0; i < batchRes.size(); ++i) {
        cout << " [" << batchQueries[i].first << "->" << batchQueries[i].second
             << "=" << batchRes[i].totalCost << "]";
    }
    cout << "\n\n";

    // 4. Visualizacion 2D en terminal con Drawable + GraphLayout
    auto graph_painter = [](const auto& node, GraphNodeRole role) {
        string text = "[" + node.getValue().getKey() + "]";
        switch (role) {
        case GraphNodeRole::Start:        return styled(text).pure_black().bg_bright_green().bold().str();
        case GraphNodeRole::Goal:         return styled(text).bright_white().bg_red().bold().str();
        case GraphNodeRole::Meeting:      return styled(text).pure_black().bg_bright_magenta().bold().str();
        case GraphNodeRole::ShortestPath: return styled(text).pure_black().bg_bright_cyan().bold().str();
        case GraphNodeRole::Visited:      return styled(text).bright_cyan().bold().str();
        case GraphNodeRole::Frontier:     return styled(text).bright_yellow().str();
        default:                          return text;
        }
    };

    GraphLayout layout2d(graph_painter, true, 64, 14);
    layout2d.highlightAStar(bi_res);
    cout << styled(" ◉ Vista 2D en Terminal (Drawable + GraphLayout + traza A*): ").pure_black().bg_bright_yellow() << "\n";
    restored.draw(layout2d, ConsoleGraphRenderer(cout));
    cout << "\n";

    // 5. Visualizacion 3D con VTK 9 (Offscreen PNG en lote / Ventana interactiva con --graph)
    VtkGraphOptions vtkOpts;
    vtkOpts.windowTitle = "AEDAv - Red Espacial 3D + A* Bidireccional (VTK 9)";
    const string pngOut = (OUTPUT_DIR_PATH / "graph_astar_3d.png").string();

    if (interactive_vtk) {
        cout << styled("Abriendo ventana 3D interactiva VTK... (Space: animar A*, Q: salir)").bright_cyan() << "\n";
        VtkGraphViewer::showInteractive(restored, &bi_res, vtkOpts);
    } else {
        const bool ok = VtkGraphViewer::renderToPng(restored, pngOut, &bi_res, vtkOpts);
        cout << "  [VTK 3D] Renderizado offscreen: " << (ok ? "OK" : "FALLO")
             << " -> " << pngOut << "\n";
        cout << styled("Tip: Ejecuta 'make graph' o './main --graph' para abrir la ventana 3D interactiva VTK.").bright_cyan() << "\n\n";
    }
}