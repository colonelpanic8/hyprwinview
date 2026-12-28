#pragma once

#include <algorithm>
#include <cstdint>
#include <optional>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "../limits.hpp"

struct HTGridSlot {
    int layer;
    int x;
    int y;
};

struct HTGridShape {
    int cols   = 0;
    int rows   = 0;
    int layers = 0;

    int index(HTGridSlot slot) const {
        return static_cast<int>(
            HT::grid_slot_index(slot.layer, slot.x, slot.y, layers, rows, cols));
    }
};

struct HTGridWorkspaces {
    std::unordered_set<int64_t> unavailable;
    std::vector<int64_t>        bound;
    std::vector<int64_t>        local;

    void add_rule(int64_t id, std::optional<int64_t> owner, int64_t monitor) {
        // Layout-only rules must leave the ID available to the synthetic filler.
        if (!owner)
            return;
        if (*owner == monitor)
            bound.push_back(id);
        else
            unavailable.insert(id);
    }

    std::vector<int64_t> arrange(HTGridShape                                    shape,
                                 const std::unordered_map<int64_t, HTGridSlot>& prior) {
        std::vector<int64_t>        slots(shape.cols * shape.rows * shape.layers);
        std::unordered_set<int64_t> placed;
        size_t                      cursor = 0;
        auto                        next   = [&](int64_t id) {
            while (cursor < slots.size() && slots[cursor] != 0)
                ++cursor;
            if (cursor < slots.size() && placed.insert(id).second)
                slots[cursor++] = id;
        };

        // Rules are authoritative for ordering. A previous monitor binding may
        // have put a now-bound workspace in a completely different slot.
        std::sort(bound.begin(), bound.end());
        for (auto id : bound)
            if (!unavailable.contains(id))
                next(id);

        // Keep residents in their prior slots before assigning new arrivals.
        std::sort(local.begin(), local.end());
        for (auto id : local) {
            const auto it = prior.find(id);
            if (it == prior.end() || placed.contains(id))
                continue;
            const int index = shape.index(it->second);
            if (index < 0)
                continue;
            auto& slot = slots[index];
            if (slot == 0) {
                slot = id;
                placed.insert(id);
            }
        }
        for (auto id : local)
            next(id);

        int64_t candidate = 1;
        for (auto& slot : slots) {
            if (slot != 0)
                continue;
            while (unavailable.contains(candidate) || placed.contains(candidate))
                ++candidate;
            slot = candidate++;
        }
        return slots;
    }
};
