/*
 * @author Masaki Waga
 * @date 2019/01/26
 */

#ifndef DATAMONITOR_PARAMETRIC_TIMING_CONSTRAINT_HH
#define DATAMONITOR_PARAMETRIC_TIMING_CONSTRAINT_HH

#ifndef mem_fun_ref
#define mem_fun_ref mem_fn
#endif

#include <functional>
#include <ppl.hh>

using ParametricTimingValuation = Parma_Polyhedra_Library::NNC_Polyhedron;
using ParametricTimingConstraint = Parma_Polyhedra_Library::NNC_Polyhedron;

static bool eval(ParametricTimingValuation &cval, const ParametricTimingConstraint &guard) {
  cval.intersection_assign(guard);
  return !cval.is_empty();
}

/**
 * @brief Shift the clock variable id of the guard by a given width.
 *
 * The dimensions of the guard are the timing parameters followed by the clock variables. The timing parameters are not
 * shifted.
 *
 * @param guard the guard to shift
 * @param width the width to shift the clock variable id
 * @param parameterSize the number of the timing parameters
 * @return a new ParametricTimingConstraint with the clock variable shifted
 */
static ParametricTimingConstraint shift(const ParametricTimingConstraint &guard, const std::size_t width,
                                        const std::size_t parameterSize = 0) {
  const std::size_t dimension = guard.space_dimension();
  assert(parameterSize <= dimension);
  auto result = guard;
  result.add_space_dimensions_and_embed(width);
  // Move the new dimensions to the position after the timing parameters
  Parma_Polyhedra_Library::Partial_Function permutation;
  for (std::size_t i = 0; i < parameterSize; ++i) {
    permutation.insert(i, i);
  }
  for (std::size_t i = parameterSize; i < dimension; ++i) {
    permutation.insert(i, i + width);
  }
  for (std::size_t i = 0; i < width; ++i) {
    permutation.insert(dimension + i, parameterSize + i);
  }
  result.map_space_dimensions(permutation);
  return result;
}

/*!
 * @brief Compute the intersection of two ParametricTimingConstraints.
 *
 * @param left the first ParametricTimingConstraint
 * @param right the second ParametricTimingConstraint
 * @return a new ParametricTimingConstraint that is the intersection of the two
 */
static ParametricTimingConstraint operator&&(const ParametricTimingConstraint &left,
                                             const ParametricTimingConstraint &right) {
  auto result = left;
  if (result.space_dimension() < right.space_dimension()) {
    result.add_space_dimensions_and_embed(right.space_dimension() - result.space_dimension());
  } else if (result.space_dimension() > right.space_dimension()) {
    auto shiftedRight = right;
    shiftedRight.add_space_dimensions_and_embed(result.space_dimension() - right.space_dimension());
    result.concatenate_assign(shiftedRight);
    return result;
  }
  result.intersection_assign(right);
  return result;
}

/*!
 * @brief Modify the guard to the given size.
 *
 * @param guard the vector of TimingConstraint to adjust.
 * @param size the size to adjust the guard to
 * @return a new vector of TimingConstraint with the clock variables adjusted
 */
static ParametricTimingConstraint adjustDimension(const ParametricTimingConstraint &guard, const std::size_t size) {
  auto result = guard;
  if (result.space_dimension() < size) {
    result.add_space_dimensions_and_embed(size - result.space_dimension());
  } else if (result.space_dimension() > size) {
    result.remove_higher_space_dimensions(result.space_dimension() - size);
  }
  assert(result.space_dimension() == size);
  return result;
}

#endif // DATAMONITOR_PARAMETRIC_TIMING_CONSTRAINT_HH
