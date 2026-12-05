/**
 * @file b_tree.h
 * @ingroup trees
 * @brief Árbol B clásico (`BaseBTree` / `BTree`), página multicamino (`BTreePage`) e iterador por pila (`BTreeIterator`).
 */

#ifndef __B_TREE_H__
#define __B_TREE_H__

#include "../../types.h"
#include "../core/general_container.h"
#include "../core/general_iterator.h"
#include "../core/general_node.h"
#include "../core/mixins.h"
#include <algorithm>
#include <cassert>
#include <utility>
#include <vector>

#define DEFAULT_BTREE_ORDER 3

/**
 * @enum bt_ErrorCode
 * @brief Códigos de estado internos propagados durante inserción y eliminación multicamino.
 */
enum bt_ErrorCode {
	bt_ok,
	bt_overflow,
	bt_underflow,
	bt_duplicate,
	bt_nofound,
	bt_rootmerged
};

/**
 * @struct BTreeEntry
 * @brief Entrada almacenada en una página multicamino: extiende `GeneralNode<T>` con contador de accesos.
 * @tparam T Tipo de la clave almacenada.
 */
template <typename T>
struct BTreeEntry : public GeneralNode<T> {
	using Parent = GeneralNode<T>;
	long m_useCounter = 0; /**< Número de búsquedas exitosas sobre esta clave. */

	BTreeEntry() = default;
	BTreeEntry(const T &key, Ref ref = 0) : Parent(key, ref), m_useCounter(0) {}
	BTreeEntry(T &&key, Ref ref = 0) : Parent(std::move(key), ref), m_useCounter(0) {}

	operator T() const { return this->m_value; }
	long getUseCounter() const { return m_useCounter; }
};

/**
 * @struct BTreePage
 * @brief Página multicamino ligera compartida por `BaseBTree`, `BaseBStarTree` y `BaseBPlusTree`.
 *
 * Almacena hasta `m_maxKeys` claves (más 1 ranura temporal para tolerar *overflow* antes de dividir)
 * y `m_maxKeys + 1` punteros a subpáginas (más 1 ranura temporal), además de enlaces `m_pPrev` / `m_pNext`
 * utilizados por las hojas de `BaseBPlusTree`.
 *
 * @tparam T Tipo de clave almacenada en las entradas.
 */
template <typename T>
struct BTreePage {
	using Entry = BTreeEntry<T>;

	TX m_maxKeys;
	TX m_keyCount = 0;
	std::vector<Entry> m_keys;
	std::vector<BTreePage *> m_subPages;
	BTreePage *m_pPrev = nullptr; /**< Enlace a la hoja anterior (usado por `BaseBPlusTree`). */
	BTreePage *m_pNext = nullptr; /**< Enlace a la hoja siguiente (usado por `BaseBPlusTree`). */

	explicit BTreePage(TX maxKeys)
		: m_maxKeys(maxKeys),
		  m_keyCount(0),
		  m_keys(static_cast<size_t>(maxKeys) + 1),
		  m_subPages(static_cast<size_t>(maxKeys) + 2, nullptr) {}

	~BTreePage() { destroySubtree(); }

	BTreePage(const BTreePage &) = delete;
	BTreePage &operator=(const BTreePage &) = delete;

	/** @brief Indica si la página es una hoja (sin subpáginas). */
	bool isLeaf() const { return m_subPages[0] == nullptr; }

	/** @brief Libera recursivamente todas las subpáginas activas y deja la página vacía. */
	void destroySubtree() {
		for (TX i = 0; i <= m_keyCount; ++i) {
			delete m_subPages[i];
			m_subPages[i] = nullptr;
		}
		m_keyCount = 0;
	}

	/**
	 * @brief Limpia el conteo y pone en `nullptr` las subpáginas SIN destruir los hijos.
	 *
	 * Se usa después de transferir la propiedad de los hijos a otras páginas durante *split* o *merge*.
	 */
	void clearEntries() {
		std::fill(m_subPages.begin(), m_subPages.end(), nullptr);
		m_keyCount = 0;
	}

	/** @brief Primer índice `i` en `[0, m_keyCount)` tal que `!cmp(m_keys[i], key)`. */
	template <typename Compare>
	TX lowerBound(const T &key, Compare cmp) const {
		TX lo = 0, hi = m_keyCount;
		while (lo < hi) {
			TX mid = lo + (hi - lo) / 2;
			if (cmp(m_keys[mid].getValue(), key)) lo = mid + 1;
			else hi = mid;
		}
		return lo;
	}

