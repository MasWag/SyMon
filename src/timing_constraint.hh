#pragma once

#include <algorithm>
#include <cstdint>
#include <optional>
#include <stdexcept>
#include <vector>

#include "common_types.hh"

//! @brief The return values of comparison of two values. Similar to strcmp.
enum class Order { LT, EQ, GT };

inline bool toBool(Order odr) {
  return odr == Order::EQ;
}

//! @brief A constraint in a guard of transitions
struct TimingConstraint {
  enum class Order { lt, le, ge, gt, eq };
  using Timestamp = double;

  ClockVariables x;
  Order odr;
  Timestamp c;

  [[nodiscard]] bool satisfy(Timestamp d) const {
    switch (odr) {
      case Order::lt:
        return d < c;
      case Order::le:
        return d <= c;
      case Order::gt:
        return d > c;
      case Order::ge:
        return d >= c;
      case Order::eq:
        return d == c;
    }
    return false;
  }

  using Interpretation = std::vector<double>;

  ::Order operator()(Interpretation val) const {
    if (satisfy(val.at(x))) {
      return ::Order::EQ;
    } else if (odr == Order::lt || odr == Order::le) {
      return ::Order::GT;
    } else {
      return ::Order::LT;
    }
  }

  /*!
   * @brief Shift the id of the clock variable by a given width.
   *
   * @param width the width to shift the clock variable id
   * @return a new TimingConstraint with the clock variable shifted
   */
  [[nodiscard]] TimingConstraint shift(ClockVariables width) const {
    return TimingConstraint{x + width, odr, c};
  }

  [[nodiscard]] bool operator==(const TimingConstraint &other) const {
    return x == other.x && odr == other.odr && c == other.c;
  }
};

// An interface to write an inequality constrait easily
class ConstraintMaker {
  using Timestamp = TimingConstraint::Timestamp;
  ClockVariables x;

public:
  explicit ConstraintMaker(ClockVariables x) : x(x) {
  }

  TimingConstraint operator<(Timestamp c) {
    return TimingConstraint{x, TimingConstraint::Order::lt, c};
  }

  TimingConstraint operator<=(Timestamp c) {
    return TimingConstraint{x, TimingConstraint::Order::le, c};
  }

  TimingConstraint operator>(Timestamp c) {
    return TimingConstraint{x, TimingConstraint::Order::gt, c};
  }

  TimingConstraint operator>=(Timestamp c) {
    return TimingConstraint{x, TimingConstraint::Order::ge, c};
  }

  TimingConstraint operator==(Timestamp c) {
    return TimingConstraint{x, TimingConstraint::Order::eq, c};
  }
};

/*!
  @brief remove any inequality x > c or x >= c
 */
// static void widen(std::vector<TimingConstraint> &guard) {
//     guard.erase(std::remove_if(guard.begin(), guard.end(), [](TimingConstraint g) {
//         return g.odr == TimingConstraint::Order::ge || g.odr == TimingConstraint::Order::gt;
//     }), guard.end());
// }

using TimingValuation = std::vector<TimingConstraint::Timestamp>;

static bool eval(const TimingValuation &clockValuation, const std::vector<TimingConstraint> &guard) {
  return std::all_of(guard.begin(), guard.end(),
                     [&clockValuation](const TimingConstraint &g) { return g.satisfy(clockValuation.at(g.x)); });
}

/*!
  @brief Return if the guard has an equality constraint
 */
static bool hasEquality(const std::vector<TimingConstraint> &guard) {
  return std::any_of(guard.begin(), guard.end(),
                     [](const TimingConstraint &g) { return g.odr == TimingConstraint::Order::eq; });
}

/*!
  @brief Return if the guard has a lower bound of a clock variable

  @note Equality constraints are not considered as lower bounds.
 */
static bool hasLowerBound(const std::vector<TimingConstraint> &guard) {
  return std::any_of(guard.begin(), guard.end(), [](const TimingConstraint &g) {
    return g.odr == TimingConstraint::Order::gt || g.odr == TimingConstraint::Order::ge;
  });
}

/*!
  @brief Calculate the difference needed to satisfy all equality timing constraints in the guard.

  Compute the time increment that satisfies all equality guards x == c under the given clock valuation.
  Returns 0.0 if the guard has no equality constraints, and
  std::nullopt if equalities imply different increments or a negative increment.

  @note The inequality constraints are not considered. They must be checked after the time increment.
*/
static std::optional<double> diff(const TimingValuation &clockValuation, const std::vector<TimingConstraint> &guard) {
  std::optional<double> result = std::nullopt;
  for (const auto &g: guard) {
    if (g.odr != TimingConstraint::Order::eq) {
      continue;
    }
    const auto timeDiff = g.c - clockValuation.at(g.x);

    if (!result) {
      result = timeDiff;
    } else if (*result != timeDiff) {
      return std::nullopt;
    }
  }
  if (!result) {
    result = 0.0;
  }
  // We cannot go back to the past
  if (*result < 0) {
    return std::nullopt;
  }
  return result;
}

/*!
 * @brief Shift the clock variables in the guard by a given width.
 *
 * @param guard the vector of TimingConstraint to shift
 * @param width the width to shift the clock variable id
 * @return a new vector of TimingConstraint with the clock variables shifted
 */
static std::vector<TimingConstraint> shift(const std::vector<TimingConstraint> &guard, const ClockVariables width) {
  std::vector<TimingConstraint> shiftedGuard;
  shiftedGuard.reserve(guard.size());
  for (const auto &g: guard) {
    shiftedGuard.push_back(g.shift(width));
  }

  return shiftedGuard;
}

/*!
 * @brief Combine two vectors of TimingConstraint using logical AND.
 *
 * @param left the first vector of TimingConstraint
 * @param right the second vector of TimingConstraint
 * @return a new vector containing all TimingConstraints from both vectors
 */
static std::vector<TimingConstraint> operator&&(const std::vector<TimingConstraint> &left,
                                                const std::vector<TimingConstraint> &right) {
  std::vector<TimingConstraint> result = left;
  result.reserve(left.size() + right.size());
  std::copy_if(right.begin(), right.end(), std::back_inserter(result),
               [&left](const auto &guard) { return std::find(left.begin(), left.end(), guard) == left.end(); });
  return result;
}

/*!
 * @brief Modify the guard to the given size.
 *
 * @param guard the vector of TimingConstraint to adjust.
 * @param size the size to adjust the guard to
 * @return a new vector of TimingConstraint with the clock variables adjusted
 */
static std::vector<TimingConstraint> adjustDimension(const std::vector<TimingConstraint> &guard,
                                                     const ClockVariables size) {
  return guard;
}
