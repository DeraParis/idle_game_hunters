#pragma once
#include <algorithm>
#include <thread>
#include <vector>

// Runs row(j) for every j in [0, count), spread over the processor cores.
template <class Row>
void parallelRows(int count, const Row& row) {
    const int workers = int(std::clamp(std::thread::hardware_concurrency(), 1u, 16u));
    std::vector<std::jthread> threads;
    for (int w = 0; w < workers; ++w)
        threads.emplace_back([&row, count, w, workers] {
            for (int j = w; j < count; j += workers) row(j);
        });
}