	/** @brief Primer índice `i` en `[0, m_keyCount)` tal que `cmp(key, m_keys[i])`. */
	template <typename Compare>
	TX upperBound(const T &key, Compare cmp) const {
		TX lo = 0, hi = m_keyCount;
		while (lo < hi) {
			TX mid = lo + (hi - lo) / 2;
			if (!cmp(key, m_keys[mid].getValue())) lo = mid + 1;
			else hi = mid;
		}
		return lo;
	}

	/** @brief Inserta `entry` en `m_keys[pos]` y `rightChild` en `m_subPages[pos + 1]`. */
	void insertKeyAndRightChild(TX pos, const Entry &entry, BTreePage *rightChild = nullptr) {
		for (TX i = m_keyCount; i > pos; --i) {
			m_keys[i]         = std::move(m_keys[i - 1]);
			m_subPages[i + 1] = m_subPages[i];
		}
		m_keys[pos]         = entry;
		m_subPages[pos + 1] = rightChild;
		++m_keyCount;
	}

	/** @brief Inserta `entry` en `m_keys[pos]` y `leftChild` en `m_subPages[pos]`. */
	void insertKeyAndLeftChild(TX pos, const Entry &entry, BTreePage *leftChild = nullptr) {
		for (TX i = m_keyCount; i > pos; --i) {
			m_keys[i]         = std::move(m_keys[i - 1]);
			m_subPages[i + 1] = m_subPages[i];
		}
		m_subPages[pos + 1] = m_subPages[pos];
		m_keys[pos]         = entry;
		m_subPages[pos]     = leftChild;
		++m_keyCount;
	}

	/** @brief Elimina `m_keys[pos]` y el hijo derecho `m_subPages[pos + 1]`. */
	void removeKeyAndRightChild(TX pos) {
		for (TX i = pos; i < m_keyCount - 1; ++i) {
			m_keys[i]         = std::move(m_keys[i + 1]);
			m_subPages[i + 1] = m_subPages[i + 2];
		}
		m_subPages[m_keyCount] = nullptr;
		--m_keyCount;
	}

	/** @brief Elimina `m_keys[pos]` y el hijo izquierdo `m_subPages[pos]`. */
	void removeKeyAndLeftChild(TX pos) {
		for (TX i = pos; i < m_keyCount - 1; ++i) {
			m_keys[i]     = std::move(m_keys[i + 1]);
			m_subPages[i] = m_subPages[i + 1];
		}
		m_subPages[m_keyCount - 1] = m_subPages[m_keyCount];
		m_subPages[m_keyCount]     = nullptr;
		--m_keyCount;
	}
};

/**
 * @class BTreeIterator
 * @brief Iterador in-order con pila explícita para árboles multicamino con datos en nodos internos y hojas (`BaseBTree`, `BaseBStarTree`).
 *
 * @tparam T Tipo de clave.
 * @tparam Dir Dirección del recorrido (`Direction::Asc` o `Direction::Desc`).
 */
template <typename T, Direction Dir>
class BTreeIterator : public GeneralIterator<BTreeIterator<T, Dir>, BTreeEntry<T>> {
  public:
	using Page    = BTreePage<T>;
	using Node    = BTreeEntry<T>;
	using MySelf  = BTreeIterator<T, Dir>;
	using Parent  = GeneralIterator<MySelf, Node>;
	using NodePtr = Node *;
	using Parent::m_ptr;

  private:
	struct Frame {
		Page *page;
		TX idx;
	};
	std::vector<Frame> m_stack;

	void sync() {
		m_ptr = m_stack.empty() ? nullptr : &m_stack.back().page->m_keys[m_stack.back().idx];
	}

	void pushEdge(Page *p) {
		while (p && p->m_keyCount > 0) {
			if constexpr (Dir == Direction::Asc) {
				m_stack.push_back({p, 0});
				p = p->m_subPages[0];
			} else {
				m_stack.push_back({p, p->m_keyCount - 1});
				p = p->m_subPages[p->m_keyCount];
			}
		}
	}

  public:
	explicit BTreeIterator(Page *root = nullptr) : Parent(nullptr) {
		pushEdge(root);
		sync();
	}

