#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

inline std::vector<double> repair_window_values(const double* values, const std::uint8_t* mask, std::size_t count) {
    std::vector<double> original(values, values + count);
    std::vector<double> repaired = original;

    for (std::size_t i = 0; i < count; ++i) {
        if (mask[i] == 0) continue;

        std::size_t left = i;
        while (left > 0) {
            --left;
            if (mask[left] == 0) break;
        }
        const bool has_left = (i > 0 && mask[left] == 0);

        std::size_t right = i + 1;
        while (right < count && mask[right] != 0) ++right;
        const bool has_right = right < count;

        if (has_left && has_right) repaired[i] = (original[left] + original[right]) / 2.0;
        else if (has_left) repaired[i] = original[left];
        else if (has_right) repaired[i] = original[right];
        else repaired[i] = 0.0;
    }
    return repaired;
}
