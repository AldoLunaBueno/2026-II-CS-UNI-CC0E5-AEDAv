/**
 * @file b_star_tree.h
 * @ingroup trees
 * @brief Árbol B* (`BaseBStarTree` / `BStarTree`) con ocupación mínima de 2/3, redistribución previa, *splits* 2→3 y *merges* 3→2.
 */

#ifndef __B_STAR_TREE_H__
#define __B_STAR_TREE_H__

#include "b_tree.h"
#include <vector>

/** @brief Rasgos base para `BaseBStarTree` (reutiliza `BTreeEntry` y `BTreeIterator`). */
template <typename T>
using BStarTreeTraits = BTreeTraits<T>;

/** @brief Rasgos con orden ascendente (`std::less<T>`) para `BaseBStarTree`. */
template <typename T>
using BStarTreeAscTraits = BTreeAscTraits<T>;

/** @brief Rasgos con orden descendente (`std::greater<T>`) para `BaseBStarTree`. */
template <typename T>
using BStarTreeDescTraits = BTreeDescTraits<T>;

template <typename Traits, template <typename> typename... Mixins>
class BaseBStarTree;

/** @brief Alias estándar de Árbol B* con mixins de consulta, mutación, reversibilidad, serialización y dibujo. */
template <typename Traits>
using BStarTree = BaseBStarTree<Traits, Callable, Applicable, Searchable, Reversible, Printable, Readable, Drawable>;

/**
 * @class BaseBStarTree
 * @brief Extiende `BaseBTree` aplicando las reglas de Knuth para árboles B*.
 *
 * - Capacidad de la raíz: `2 * order + 1` claves (mínimo `2` cuando no es hoja).
 * - Capacidad de páginas internas/hojas: `order` claves (mínimo `2 * order / 3`, con `order >= 3`).
 * - En *overflow*: redistribuye hacia el hermano adyacente con más celdas libres; si ambos están llenos, divide 2 páginas en 3.
 * - En *underflow*: intenta pedir prestado a 1 hermano, luego a 2 hermanos; si no es posible, fusiona 3 páginas en 2 (o 3 en 1 si es la raíz con 2 claves).
 *
 * @tparam Traits Rasgos del árbol (`BStarTreeAscTraits` o `BStarTreeDescTraits`).
 * @tparam Mixins Lista de mixins aplicados al contenedor.
 */
template <typename Traits, template <typename> typename... Mixins>
class BaseBStarTree : public BaseBTree<Traits, Mixins...> {
  public:
	using MySelf = BaseBStarTree;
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
	TX rootCapacity() const override { return 2 * this->m_Order + 1; }

	TX maxKeys(const Page *p) const override {
		return (p == this->m_pRoot) ? (2 * this->m_Order + 1) : this->m_Order;
	}

	TX minKeys(const Page *p) const override {
		return (p == this->m_pRoot) ? 2 : (2 * this->m_Order) / 3;
	}

	/** @brief Vuelca las claves y subpáginas de `page` al final de `tmpKeys` / `tmpSubPages` y limpia `page` sin destruir hijos. */
	void collectPage(Page *page, std::vector<Entry> &tmpKeys, std::vector<Page *> &tmpSubPages) {
		for (TX i = 0; i < page->m_keyCount; ++i) {
			tmpKeys.push_back(std::move(page->m_keys[i]));
			tmpSubPages.push_back(page->m_subPages[i]);
		}
		tmpSubPages.push_back(page->m_subPages[page->m_keyCount]);
		page->clearEntries();
	}

	/** @brief Balancea claves de derecha a izquierda entre `sub[rightPos - 1]` y `sub[rightPos]`. */
	void redistributeR2L(Page *parent, TX rightPos) {
		Page *source = parent->m_subPages[rightPos];
		Page *target = parent->m_subPages[rightPos - 1];
		TX minSrc    = minKeys(source);

		while (source->m_keyCount > minSrc && target->m_keyCount < source->m_keyCount) {
			this->rotateLeftOne(parent, rightPos - 1);
		}
	}