	/** @brief Profundidad actual del nodo en el árbol (`0` en la raíz, `-1` en `end()`). */
	TX level() const { return static_cast<TX>(m_stack.size()) - 1; }

	MySelf &operator++() {
		if (m_stack.empty()) return *this;
		if constexpr (Dir == Direction::Asc) {
			TX nextChild = ++m_stack.back().idx;
			if (Page *child = m_stack.back().page->m_subPages[nextChild]) {
				pushEdge(child);
			}
			while (!m_stack.empty() && m_stack.back().idx >= m_stack.back().page->m_keyCount) {
				m_stack.pop_back();
			}
		} else {
			TX nextChild = m_stack.back().idx--;
			if (Page *child = m_stack.back().page->m_subPages[nextChild]) {
				pushEdge(child);
			}
			while (!m_stack.empty() && m_stack.back().idx < 0) {
				m_stack.pop_back();
			}
		}
		sync();
		return *this;
	}
};

/** @brief Rasgos base de nodo e iteradores para `BaseBTree`. */
template <typename T>
struct BTreeTraits {
	using Node             = BTreeEntry<T>;
	using ForwardIterator  = BTreeIterator<T, Direction::Asc>;
	using BackwardIterator = BTreeIterator<T, Direction::Desc>;
};

/** @brief Rasgos con orden ascendente (`std::less<T>`) para `BaseBTree`. */
template <typename T>
struct BTreeAscTraits : public AscendingTraits<T>, public BTreeTraits<T> {
	using value_type = T;
};

/** @brief Rasgos con orden descendente (`std::greater<T>`) para `BaseBTree`. */
template <typename T>
struct BTreeDescTraits : public DescendingTraits<T>, public BTreeTraits<T> {
	using value_type = T;
};

template <typename Traits, template <typename> typename... Mixins>
class BaseBTree;

/** @brief Alias estándar de Árbol B clásico con mixins de consulta, mutación, reversibilidad, serialización y dibujo. */
template <typename Traits>
using BTree = BaseBTree<Traits, Callable, Applicable, Searchable, Reversible, Printable, Readable, Drawable>;

/**
 * @class BaseBTree
 * @brief Árbol B clásico genérico y thread-safe con *hooks* virtuales para derivar `BaseBStarTree` y `BaseBPlusTree`.
 *
 * Convención de `order`: número máximo de claves por página no raíz (`maxKeys = order`, mínimo `order / 2`).
 *
 * @tparam Traits Rasgos del árbol (`BTreeAscTraits` o `BTreeDescTraits`).
 * @tparam Mixins Lista de mixins aplicados al contenedor.
 */
template <typename Traits, template <typename> typename... Mixins>
class BaseBTree : public GeneralContainer<Traits, Mixins...> {
  public:
	using MySelf = BaseBTree;
	using Parent = GeneralContainer<Traits, Mixins...>;
	using typename Parent::value_type;
	using typename Parent::Node;
	using typename Parent::NodePtr;
	using typename Parent::ForwardIterator;
	using BackwardIterator = typename Traits::BackwardIterator;
	using Compare          = typename Traits::Compare;
	using Page             = BTreePage<value_type>;
	using Entry            = BTreeEntry<value_type>;

  protected:
	using Parent::m_mutex;

	bool m_Unique;
	TX m_Order;
	Page *m_pRoot;
	TX m_Height;
	long m_NumKeys;

	static bool equiv(const value_type &a, const value_type &b) {
		Compare cmp;
		return !cmp(a, b) && !cmp(b, a);
	}

	/** @brief Constructor interno que permite a subclases inicializar la capacidad inicial de la raíz sin llamadas virtuales. */
	BaseBTree(TX order, bool unique, TX rootMaxKeys)
		: m_Unique(unique),
		  m_Order(order),
		  m_pRoot(new Page(rootMaxKeys)),
		  m_Height(1),
		  m_NumKeys(0) {}

	/** @brief Capacidad máxima de la raíz al recrearla en `clear()`. */
	virtual TX rootCapacity() const { return m_Order; }

	/** @brief Máximo de claves permitidas en la página `p`. */
	virtual TX maxKeys(const Page * /*p*/) const { return m_Order; }

	/** @brief Mínimo de claves permitidas en la página `p`. */
	virtual TX minKeys(const Page *p) const { return (p == m_pRoot) ? 1 : (m_Order / 2); }

