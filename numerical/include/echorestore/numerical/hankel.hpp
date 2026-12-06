#ifndef NUMERICAL_INCLUDE_ECHORESTORE_NUMERICAL_HANKEL_HPP
#define NUMERICAL_INCLUDE_ECHORESTORE_NUMERICAL_HANKEL_HPP

#include <cstddef>
#include <span>
#include <vector>

namespace echorestore::numerical {

[[nodiscard]] std::vector<double>
hankel_rank_step(std::span<const double> current, std::size_t rows,
                 std::size_t rank);

} // namespace echorestore::numerical

#endif // NUMERICAL_INCLUDE_ECHORESTORE_NUMERICAL_HANKEL_HPP
