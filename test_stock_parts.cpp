#include "stock_parts.h"
#include <cassert>
#include <limits>

using namespace lapboard;

int main() {
    constexpr auto missing = (std::numeric_limits<std::uint32_t>::max)();
    PartSnapshot stock{1490, {
        1490000, 1490000, 1490000, missing, 1490000, 1490000, 1490000,
        1490000, 1490000, 1490000, 1490000, 1490000, 950000, 950000,
        950000, 950000, 950000, 950000, 950000, 950000, 950000, missing,
        missing, 950000, 950000, missing, missing, missing, missing, 950000,
        897000, 897000, 897000, 897000, 1490000, 1490000, 1490000,
        1490000, 1490000, 1490000, 1490000, 1490000, missing
    }};
    auto fitted = stock;
    assert(CompareParts(&fitted, &stock) == PartComparison::Matches);

    fitted.ids[4] = 1490003;
    assert(CompareParts(&fitted, &stock) == PartComparison::Differs);
    fitted = stock;
    fitted.ids[34] = 1490001;
    assert(CompareParts(&fitted, &stock) == PartComparison::Differs);
    fitted = stock;
    fitted.ids[21] = 950001;
    assert(CompareParts(&fitted, &stock) == PartComparison::Differs);

    assert(CompareParts(nullptr, &stock) == PartComparison::Unavailable);
    assert(CompareParts(&stock, nullptr) == PartComparison::Unavailable);
    fitted = stock;
    fitted.carId = 2010;
    assert(CompareParts(&fitted, &stock) == PartComparison::Unavailable);
    fitted.carId = 0;
    assert(CompareParts(&fitted, &stock) == PartComparison::Unavailable);
    fitted = stock;
    fitted.ids.fill(0);
    assert(CompareParts(&fitted, &stock) == PartComparison::Unavailable);
    fitted.ids.fill(missing);
    assert(CompareParts(&stock, &fitted) == PartComparison::Unavailable);
}