	/** @brief Asegura que exista una raíz asignada (por ejemplo tras un `std::move`). */
	virtual void ensureRoot() {
		if (!m_pRoot) {
			m_pRoot  = new Page(rootCapacity());
			m_Height = 1;
		}
	}

	/** @brief Destruye la raíz actual y crea una nueva raíz vacía. */
	virtual void resetRoot() {
		delete m_pRoot;
		m_pRoot   = new Page(rootCapacity());
		m_Height  = 1;
		m_NumKeys = 0;
	}

	/** @brief Retorna la referencia a la menor entrada del subárbol con raíz en `p`. */
	Entry &getFirstEntry(Page *p) const {
		while (!p->isLeaf()) p = p->m_subPages[0];
		return p->m_keys[0];
	}

	/** @brief Búsqueda recursiva estándar de Árbol B (se detiene al hallar la clave en cualquier nivel). */
	virtual bool searchFrom(Page *p, const value_type &key, Ref &outRef) const {
		if (!p || p->m_keyCount == 0) return false;
		TX pos = p->lowerBound(key, Compare{});
		if (pos < p->m_keyCount && equiv(p->m_keys[pos].getValue(), key)) {
			outRef = p->m_keys[pos].getRef();
			p->m_keys[pos].m_useCounter++;
			return true;
		}
		if (!p->isLeaf()) return searchFrom(p->m_subPages[pos], key, outRef);
		return false;
	}

	/** @brief Inserción recursiva estándar de Árbol B propagando `bt_overflow`. */
	virtual bt_ErrorCode insertInto(Page *p, const value_type &key, Ref ref) {
		TX pos = p->lowerBound(key, Compare{});
		if (m_Unique && pos < p->m_keyCount && equiv(p->m_keys[pos].getValue(), key)) {
			return bt_duplicate;
		}
		if (p->isLeaf()) {
			p->insertKeyAndRightChild(pos, Entry(key, ref), nullptr);
			return (p->m_keyCount > maxKeys(p)) ? bt_overflow : bt_ok;
		}
		bt_ErrorCode err = insertInto(p->m_subPages[pos], key, ref);
		if (err == bt_overflow) {
			handleChildOverflow(p, pos);
			return (p->m_keyCount > maxKeys(p)) ? bt_overflow : bt_ok;
		}
		return err;
	}

	/** @brief Divide 1→2 el hijo `parent->m_subPages[pos]` promoviendo la clave mediana a `parent`. */
	virtual void handleChildOverflow(Page *parent, TX pos) {
		splitChild1To2(parent, pos);
	}

	/** @brief Maneja el desbordamiento de `m_pRoot` creando una nueva raíz y dividiendo la anterior. */
	virtual void handleRootOverflow() {
		Page *newRoot         = new Page(m_Order);
		newRoot->m_subPages[0] = m_pRoot;
		m_pRoot               = newRoot;
		handleChildOverflow(m_pRoot, 0);
		++m_Height;
	}

	/** @brief Divide una página sobrecargada (`m_keyCount == maxKeys + 1`) en dos promoviendo `m_keys[mid]`. */
	void splitChild1To2(Page *parent, TX pos) {
		Page *left  = parent->m_subPages[pos];
		TX total    = left->m_keyCount;
		TX mid      = total / 2;
		Entry sep   = std::move(left->m_keys[mid]);
		Page *right = new Page(m_Order);

		TX rightCount = total - mid - 1;
		for (TX i = 0; i < rightCount; ++i) {
			right->m_keys[i]     = std::move(left->m_keys[mid + 1 + i]);
			right->m_subPages[i] = left->m_subPages[mid + 1 + i];
			left->m_subPages[mid + 1 + i] = nullptr;
		}
		right->m_subPages[rightCount] = left->m_subPages[total];
		left->m_subPages[total]       = nullptr;
		right->m_keyCount             = rightCount;
		left->m_keyCount              = mid;

		parent->insertKeyAndRightChild(pos, sep, right);
	}

	/** @brief Elimina la menor entrada (posición 0 de la hoja más a la izquierda) del subárbol `p`. */
	bt_ErrorCode removeFirstFrom(Page *p) {
		if (p->isLeaf()) {
			p->removeKeyAndRightChild(0);
			return (p->m_keyCount < minKeys(p)) ? bt_underflow : bt_ok;
		}
		bt_ErrorCode err = removeFirstFrom(p->m_subPages[0]);
		if (err == bt_underflow) return handleChildUnderflow(p, 0);
		return err;
	}

