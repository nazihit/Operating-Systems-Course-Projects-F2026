#include "algorithms.hpp"

#include <cassert>
#include <cmath>
#include <cstdint>
#include <vector>

static void expect(const std::vector<double>& actual,
                   const std::vector<double>& expected) {
    assert(actual.size() == expected.size());
    for (std::size_t i = 0; i < actual.size(); ++i)
        assert(std::fabs(actual[i] - expected[i]) < 1e-12);
}

int main() {
    {
        const double values[] = {0.10, 0.90, 0.80, 0.40};
        const std::uint8_t mask[] = {0, 1, 1, 0};
        expect(repair_window_values(values, mask, 4), {0.10, 0.25, 0.25, 0.40});
    }
    {
        const double values[] = {0.2, 0.7, 0.4};
        const std::uint8_t mask[] = {1, 1, 1};
        expect(repair_window_values(values, mask, 3), {0.0, 0.0, 0.0});
    }
    {
        const double values[] = {0.2, 0.7, 0.4};
        const std::uint8_t mask[] = {0, 1, 1};
        expect(repair_window_values(values, mask, 3), {0.2, 0.2, 0.2});
    }
    {
        const double values[] = {0.2, 0.7, 0.4};
        const std::uint8_t mask[] = {1, 1, 0};
        expect(repair_window_values(values, mask, 3), {0.4, 0.4, 0.4});
    }
    {
        const double left_window[] = {0.3, 0.9};
        const std::uint8_t left_mask[] = {0, 1};
        const double right_window[] = {0.1, 0.8};
        const std::uint8_t right_mask[] = {1, 0};
        expect(repair_window_values(left_window, left_mask, 2), {0.3, 0.3});
        expect(repair_window_values(right_window, right_mask, 2), {0.8, 0.8});
    }
    return 0;
}
