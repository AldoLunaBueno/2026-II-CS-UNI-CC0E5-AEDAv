/**
 * @file b_plus_tree.h
 * @ingroup trees
 * @brief Árbol B+ (`BaseBPlusTree` / `BPlusTree`) con datos exclusivos en hojas doblemente enlazadas e iterador lineal O(1).
 */

#ifndef __B_PLUS_TREE_H__
#define __B_PLUS_TREE_H__

#include "b_tree.h"

/**
 * @class BPlusTreeIterator
 * @brief Iterador lineal sin pila ($O(1)$ por paso) sobre las hojas doblemente enlazadas de `BaseBPlusTree`.
 *
 * @tparam T Tipo de clave almacenada.
 * @tparam Dir Dirección del recorrido (`Direction::Asc` via `m_pNext` o `Direction::Desc` via `m_pPrev`).
 */
template <typename T, Direction Dir>
class BPlusTreeIterator : public GeneralIterator<BPlusTreeIterator<T, Dir>, BTreeEntry<T>> {
  public:
	using Page    = BTreePage<T>;
	using Node    = BTreeEntry<T>;
	using MySelf  = BPlusTreeIterator<T, Dir>;
	using Parent  = GeneralIterator<MySelf, Node>;
	using NodePtr = Node *;
	using Parent::m_ptr;

  private:
	Page *m_leaf = nullptr;
	TX m_idx     = 0;

	void sync() {
		m_ptr = (m_leaf && m_idx >= 0 && m_idx < m_leaf->m_keyCount) ? &m_leaf->m_keys[m_idx]
																	 : nullptr;
	}

  public:
	explicit BPlusTreeIterator(Page *leaf = nullptr, TX idx = 0)
		: Parent(nullptr), m_leaf(leaf), m_idx(idx) {
		if (m_leaf && m_leaf->m_keyCount == 0) m_leaf = nullptr;
		sync();
	}

	MySelf &operator++() {
		if (!m_leaf) return *this;
		if constexpr (Dir == Direction::Asc) {
			if (++m_idx >= m_leaf->m_keyCount) {
				m_leaf = m_leaf->m_pNext;
				m_idx  = 0;
			}
		} else {
			if (--m_idx < 0) {
				m_leaf = m_leaf->m_pPrev;
				m_idx  = m_leaf ? (m_leaf->m_keyCount - 1) : 0;
			}
		}
		sync();
		return *this;
	}
};

/** @brief Rasgos base de nodo e iteradores lineales sobre hojas para `BaseBPlusTree`. */
template <typename T>
struct BPlusTreeTraits {
	using Node             = BTreeEntry<T>;
	using ForwardIterator  = BPlusTreeIterator<T, Direction::Asc>;
	using BackwardIterator = BPlusTreeIterator<T, Direction::Desc>;
};

/** @brief Rasgos ascendentes (`std::less<T>`) para `BaseBPlusTree`. */
template <typename T>
struct BPlusTreeAscTraits : public AscendingTraits<T>, public BPlusTreeTraits<T> {
	using value_type = T;
};

/** @brief Rasgos descendentes (`std::greater<T>`) para `BaseBPlusTree`. */
template <typename T>
struct BPlusTreeDescTraits : public DescendingTraits<T>, public BPlusTreeTraits<T> {
	using value_type = T;
};

template <typename Traits, template <typename> typename... Mixins>
class BaseBPlusTree;

/** @brief Alias estándar de Árbol B+ con mixins de consulta, mutación, reversibilidad, serialización y dibujo. */
template <typename Traits>
using BPlusTree = BaseBPlusTree<Traits, Callable, Applicable, Searchable, Reversible, Printable, Readable, Drawable>;

/**
 * @class BaseBPlusTree
 * @brief Extiende `BaseBTree` almacenando todos los registros `(key, Ref)` exclusivamente en hojas enlazadas.
 *
 * - Los nodos internos actúan únicamente como índice guía y delegan sus *splits* 1→2 y *merges* 2→1 a `BaseBTree`.
 * - Al dividir una hoja se aplica *copy-up* (la primera clave de la hoja derecha permanece en la hoja y se copia al padre).
 * - Provee `lower_bound(key)` en $O(\log N)$ para escaneos de rango en $O(\log N + K)$.
 *
 * @tparam Traits Rasgos del árbol (`BPlusTreeAscTraits` o `BPlusTreeDescTraits`).
 * @tparam Mixins Lista de mixins aplicados al contenedor.
 */
template <typename Traits, template <typename> typename... Mixins>
class BaseBPlusTree : public BaseBTree<Traits, Mixins...> {
  public:
	using MySelf = BaseBPlusTree;
	using Parent = BaseBTree<Traits, Mixins...>;
	using typename Parent::value_type;
	using typename Parent::Node;
	using typename Parent::NodePtr;
	using typename Parent::ForwardIterator;
	using typename Parent::BackwardIterator;
	using typename Parent::Compare;
	using typename Parent::Page;
	using typename Parent::Entry;