	/** @brief Eliminación recursiva estándar de Árbol B (intercambio con sucesor en nodos internos). */
	virtual bt_ErrorCode removeFrom(Page *p, const value_type &key) {
		TX pos = p->lowerBound(key, Compare{});
		bt_ErrorCode err = bt_ok;

		if (pos < p->m_keyCount && equiv(p->m_keys[pos].getValue(), key)) {
			if (p->isLeaf()) {
				p->removeKeyAndRightChild(pos);
				return (p->m_keyCount < minKeys(p)) ? bt_underflow : bt_ok;
			}
			Entry &succ = getFirstEntry(p->m_subPages[pos + 1]);
			std::swap(p->m_keys[pos], succ);
			++pos;
			err = removeFirstFrom(p->m_subPages[pos]);
		} else {
			if (p->isLeaf()) return bt_nofound;
			err = removeFrom(p->m_subPages[pos], key);
		}

		if (err == bt_underflow) return handleChildUnderflow(p, pos);
		return err;
	}

	/** @brief Rota 1 clave desde `sub[sepPos + 1]` hacia `sub[sepPos]` pasando por `parent->m_keys[sepPos]`. */
	void rotateLeftOne(Page *parent, TX sepPos) {
		Page *left  = parent->m_subPages[sepPos];
		Page *right = parent->m_subPages[sepPos + 1];

		left->insertKeyAndRightChild(left->m_keyCount, parent->m_keys[sepPos], right->m_subPages[0]);
		parent->m_keys[sepPos] = std::move(right->m_keys[0]);
		right->removeKeyAndLeftChild(0);
	}

	/** @brief Rota 1 clave desde `sub[sepPos]` hacia `sub[sepPos + 1]` pasando por `parent->m_keys[sepPos]`. */
	void rotateRightOne(Page *parent, TX sepPos) {
		Page *left  = parent->m_subPages[sepPos];
		Page *right = parent->m_subPages[sepPos + 1];

		TX lastIdx = left->m_keyCount - 1;
		right->insertKeyAndLeftChild(0, parent->m_keys[sepPos], left->m_subPages[left->m_keyCount]);
		parent->m_keys[sepPos]       = std::move(left->m_keys[lastIdx]);
		left->m_subPages[left->m_keyCount] = nullptr;
		--left->m_keyCount;
	}

	/** @brief Fusiona `sub[leftPos]`, `parent->m_keys[leftPos]` y `sub[leftPos + 1]` en `sub[leftPos]`. */
	void mergeChildren2To1(Page *parent, TX leftPos) {
		Page *left  = parent->m_subPages[leftPos];
		Page *right = parent->m_subPages[leftPos + 1];

		left->m_keys[left->m_keyCount] = std::move(parent->m_keys[leftPos]);
		++left->m_keyCount;

		for (TX i = 0; i < right->m_keyCount; ++i) {
			left->m_keys[left->m_keyCount]     = std::move(right->m_keys[i]);
			left->m_subPages[left->m_keyCount] = right->m_subPages[i];
			++left->m_keyCount;
		}
		left->m_subPages[left->m_keyCount] = right->m_subPages[right->m_keyCount];

		right->clearEntries();
		delete right;
		parent->removeKeyAndRightChild(leftPos);
	}

	/** @brief Trata el *underflow* en `parent->m_subPages[pos]` mediante préstamo a 1 hermano o fusión 2→1. */
	virtual bt_ErrorCode handleChildUnderflow(Page *parent, TX pos) {
		Page *child = parent->m_subPages[pos];
		TX minC     = minKeys(child);

		if (pos > 0 && parent->m_subPages[pos - 1]->m_keyCount > minC) {
			rotateRightOne(parent, pos - 1);
			return bt_ok;
		}
		if (pos < parent->m_keyCount && parent->m_subPages[pos + 1]->m_keyCount > minC) {
			rotateLeftOne(parent, pos);
			return bt_ok;
		}

		TX leftPos = (pos > 0) ? (pos - 1) : pos;
		mergeChildren2To1(parent, leftPos);
		return (parent->m_keyCount < minKeys(parent)) ? bt_underflow : bt_ok;
	}

	/** @brief Reduce la altura del árbol si `m_pRoot` quedó vacía con un único hijo. */
	virtual void handleRootUnderflow() {
		if (m_pRoot && m_pRoot->m_keyCount == 0 && !m_pRoot->isLeaf()) {
			Page *oldRoot = m_pRoot;
			m_pRoot       = oldRoot->m_subPages[0];
			oldRoot->clearEntries();
			delete oldRoot;
			--m_Height;
		}
	}

