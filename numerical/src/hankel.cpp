#include "echorestore/numerical/hankel.hpp"

#include <Eigen/SVD>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>
#include <stdexcept>

namespace echorestore::numerical {
namespace {

Eigen::MatrixXd make_hankel(std::span<const double> current, Eigen::Index rows,
                            Eigen::Index columns) {
  Eigen::MatrixXd hankel(rows, columns);
  for (Eigen::Index column = 0; column < columns; ++column)
    for (Eigen::Index row = 0; row < rows; ++row)
      hankel(row, column) = current[static_cast<std::size_t>(row + column)];
  return hankel;
}

Eigen::MatrixXd project_rank(const Eigen::MatrixXd &hankel, Eigen::Index rank) {
  constexpr auto thin_vectors = Eigen::ComputeThinU | Eigen::ComputeThinV;
  // Eigen 5 moved the singular-vector options to the template parameters.
#if EIGEN_MAJOR_VERSION >= 5
  const Eigen::JacobiSVD<Eigen::MatrixXd, thin_vectors> svd(hankel);
#else
  const Eigen::JacobiSVD<Eigen::MatrixXd> svd(hankel, thin_vectors);
#endif
  if (svd.info() != Eigen::Success)
    throw std::runtime_error("Hankel SVD failed to converge");

  const auto &singular_values = svd.singularValues();
  const auto &u = svd.matrixU();
  const auto &v = svd.matrixV();
  if (!singular_values.allFinite() || !u.allFinite() || !v.allFinite())
    throw std::runtime_error("Hankel SVD produced nonfinite values");

  Eigen::MatrixXd projected = u.leftCols(rank) *
                              singular_values.head(rank).asDiagonal() *
                              v.leftCols(rank).transpose();
  if (!projected.allFinite())
    throw std::runtime_error(
        "Hankel rank projection produced nonfinite values");
  return projected;
}

std::vector<double> average_antidiagonals(const Eigen::MatrixXd &projected) {
  const auto rows = projected.rows();
  const auto columns = projected.cols();
  const auto size = rows + (columns - 1);
  std::vector<double> result(static_cast<std::size_t>(size));

  for (Eigen::Index index = 0; index < size; ++index) {
    const auto first_row = std::max<Eigen::Index>(0, index - (columns - 1));
    const auto last_row = std::min(index, rows - 1);
    long double sum = 0;
    for (auto row = first_row; row <= last_row; ++row)
      sum += projected(row, index - row);

    const auto mean = static_cast<double>(sum / (last_row - first_row + 1));
    if (!std::isfinite(mean))
      throw std::runtime_error(
          "Hankel diagonal averaging produced a nonfinite sample");
    result[static_cast<std::size_t>(index)] = mean;
  }
  return result;
}

} // namespace

std::vector<double> hankel_rank_step(std::span<const double> current,
                                     std::size_t rows, std::size_t rank) {
  if (current.empty())
    throw std::invalid_argument("Hankel step requires a nonempty signal");
  if (rows == 0 || rows > current.size())
    throw std::invalid_argument(
        "Hankel row count must be between 1 and signal length");

  const auto columns = current.size() - rows + 1;
  if (rank == 0 || rank >= std::min(rows, columns))
    throw std::invalid_argument(
        "Hankel rank must be positive and less than both dimensions");

  // Thin SVD matrices and the rank projection fit within L*Q elements each.
  // The product also bounds L, Q and L+Q-1, so later indexing fits
  // Eigen::Index.
  constexpr auto max_elements = std::min<std::uintmax_t>(
      {std::numeric_limits<Eigen::Index>::max(),
       std::numeric_limits<std::size_t>::max() / sizeof(double),
       std::numeric_limits<std::ptrdiff_t>::max() / sizeof(double)});
  if (rows > max_elements / columns)
    throw std::invalid_argument(
        "Hankel dimensions overflow matrix storage or indexing");

  if (!std::all_of(current.begin(), current.end(),
                   [](double value) { return std::isfinite(value); }))
    throw std::invalid_argument("Hankel samples must be finite");

  const auto hankel = make_hankel(current, static_cast<Eigen::Index>(rows),
                                  static_cast<Eigen::Index>(columns));
  return average_antidiagonals(
      project_rank(hankel, static_cast<Eigen::Index>(rank)));
}

} // namespace echorestore::numerical
