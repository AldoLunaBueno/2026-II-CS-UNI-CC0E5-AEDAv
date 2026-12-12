/**
 * @file b_star_tree.h
 * @ingroup trees
 * @brief Árbol B* (`BaseBStarTree` / `BStarTree`) con ocupación mínima de 2/3, redistribución previa, *splits* 2→3 y *merges* 3→2.
 */

#ifndef __B_STAR_TREE_H__
#define __B_STAR_TREE_H__

#include "b_tree.h"
#include <array>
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
 * Todas las cotas estructurales derivan de las constantes nombradas de la ventana local B* (`kSplitSrcPages = 2`,
 * `kSplitDstPages = 3`), sin números mágicos y generalizado para cualquier orden `order >= kMinOrder`.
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
	static constexpr TX kMinOrder       = 3; /**< Orden mínimo para que `floor(2M / 3) >= 2`. */
	static constexpr TX kSplitSrcPages  = 2; /**< Páginas llenas que entran a un split (2→3) y salen de un merge (3→2). */
	static constexpr TX kSplitDstPages  = 3; /**< Páginas resultantes tras un split (2→3) y ventana de merge (3→2). */
	static constexpr TX kSplitPromoted  = kSplitDstPages - 1; /**< Separadores promovidos al padre / mínimo de claves en raíz no hoja. */
	static constexpr TX kMergeSeparators = kSplitSrcPages - 1; /**< Separadores retenidos en el padre tras fusionar `kSplitDstPages -> kSplitSrcPages`. */
	static constexpr TX kFillNum        = kSplitSrcPages;     /**< Numerador del factor de ocupación mínimo (`2/3`). */
	static constexpr TX kFillDen        = kSplitDstPages;     /**< Denominador del factor de ocupación mínimo (`2/3`). */

	static constexpr TX clampOrder(TX order) { return (order < kMinOrder) ? kMinOrder : order; }

	static constexpr TX computeRootCapacity(TX order) {
		return kSplitSrcPages * order + kMergeSeparators;
	}

	TX rootCapacity() const override { return computeRootCapacity(this->m_Order); }

	TX maxKeys(const Page *p) const override {
		return (p == this->m_pRoot) ? rootCapacity() : this->m_Order;
	}

	TX minKeys(const Page *p) const override {
		return (p == this->m_pRoot) ? kSplitPromoted : (kFillNum * this->m_Order) / kFillDen;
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

	/** @brief Reparte equitativamente `tmpKeys` y `tmpSubPages` en `kSplitDstPages` páginas y `kSplitPromoted` separadores. */
	void distributeIntoPages(std::vector<Entry> &tmpKeys,
							 std::vector<Page *> &tmpSubPages,
							 Page *const *dstPages,
							 TX numDstPages,
							 Entry *promotedOut) {
		const TX numPromoted = numDstPages - 1;
		TX remaining         = static_cast<TX>(tmpKeys.size()) - numPromoted;
		TX idx               = 0;

		for (TX p = 0; p < numDstPages; ++p) {
			TX pagesLeft = numDstPages - p;
			TX count     = remaining / pagesLeft;
			remaining   -= count;

			for (TX i = 0; i < count; ++i, ++idx) {
				dstPages[p]->m_keys[i]     = std::move(tmpKeys[idx]);
				dstPages[p]->m_subPages[i] = tmpSubPages[idx];
			}
			dstPages[p]->m_subPages[count] = tmpSubPages[idx];
			dstPages[p]->m_keyCount        = count;

			if (p < numPromoted) {
				promotedOut[p] = std::move(tmpKeys[idx++]);
			}
		}
	}

	/** @brief Divide `kSplitSrcPages` páginas adyacentes llenas en `kSplitDstPages` páginas subiendo `kSplitPromoted` claves. */
	void splitChild2To3(Page *parent, TX leftIdx) {
		std::array<Page *, kSplitDstPages> dstPages{};
		for (TX p = 0; p < kSplitSrcPages; ++p) {
			dstPages[p] = parent->m_subPages[leftIdx + p];
		}
		for (TX p = kSplitSrcPages; p < kSplitDstPages; ++p) {
			dstPages[p] = new Page(this->m_Order);
		}

		const TX expectedTotal = kSplitSrcPages * this->m_Order + kSplitPromoted;
		std::vector<Entry> tmpKeys;
		std::vector<Page *> tmpSubPages;
		tmpKeys.reserve(static_cast<size_t>(expectedTotal));
		tmpSubPages.reserve(static_cast<size_t>(expectedTotal + 1));

		for (TX p = 0; p < kSplitSrcPages; ++p) {
			if (p > 0) tmpKeys.push_back(std::move(parent->m_keys[leftIdx + p - 1]));
			collectPage(dstPages[p], tmpKeys, tmpSubPages);
		}
		assert(static_cast<TX>(tmpKeys.size()) == expectedTotal);

		std::array<Entry, kSplitPromoted> promoted{};
		distributeIntoPages(tmpKeys, tmpSubPages, dstPages.data(), kSplitDstPages, promoted.data());

		parent->m_keys[leftIdx]         = std::move(promoted[0]);
		parent->m_subPages[leftIdx]     = dstPages[0];
		parent->m_subPages[leftIdx + 1] = dstPages[1];
		parent->insertKeyAndRightChild(leftIdx + 1, promoted[1], dstPages[2]);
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
		const TX expectedTotal = rootCapacity() + 1;
		std::vector<Entry> tmpKeys;
		std::vector<Page *> tmpSubPages;
		tmpKeys.reserve(static_cast<size_t>(expectedTotal));
		tmpSubPages.reserve(static_cast<size_t>(expectedTotal + 1));

		collectPage(this->m_pRoot, tmpKeys, tmpSubPages);
		assert(static_cast<TX>(tmpKeys.size()) == expectedTotal);

		std::array<Page *, kSplitDstPages> children{};
		for (TX p = 0; p < kSplitDstPages; ++p) {
			children[p] = new Page(this->m_Order);
		}

		std::array<Entry, kSplitPromoted> promoted{};
		distributeIntoPages(tmpKeys, tmpSubPages, children.data(), kSplitDstPages, promoted.data());

		for (TX i = 0; i < kSplitPromoted; ++i) {
			this->m_pRoot->m_keys[i] = std::move(promoted[i]);
		}
		for (TX p = 0; p < kSplitDstPages; ++p) {
			this->m_pRoot->m_subPages[p] = children[p];
		}
		this->m_pRoot->m_keyCount = kSplitPromoted;
		++this->m_Height;
	}

	/** @brief Fusiona los `kSplitDstPages` hijos de `m_pRoot` de vuelta en la raíz (reduce altura en 1). */
	void mergeRoot3To1() {
		std::array<Page *, kSplitDstPages> children{};
		for (TX p = 0; p < kSplitDstPages; ++p) {
			children[p] = this->m_pRoot->m_subPages[p];
		}

		std::vector<Entry> tmpKeys;
		std::vector<Page *> tmpSubPages;
		for (TX p = 0; p < kSplitDstPages; ++p) {
			if (p > 0) tmpKeys.push_back(std::move(this->m_pRoot->m_keys[p - 1]));
			collectPage(children[p], tmpKeys, tmpSubPages);
			delete children[p];
		}

		this->m_pRoot->clearEntries();
		TX nKeys = static_cast<TX>(tmpKeys.size());
		assert(nKeys <= rootCapacity());
		for (TX i = 0; i < nKeys; ++i) {
			this->m_pRoot->m_keys[i]     = std::move(tmpKeys[i]);
			this->m_pRoot->m_subPages[i] = tmpSubPages[i];
		}
		this->m_pRoot->m_subPages[nKeys] = tmpSubPages[nKeys];
		this->m_pRoot->m_keyCount        = nKeys;
		--this->m_Height;
	}

	/** @brief Fusiona `kSplitDstPages` hijos adyacentes y `kSplitPromoted` separadores en `kSplitSrcPages` hijos y `kMergeSeparators` separador. */
	bt_ErrorCode mergeChildren3To2(Page *parent, TX centerPos) {
		const TX firstIdx = centerPos - 1;
		std::array<Page *, kSplitDstPages> srcPages{};
		for (TX p = 0; p < kSplitDstPages; ++p) {
			srcPages[p] = parent->m_subPages[firstIdx + p];
		}

		std::vector<Entry> tmpKeys;
		std::vector<Page *> tmpSubPages;
		for (TX p = 0; p < kSplitDstPages; ++p) {
			if (p > 0) tmpKeys.push_back(std::move(parent->m_keys[firstIdx + p - 1]));
			collectPage(srcPages[p], tmpKeys, tmpSubPages);
		}
		for (TX p = kSplitSrcPages; p < kSplitDstPages; ++p) {
			delete srcPages[p];
		}

		std::array<Page *, kSplitSrcPages> dstPages{srcPages[0], srcPages[1]};
		std::array<Entry, kMergeSeparators> keptSep{};
		distributeIntoPages(tmpKeys, tmpSubPages, dstPages.data(), kSplitSrcPages, keptSep.data());

		parent->m_keys[firstIdx] = std::move(keptSep[0]);
		parent->removeKeyAndRightChild(centerPos);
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

		// Ajustar pos al centro de la ventana de kSplitDstPages hermanos (pos - 1, pos, pos + 1)
		if (pos == 0) ++pos;
		else if (pos == parent->m_keyCount) --pos;

		// Paso 2: intentar préstamo a 2 pasos usando ambos hermanos de la ventana
		Page *pLeft  = parent->m_subPages[pos - 1];
		Page *pMid   = parent->m_subPages[pos];
		Page *pRight = parent->m_subPages[pos + 1];
		if (pLeft->m_keyCount + pMid->m_keyCount + pRight->m_keyCount >= kSplitDstPages * minC) {
			if (pLeft->m_keyCount < minC) {
				this->rotateLeftOne(parent, pos);
				this->rotateLeftOne(parent, pos - 1);
			} else if (pRight->m_keyCount < minC) {
				this->rotateRightOne(parent, pos - 1);
				this->rotateRightOne(parent, pos);
			}
			return bt_ok;
		}

		// Paso 3: fusión 3→1 en la raíz o 3→2 en nodos generales
		if (parent == this->m_pRoot && parent->m_keyCount == kSplitPromoted) {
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
		: Parent(clampOrder(order), unique, computeRootCapacity(clampOrder(order))) {}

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
