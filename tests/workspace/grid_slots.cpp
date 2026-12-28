#include "workspace/layout/grid_slots.hpp"

#include <iostream>

int main() {
    const HTGridShape shape{3, 4, 2};
    if (shape.index({0, 0, 0}) != 0 || shape.index({0, 2, 1}) != 5 ||
        shape.index({1, 2, 3}) != 23 || shape.index({1, 0, -1}) != -1 ||
        shape.index({0, 3, 0}) != -1 || shape.index({0, 0, 4}) != -1 ||
        shape.index({2, 0, 0}) != -1 || HTGridShape{}.index({0, 0, 0}) != -1) {
        std::cerr << "Grid coordinates escaped their row or layer\n";
        return 1;
    }

    HTGridWorkspaces first;
    first.local = {2, 1};
    for (auto id : {1, 2, 3, 4, 6, 7, 9})
        first.add_rule(id, std::nullopt, 0);
    if (first.arrange({3, 3, 1}, {}) != std::vector<int64_t>{1, 2, 3, 4, 5, 6, 7, 8, 9}) {
        std::cerr << "An unbound layout rule punched a hole in the grid\n";
        return 1;
    }

    HTGridWorkspaces second;
    second.local = {14, 11, 13, 12};
    for (auto id : {12, 11, 12})
        second.add_rule(id, 1, 1);
    second.add_rule(15, 0, 1);
    second.unavailable.insert({1, 2, 3, 4, 5, 6, 7, 8, 9, 10});
    const auto arranged = second.arrange({2, 2, 2},
                                         {
                                             {11, {0, 1, 0}},
                                             {12, {0, 0, 0}},
                                             {14, {0, 0, 1}},
                                             {13, {2, 1, 1}},
                                         });
    if (arranged != std::vector<int64_t>{11, 12, 14, 13, 16, 17, 18, 19}) {
        std::cerr << "Rebinding disturbed rule order, a resident or a sibling monitor\n";
        return 1;
    }

    HTGridWorkspaces moved;
    moved.local = {25, 2};
    moved.add_rule(21, 0, 0);
    moved.add_rule(25, 1, 0);
    moved.unavailable.insert(21);
    if (moved.arrange({3, 1, 1}, {{25, {0, 0, 0}}}) != std::vector<int64_t>{25, 2, 1}) {
        std::cerr << "A rule overrode the live monitor or displaced an occupied slot\n";
        return 1;
    }
}