  protected:
	Page *m_pFirstLeaf = nullptr; /**< Primera hoja en el orden del comparador (`begin()`). */
	Page *m_pLastLeaf  = nullptr; /**< Última hoja en el orden del comparador (`rbegin()`). */

	void ensureRoot() override {
		if (!this->m_pRoot) {
			Parent::ensureRoot();
			m_pFirstLeaf = this->m_pRoot;
			m_pLastLeaf  = this->m_pRoot;
		}
	}

	void resetRoot() override {
		Parent::resetRoot();
		m_pFirstLeaf = this->m_pRoot;
		m_pLastLeaf  = this->m_pRoot;
	}

	/** @brief Localiza en $O(\log N)$ la hoja y posición del primer elemento `>= key` según `Compare`. */
	std::pair<Page *, TX> findLowerBound(const value_type &key) const {
		Page *p = this->m_pRoot;
		if (!p || p->m_keyCount == 0) return {nullptr, 0};

		while (!p->isLeaf()) {
			TX pos = this->m_Unique ? p->upperBound(key, Compare{}) : p->lowerBound(key, Compare{});
			p      = p->m_subPages[pos];
		}

		TX pos = p->lowerBound(key, Compare{});
		while (p && pos >= p->m_keyCount) {
			p   = p->m_pNext;
			pos = 0;
		}
		return {p, pos};
	}

	bool searchFrom(Page * /*p*/, const value_type &key, Ref &outRef) const override {
		auto [leaf, pos] = findLowerBound(key);
		if (leaf && pos < leaf->m_keyCount && Parent::equiv(leaf->m_keys[pos].getValue(), key)) {
			outRef = leaf->m_keys[pos].getRef();
			leaf->m_keys[pos].m_useCounter++;
			return true;
		}
		return false;
	}

	bt_ErrorCode insertInto(Page *p, const value_type &key, Ref ref) override {
		if (p->isLeaf()) {
			TX pos = p->lowerBound(key, Compare{});
			if (this->m_Unique && pos < p->m_keyCount &&
				Parent::equiv(p->m_keys[pos].getValue(), key)) {
				return bt_duplicate;
			}
			p->insertKeyAndRightChild(pos, Entry(key, ref), nullptr);
			return (p->m_keyCount > this->maxKeys(p)) ? bt_overflow : bt_ok;
		}

		TX pos           = p->upperBound(key, Compare{});
		bt_ErrorCode err = insertInto(p->m_subPages[pos], key, ref);
		if (err == bt_overflow) {
			handleChildOverflow(p, pos);
			return (p->m_keyCount > this->maxKeys(p)) ? bt_overflow : bt_ok;
		}
		return err;
	}

	/** @brief Divide una hoja sobrecargada 1→2 aplicando *copy-up* y actualizando enlaces `m_pPrev` / `m_pNext`. */
	void splitLeaf1To2(Page *parent, TX pos) {
		Page *left  = parent->m_subPages[pos];
		TX total    = left->m_keyCount;
		TX mid      = total / 2;
		Page *right = new Page(this->m_Order);

		TX rightCount = total - mid;
		for (TX i = 0; i < rightCount; ++i) {
			right->m_keys[i] = std::move(left->m_keys[mid + i]);
		}
		right->m_keyCount = rightCount;
		left->m_keyCount  = mid;

		// Enlazar hoja nueva en la lista doblemente enlazada
		right->m_pNext = left->m_pNext;
		right->m_pPrev = left;
		if (left->m_pNext) left->m_pNext->m_pPrev = right;
		else m_pLastLeaf = right;
		left->m_pNext = right;

		// Copy-up: la primera clave de right sube como guía sin eliminarse de right
		parent->insertKeyAndRightChild(pos, Entry(right->m_keys[0].getValue(), 0), right);
	}

	void handleChildOverflow(Page *parent, TX pos) override {
		if (parent->m_subPages[pos]->isLeaf()) {
			splitLeaf1To2(parent, pos);
		} else {
			Parent::handleChildOverflow(parent, pos);
		}
	}

	bt_ErrorCode removeFrom(Page *p, const value_type &key) override {
		if (p->isLeaf()) {
			TX pos = p->lowerBound(key, Compare{});
			if (pos < p->m_keyCount && Parent::equiv(p->m_keys[pos].getValue(), key)) {
				p->removeKeyAndRightChild(pos);
				return (p->m_keyCount < this->minKeys(p)) ? bt_underflow : bt_ok;
			}
			return bt_nofound;
		}

		TX lo = this->m_Unique ? p->upperBound(key, Compare{}) : p->lowerBound(key, Compare{});
		TX hi = p->upperBound(key, Compare{});
		for (TX pos = lo; pos <= hi; ++pos) {
			bt_ErrorCode err = removeFrom(p->m_subPages[pos], key);
			if (err == bt_nofound) continue;
			if (err == bt_underflow) return handleChildUnderflow(p, pos);
			return err;
		}
		return bt_nofound;
	}