	/** @brief Balancea claves de izquierda a derecha entre `sub[leftPos]` y `sub[leftPos + 1]`. */
	void redistributeL2R(Page *parent, TX leftPos) {
		Page *source = parent->m_subPages[leftPos];
		Page *target = parent->m_subPages[leftPos + 1];
		TX minSrc    = minKeys(source);

		while (source->m_keyCount > minSrc && target->m_keyCount < source->m_keyCount) {
			this->rotateRightOne(parent, leftPos);
		}
	}

	/** @brief Reparte `tmpKeys` y `tmpSubPages` equitativamente en 3 páginas y 2 separadores. */
	void splitInto3(std::vector<Entry> &tmpKeys, std::vector<Page *> &tmpSubPages, Page *pChild1,
					Page *pChild2, Page *pChild3, Entry &oi1, Entry &oi2) {
		TX total = static_cast<TX>(tmpKeys.size());
		assert(total >= 8);
		TX k  = total - 2;
		TX c1 = k / 3;
		TX c2 = (k - c1) / 2;
		TX c3 = k - c1 - c2;

		TX idx = 0;
		for (TX i = 0; i < c1; ++i, ++idx) {
			pChild1->m_keys[i]     = std::move(tmpKeys[idx]);
			pChild1->m_subPages[i] = tmpSubPages[idx];
		}
		pChild1->m_subPages[c1] = tmpSubPages[idx];
		pChild1->m_keyCount     = c1;

		oi1 = std::move(tmpKeys[idx++]);

		for (TX i = 0; i < c2; ++i, ++idx) {
			pChild2->m_keys[i]     = std::move(tmpKeys[idx]);
			pChild2->m_subPages[i] = tmpSubPages[idx];
		}
		pChild2->m_subPages[c2] = tmpSubPages[idx];
		pChild2->m_keyCount     = c2;

		oi2 = std::move(tmpKeys[idx++]);

		for (TX i = 0; i < c3; ++i, ++idx) {
			pChild3->m_keys[i]     = std::move(tmpKeys[idx]);
			pChild3->m_subPages[i] = tmpSubPages[idx];
		}
		pChild3->m_subPages[c3] = tmpSubPages[idx];
		pChild3->m_keyCount     = c3;
	}

	/** @brief Divide 2 páginas adyacentes llenas (`leftIdx` y `leftIdx + 1`) en 3 páginas subiendo 2 claves. */
	void splitChild2To3(Page *parent, TX leftIdx) {
		Page *pChild1 = parent->m_subPages[leftIdx];
		Page *pChild2 = parent->m_subPages[leftIdx + 1];

		std::vector<Entry> tmpKeys;
		std::vector<Page *> tmpSubPages;
		tmpKeys.reserve(static_cast<size_t>(pChild1->m_keyCount + pChild2->m_keyCount + 1));
		tmpSubPages.reserve(static_cast<size_t>(pChild1->m_keyCount + pChild2->m_keyCount + 2));

		collectPage(pChild1, tmpKeys, tmpSubPages);
		tmpKeys.push_back(std::move(parent->m_keys[leftIdx]));
		collectPage(pChild2, tmpKeys, tmpSubPages);

		Page *pChild3 = new Page(this->m_Order);
		Entry oi1, oi2;
		splitInto3(tmpKeys, tmpSubPages, pChild1, pChild2, pChild3, oi1, oi2);

		parent->m_keys[leftIdx]         = std::move(oi1);
		parent->m_subPages[leftIdx]     = pChild1;
		parent->m_subPages[leftIdx + 1] = pChild2;
		parent->insertKeyAndRightChild(leftIdx + 1, oi2, pChild3);
	}

