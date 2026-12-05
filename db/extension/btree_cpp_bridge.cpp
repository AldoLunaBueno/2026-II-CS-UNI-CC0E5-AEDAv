#include "btree_cpp_bridge.h"
#include "containers/trees/b_plus_tree.h"
#include "types.h"

#include <cstdlib>
#include <cstring>
#include <vector>

struct BTreeCppHandle {
    BPlusTree<BPlusTreeAscTraits<double>> tree;
    std::vector<std::vector<BTreeCppTid>> buckets;

    explicit BTreeCppHandle(TX order) : tree(order, true) {}
};

extern "C" {

BTreeCppHandle *btree_cpp_create(TX order) {
    return new BTreeCppHandle(order > 0 ? order : DEFAULT_BTREE_ORDER);
}

void btree_cpp_destroy(BTreeCppHandle *handle) {
    delete handle;
}

void btree_cpp_insert_key(BTreeCppHandle *handle, double key, uint32_t block, uint16_t offset) {
    if (!handle) return;

    BTreeCppTid tid{block, offset};
    Ref existing_bucket = handle->tree.search(key);
    if (existing_bucket >= 0 && static_cast<size_t>(existing_bucket) < handle->buckets.size()) {
        handle->buckets[existing_bucket].push_back(tid);
        return;
    }

    Ref new_bucket = static_cast<Ref>(handle->buckets.size());
    handle->buckets.push_back({tid});
    handle->tree.insert(key, new_bucket);
}

BTreeCppResult btree_cpp_scan_range(
    BTreeCppHandle *handle,
    TX has_min, double min_val, TX min_inclusive,
    TX has_max, double max_val, TX max_inclusive
) {
    BTreeCppResult res{nullptr, 0};
    if (!handle) return res;

    // Caso puntual exacto: min == max inclusivo -> usar BPlusTree::search directamente
    if (has_min && has_max && min_inclusive && max_inclusive && min_val == max_val) {
        Ref bucket_id = handle->tree.search(min_val);
        if (bucket_id >= 0 && static_cast<size_t>(bucket_id) < handle->buckets.size()) {
            const auto &tids = handle->buckets[bucket_id];
            res.count = tids.size();
            if (res.count > 0) {
                res.tids = static_cast<BTreeCppTid *>(std::malloc(res.count * sizeof(BTreeCppTid)));
                std::memcpy(res.tids, tids.data(), res.count * sizeof(BTreeCppTid));
            }
        }
        return res;
    }

    // Escaneo de rango en O(log N + K) aprovechando lower_bound y hojas enlazadas de BPlusTree
    std::vector<BTreeCppTid> out;
    auto it = has_min ? handle->tree.lower_bound(min_val) : handle->tree.begin();
    auto end = handle->tree.end();

    for (; it != end; ++it) {
        double k = (*it).getValue();
        if (has_min && !min_inclusive && k <= min_val) {
            continue;
        }
        if (has_max) {
            if (max_inclusive ? (k > max_val) : (k >= max_val)) {
                break;
            }
        }
        Ref bucket_id = (*it).getRef();
        if (bucket_id >= 0 && static_cast<size_t>(bucket_id) < handle->buckets.size()) {
            const auto &tids = handle->buckets[bucket_id];
            out.insert(out.end(), tids.begin(), tids.end());
        }
    }

    res.count = out.size();
    if (res.count > 0) {
        res.tids = static_cast<BTreeCppTid *>(std::malloc(res.count * sizeof(BTreeCppTid)));
        std::memcpy(res.tids, out.data(), res.count * sizeof(BTreeCppTid));
    }
    return res;
}

void btree_cpp_free_result(BTreeCppResult *result) {
    if (result && result->tids) {
        std::free(result->tids);
        result->tids = nullptr;
        result->count = 0;
    }
}

} // extern "C"