	/** @brief Fusiona dos hojas adyacentes (`leftPos` y `leftPos + 1`) desenlazando la hoja derecha. */
	void mergeLeaves2To1(Page *parent, TX leftPos) {
		Page *left  = parent->m_subPages[leftPos];
		Page *right = parent->m_subPages[leftPos + 1];

		for (TX i = 0; i < right->m_keyCount; ++i) {
			left->m_keys[left->m_keyCount++] = std::move(right->m_keys[i]);
		}

		left->m_pNext = right->m_pNext;
		if (right->m_pNext) right->m_pNext->m_pPrev = left;
		else m_pLastLeaf = left;

		right->clearEntries();
		delete right;
		parent->removeKeyAndRightChild(leftPos);
	}

	bt_ErrorCode handleChildUnderflow(Page *parent, TX pos) override {
		Page *child = parent->m_subPages[pos];
		if (!child->isLeaf()) {
			return Parent::handleChildUnderflow(parent, pos);
		}

		TX minC = this->minKeys(child);

		// Préstamo desde hoja izquierda
		if (pos > 0 && parent->m_subPages[pos - 1]->m_keyCount > minC) {
			Page *leftSib  = parent->m_subPages[pos - 1];
			Entry borrowed = std::move(leftSib->m_keys[leftSib->m_keyCount - 1]);
			--leftSib->m_keyCount;
			child->insertKeyAndLeftChild(0, borrowed, nullptr);
			parent->m_keys[pos - 1] = Entry(child->m_keys[0].getValue(), 0);
			return bt_ok;
		}

		// Préstamo desde hoja derecha
		if (pos < parent->m_keyCount && parent->m_subPages[pos + 1]->m_keyCount > minC) {
			Page *rightSib = parent->m_subPages[pos + 1];
			Entry borrowed = std::move(rightSib->m_keys[0]);
			rightSib->removeKeyAndLeftChild(0);
			child->insertKeyAndRightChild(child->m_keyCount, borrowed, nullptr);
			parent->m_keys[pos] = Entry(rightSib->m_keys[0].getValue(), 0);
			return bt_ok;
		}

		// Fusión 2→1 de hojas
		TX leftPos = (pos > 0) ? (pos - 1) : pos;
		mergeLeaves2To1(parent, leftPos);
		return (parent->m_keyCount < this->minKeys(parent)) ? bt_underflow : bt_ok;
	}

  public:
	explicit BaseBPlusTree(TX order = DEFAULT_BTREE_ORDER, bool unique = true)
		: Parent(order < 2 ? 2 : order, unique, order < 2 ? 2 : order),
		  m_pFirstLeaf(this->m_pRoot),
		  m_pLastLeaf(this->m_pRoot) {}

	BaseBPlusTree(const BaseBPlusTree &other) : BaseBPlusTree(other.m_Order, other.m_Unique) {
		*this = other;
	}

	BaseBPlusTree(BaseBPlusTree &&other) noexcept
		: Parent(std::move(other)),
		  m_pFirstLeaf(std::exchange(other.m_pFirstLeaf, nullptr)),
		  m_pLastLeaf(std::exchange(other.m_pLastLeaf, nullptr)) {}

	~BaseBPlusTree() override = default;

	BaseBPlusTree &operator=(const BaseBPlusTree &other) {
		Parent::operator=(other);
		return *this;
	}

	BaseBPlusTree &operator=(BaseBPlusTree &&other) noexcept {
		this->move_from(other, [&] {
			delete this->m_pRoot;
			this->m_Unique  = other.m_Unique;
			this->m_Order   = other.m_Order;
			this->m_pRoot   = std::exchange(other.m_pRoot, nullptr);
			this->m_Height  = std::exchange(other.m_Height, 1);
			this->m_NumKeys = std::exchange(other.m_NumKeys, 0);
			m_pFirstLeaf    = std::exchange(other.m_pFirstLeaf, nullptr);
			m_pLastLeaf     = std::exchange(other.m_pLastLeaf, nullptr);
		});
		return *this;
	}

	/**
	 * @brief Retorna un iterador al primer elemento `>= key` (según `Compare`) en $O(\log N)$.
	 * @param key Clave límite inferior para iniciar un recorrido por rango.
	 */
	ForwardIterator lower_bound(const value_type &key) const {
		std::lock_guard lock(this->m_mutex);
		auto [leaf, pos] = findLowerBound(key);
		return ForwardIterator(leaf, pos);
	}

	/** @brief Acceso de solo lectura a la primera hoja de la cadena enlazada. */
	const Page *getFirstLeaf() const { return m_pFirstLeaf; }
	/** @brief Acceso de solo lectura a la última hoja de la cadena enlazada. */
	const Page *getLastLeaf() const { return m_pLastLeaf; }

	ForwardIterator begin() const override { return ForwardIterator(m_pFirstLeaf, 0); }
	ForwardIterator end() const override { return ForwardIterator(nullptr, 0); }

	BackwardIterator rbegin() const override {
		return m_pLastLeaf ? BackwardIterator(m_pLastLeaf, m_pLastLeaf->m_keyCount - 1)
						   : BackwardIterator(nullptr, 0);
	}
	BackwardIterator rend() const override { return BackwardIterator(nullptr, 0); }
};

#endif // __B_PLUS_TREE_H__