	void handleChildOverflow(Page *parent, TX pos) override {
		TX freeLeft  = (pos > 0) ? (this->m_Order - parent->m_subPages[pos - 1]->m_keyCount) : 0;
		TX freeRight = (pos < parent->m_keyCount)
						   ? (this->m_Order - parent->m_subPages[pos + 1]->m_keyCount)
						   : 0;

		if (freeLeft > 0 || freeRight > 0) {
			if (freeLeft > freeRight) redistributeR2L(parent, pos);
			else redistributeL2R(parent, pos);
			return;
		}

		TX leftIdx = (pos > 0) ? (pos - 1) : pos;
		splitChild2To3(parent, leftIdx);
	}

	void handleRootOverflow() override {
		std::vector<Entry> tmpKeys;
		std::vector<Page *> tmpSubPages;
		tmpKeys.reserve(static_cast<size_t>(this->m_pRoot->m_keyCount));
		tmpSubPages.reserve(static_cast<size_t>(this->m_pRoot->m_keyCount + 1));

		collectPage(this->m_pRoot, tmpKeys, tmpSubPages);

		Page *pChild1 = new Page(this->m_Order);
		Page *pChild2 = new Page(this->m_Order);
		Page *pChild3 = new Page(this->m_Order);
		Entry oi1, oi2;
		splitInto3(tmpKeys, tmpSubPages, pChild1, pChild2, pChild3, oi1, oi2);

		this->m_pRoot->m_keys[0]     = std::move(oi1);
		this->m_pRoot->m_keys[1]     = std::move(oi2);
		this->m_pRoot->m_subPages[0] = pChild1;
		this->m_pRoot->m_subPages[1] = pChild2;
		this->m_pRoot->m_subPages[2] = pChild3;
		this->m_pRoot->m_keyCount    = 2;
		++this->m_Height;
	}

	/** @brief Fusiona los 3 hijos de `m_pRoot` de vuelta en la raíz (reduce altura en 1). */
	void mergeRoot3To1() {
		Page *pChild1 = this->m_pRoot->m_subPages[0];
		Page *pChild2 = this->m_pRoot->m_subPages[1];
		Page *pChild3 = this->m_pRoot->m_subPages[2];

		std::vector<Entry> tmpKeys;
		std::vector<Page *> tmpSubPages;
		collectPage(pChild1, tmpKeys, tmpSubPages);
		tmpKeys.push_back(std::move(this->m_pRoot->m_keys[0]));
		collectPage(pChild2, tmpKeys, tmpSubPages);
		tmpKeys.push_back(std::move(this->m_pRoot->m_keys[1]));
		collectPage(pChild3, tmpKeys, tmpSubPages);

		delete pChild1;
		delete pChild2;
		delete pChild3;

		this->m_pRoot->clearEntries();
		TX nKeys = static_cast<TX>(tmpKeys.size());
		for (TX i = 0; i < nKeys; ++i) {
			this->m_pRoot->m_keys[i]     = std::move(tmpKeys[i]);
			this->m_pRoot->m_subPages[i] = tmpSubPages[i];
		}
		this->m_pRoot->m_subPages[nKeys] = tmpSubPages[nKeys];
		this->m_pRoot->m_keyCount        = nKeys;
		--this->m_Height;
	}