  public:
	explicit BaseBTree(TX order = DEFAULT_BTREE_ORDER, bool unique = true)
		: BaseBTree(order < 2 ? 2 : order, unique, order < 2 ? 2 : order) {}

	BaseBTree(const BaseBTree &other) : BaseBTree(other.m_Order, other.m_Unique) {
		*this = other;
	}

	BaseBTree(BaseBTree &&other) noexcept
		: m_Unique(other.m_Unique),
		  m_Order(other.m_Order),
		  m_pRoot(std::exchange(other.m_pRoot, nullptr)),
		  m_Height(std::exchange(other.m_Height, 1)),
		  m_NumKeys(std::exchange(other.m_NumKeys, 0)) {}

	virtual ~BaseBTree() {
		delete m_pRoot;
		m_pRoot = nullptr;
	}

	BaseBTree &operator=(const BaseBTree &other) {
		this->copy_from(other);
		return *this;
	}

	BaseBTree &operator=(BaseBTree &&other) noexcept {
		this->move_from(other, [&] {
			delete m_pRoot;
			m_Unique  = other.m_Unique;
			m_Order   = other.m_Order;
			m_pRoot   = std::exchange(other.m_pRoot, nullptr);
			m_Height  = std::exchange(other.m_Height, 1);
			m_NumKeys = std::exchange(other.m_NumKeys, 0);
		});
		return *this;
	}

	/** @brief Inserta `(key, objID)` manteniendo las invariantes del árbol. */
	bool insert(const value_type &key, Ref objID = 0) {
		std::lock_guard lock(this->m_mutex);
		ensureRoot();
		bt_ErrorCode err = insertInto(m_pRoot, key, objID);
		if (err == bt_duplicate) return false;
		++m_NumKeys;
		if (err == bt_overflow) handleRootOverflow();
		return true;
	}

	/** @brief Elimina una ocurrencia de `key` y reequilibra si hay *underflow*. */
	bool remove(const value_type &key, Ref /*objID*/ = 0) {
		std::lock_guard lock(this->m_mutex);
		if (!m_pRoot || m_pRoot->m_keyCount == 0) return false;
		bt_ErrorCode err = removeFrom(m_pRoot, key);
		if (err == bt_nofound || err == bt_duplicate) return false;
		--m_NumKeys;
		if (err == bt_underflow) handleRootUnderflow();
		return true;
	}

	/** @brief Busca `key` y retorna su `Ref` asociada, o `-1` si no existe. */
	Ref search(const value_type &key) const {
		std::lock_guard lock(this->m_mutex);
		Ref objID = -1;
		searchFrom(m_pRoot, key, objID);
		return objID;
	}

	void push_back(const value_type &value, Ref ref = 0) override { insert(value, ref); }

	void clear() override {
		std::lock_guard lock(this->m_mutex);
		resetRoot();
	}

	/** @brief Reconstruye el árbol tras mutaciones externas (p. ej. vía `ApplyFunction`). */
	void rebuild() override {
		std::lock_guard lock(this->m_mutex);
		std::vector<std::pair<value_type, Ref>> items;
		items.reserve(static_cast<size_t>(m_NumKeys));
		for (const auto &entry : *this) {
			items.emplace_back(entry.getValue(), entry.getRef());
		}
		resetRoot();
		for (const auto &[k, r] : items) {
			insert(k, r);
		}
	}

	long size() const {
		std::lock_guard lock(this->m_mutex);
		return m_NumKeys;
	}

	long height() const {
		std::lock_guard lock(this->m_mutex);
		return m_Height;
	}

	TX getOrder() const { return m_Order; }
	bool isUnique() const { return m_Unique; }

	/** @brief Acceso de solo lectura a la raíz (útil para inspección y pruebas de invariantes). */
	const Page *getRoot() const { return m_pRoot; }

	ForwardIterator begin() const override { return ForwardIterator(m_pRoot); }
	ForwardIterator end() const override { return ForwardIterator(nullptr); }

	BackwardIterator rbegin() const override { return BackwardIterator(m_pRoot); }
	BackwardIterator rend() const override { return BackwardIterator(nullptr); }
};

#endif // __B_TREE_H__
