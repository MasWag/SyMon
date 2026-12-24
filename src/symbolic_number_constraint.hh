#pragma once

#ifndef mem_fun_ref
#define mem_fun_ref mem_fn
#endif

#include <functional>
#include <ppl.hh>
#include <utility>

#include "ppl_rational.hh"

namespace Symbolic {
  /*!
     @brief valuation of number variables
   */
  using NumberValuation = Parma_Polyhedra_Library::NNC_Polyhedron;
  /*!
     @brief Linear expression with rational constants

     The value is linear / denominator because the coefficients in PPL are integers. The denominator is always positive.
   */
  struct NumberExpression {
    Parma_Polyhedra_Library::Linear_Expression linear;
    Parma_Polyhedra_Library::Coefficient denominator = 1;

    NumberExpression() = default;
    NumberExpression(Parma_Polyhedra_Library::Linear_Expression linear) : linear(std::move(linear)) {
    }
    NumberExpression(Parma_Polyhedra_Library::Variable variable) : linear(variable) {
    }
    NumberExpression(const PPLRational &constant)
        : linear(constant.getNumerator()), denominator(constant.getDenominator()) {
    }

    NumberExpression &operator+=(const NumberExpression &other) {
      linear = linear * other.denominator + other.linear * denominator;
      denominator *= other.denominator;
      return *this;
    }

    NumberExpression &operator-=(const NumberExpression &other) {
      linear = linear * other.denominator - other.linear * denominator;
      denominator *= other.denominator;
      return *this;
    }

    [[nodiscard]] bool is_equal_to(const NumberExpression &other) const {
      return (linear * other.denominator).is_equal_to(other.linear * denominator);
    }
  };
  using NumberConstraint = Parma_Polyhedra_Library::Constraint;
  using Parma_Polyhedra_Library::IO_Operators::operator<<;
} // namespace Symbolic