	/** @brief Fusiona 3 hijos (`pos - 1`, `pos`, `pos + 1`) y 2 separadores en 2 hijos y 1 separador. */
	bt_ErrorCode mergeChildren3To2(Page *parent, TX pos) {
		Page *pChild1 = parent->m_subPages[pos - 1];
		Page *pChild2 = parent->m_subPages[pos];
		Page *pChild3 = parent->m_subPages[pos + 1];

		std::vector<Entry> tmpKeys;
		std::vector<Page *> tmpSubPages;
		collectPage(pChild1, tmpKeys, tmpSubPages);
		tmpKeys.push_back(std::move(parent->m_keys[pos - 1]));
		collectPage(pChild2, tmpKeys, tmpSubPages);
		tmpKeys.push_back(std::move(parent->m_keys[pos]));
		collectPage(pChild3, tmpKeys, tmpSubPages);
		delete pChild3;

		TX total = static_cast<TX>(tmpKeys.size());
		TX k     = total - 1;
		TX c1    = k / 2;
		TX c2    = k - c1;

		for (TX i = 0; i < c1; ++i) {
			pChild1->m_keys[i]     = std::move(tmpKeys[i]);
			pChild1->m_subPages[i] = tmpSubPages[i];
		}
		pChild1->m_subPages[c1] = tmpSubPages[c1];
		pChild1->m_keyCount     = c1;

		parent->m_keys[pos - 1] = std::move(tmpKeys[c1]);

		TX base = c1 + 1;
		for (TX i = 0; i < c2; ++i) {
			pChild2->m_keys[i]     = std::move(tmpKeys[base + i]);
			pChild2->m_subPages[i] = tmpSubPages[base + i];
		}
		pChild2->m_subPages[c2] = tmpSubPages[base + c2];
		pChild2->m_keyCount     = c2;

		parent->removeKeyAndRightChild(pos);
		return (parent->m_keyCount < minKeys(parent)) ? bt_underflow : bt_ok;
	}

	bt_ErrorCode handleChildUnderflow(Page *parent, TX pos) override {
		TX minC = minKeys(parent->m_subPages[pos]);

		// Paso 1: intentar préstamo de 1 hermano inmediato
		TX nkol = (pos > 0) ? parent->m_subPages[pos - 1]->m_keyCount : 0;
		TX nkor = (pos < parent->m_keyCount) ? parent->m_subPages[pos + 1]->m_keyCount : 0;

		if (nkol > nkor && nkol > minC) {
			redistributeL2R(parent, pos - 1);
			return bt_ok;
		}
		if (nkor >= nkol && nkor > minC) {
			redistributeR2L(parent, pos + 1);
			return bt_ok;
		}

		// Ajustar pos al centro de la terna (pos - 1, pos, pos + 1)
		if (pos == 0) ++pos;
		else if (pos == parent->m_keyCount) --pos;

		// Paso 2: intentar préstamo a 2 pasos usando ambos hermanos de la terna
		Page *p1 = parent->m_subPages[pos - 1];
		Page *p2 = parent->m_subPages[pos];
		Page *p3 = parent->m_subPages[pos + 1];
		if (p1->m_keyCount + p2->m_keyCount + p3->m_keyCount >= 3 * minC) {
			if (p1->m_keyCount < minC) {
				this->rotateLeftOne(parent, pos);
				this->rotateLeftOne(parent, pos - 1);
			} else if (p3->m_keyCount < minC) {
				this->rotateRightOne(parent, pos - 1);
				this->rotateRightOne(parent, pos);
			}
			return bt_ok;
		}

		// Paso 3: fusión 3→1 en la raíz o 3→2 en nodos generales
		if (parent == this->m_pRoot && parent->m_keyCount == 2) {
			mergeRoot3To1();
			return bt_ok;
		}
		return mergeChildren3To2(parent, pos);
	}

	void handleRootUnderflow() override {
		// En B* la altura se reduce exclusivamente en mergeRoot3To1(); si la raíz es hoja puede quedar vacía.
	}

  public:
	explicit BaseBStarTree(TX order = DEFAULT_BTREE_ORDER, bool unique = true)
		: Parent(order < 3 ? 3 : order, unique, 2 * (order < 3 ? 3 : order) + 1) {}

	BaseBStarTree(const BaseBStarTree &other) : BaseBStarTree(other.m_Order, other.m_Unique) {
		*this = other;
	}

	BaseBStarTree(BaseBStarTree &&other) noexcept = default;
	~BaseBStarTree() override                     = default;

	BaseBStarTree &operator=(const BaseBStarTree &other) {
		Parent::operator=(other);
		return *this;
	}

	BaseBStarTree &operator=(BaseBStarTree &&other) noexcept {
		Parent::operator=(std::move(other));
		return *this;
	}
};

#endif // __B_STAR_TREE_H__
