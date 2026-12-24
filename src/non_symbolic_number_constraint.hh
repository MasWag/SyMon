#pragma once

#include <algorithm>
#include <array>
#include <cassert>
#include <memory>
#include <optional>
#include <variant>
#include <vector>

#include "common_types.hh"

namespace NonSymbolic {
  /*!
    @brief valuation of number variables
    @note We do nothing symbolic.
  */
  template <typename Number> using NumberValuation = std::vector<std::optional<Number>>;

  enum class NumberExpressionKind { ATOM, PLUS, MINUS, CONSTANT };
  
  /*!
    @note When we need an optimization, we can make it a vector of children not a tree.
   */
  template <typename Number>
  struct NumberExpression {
    NumberExpressionKind kind;

    NumberExpression(VariableID id = 0) : kind(NumberExpressionKind::ATOM), child(id) {
    }

    static NumberExpression<Number> constant(Number value) {
      NumberExpression<Number> expr;
      expr.kind = NumberExpressionKind::CONSTANT;
      expr.child = value;
      return expr;
    }

    NumberExpression(NumberExpressionKind kind, std::shared_ptr<NumberExpression> first, std::shared_ptr<NumberExpression> second)
        : kind(kind) {
      assert(kind != NumberExpressionKind::ATOM && kind != NumberExpressionKind::CONSTANT);
      child = std::array<std::shared_ptr<NumberExpression>, 2>();
      std::get<1>(child)[0] = std::move(first);
      std::get<1>(child)[1] = std::move(second);
    }

    std::variant<VariableID, std::array<std::shared_ptr<NumberExpression>, 2>, Number> child;

    //! @brief Return if the expression has no variables
    [[nodiscard]] bool isConstant() const {
      switch (kind) {
        case NumberExpressionKind::ATOM:
          return false;
        case NumberExpressionKind::CONSTANT:
          return true;
        default: {
          const auto &children = std::get<1>(child);
          return children[0]->isConstant() && children[1]->isConstant();
        }
      }
    }

    void eval(const NumberValuation<Number> &env, std::optional<Number> &result) const {
      switch (kind) {
        case NumberExpressionKind::ATOM:
          assert(child.index() == 0);
          result = env[std::get<VariableID>(child)];
          return;
        case NumberExpressionKind::CONSTANT:
          assert(child.index() == 2);
          result = std::get<Number>(child);
          return;
        case NumberExpressionKind::PLUS: {
          assert(child.index() == 1);
          std::array<std::optional<Number>, 2> childrenResults;
          for (int i = 0; i < 2; i++) {
            std::get<1>(child)[i]->eval(env, childrenResults[i]);
          }
          result = *childrenResults[0] + *childrenResults[1];
          return;
        }
        case NumberExpressionKind::MINUS: {
          assert(child.index() == 1);
          std::array<std::optional<Number>, 2> childrenResults;
          for (int i = 0; i < 2; i++) {
            std::get<1>(child)[i]->eval(env, childrenResults[i]);
          }
          result = *childrenResults[0] - *childrenResults[1];
          return;
        }
      }
    }
  };

  enum class NumberComparatorKind { GT, GE, EQ, NE, LE, LT };
  template <typename Number> struct NumberConstraint {
    NumberComparatorKind kind;
    std::array<NumberExpression<Number>, 2> children;

    bool eval(const NumberValuation<Number> &env) const {
      std::array<std::optional<Number>, 2> evaluated;
      for (int i = 0; i < 2; i++) {
        children[i].eval(env, evaluated[i]);
      }
      switch (kind) {
        case NumberComparatorKind::GT:
          return *evaluated[0] > *evaluated[1];
        case NumberComparatorKind::GE:
          return *evaluated[0] >= *evaluated[1];
        case NumberComparatorKind::EQ:
          return *evaluated[0] == *evaluated[1];
        case NumberComparatorKind::NE:
          return *evaluated[0] != *evaluated[1];
        case NumberComparatorKind::LE:
          return *evaluated[0] <= *evaluated[1];
        case NumberComparatorKind::LT:
          return *evaluated[0] < *evaluated[1];
      }
      return false;
    }
  };

  //! @todo Write other operators e.g.,
  template <typename Number> class NCMakerVar {
  public:
    NCMakerVar(VariableID id) : id(id) {
    }

    NonSymbolic::NumberConstraint<Number> operator==(Number num) {
      NumberExpression<Number> left{id};
      NumberExpression<Number> right = NumberExpression<Number>::constant(num);
      return {NonSymbolic::NumberComparatorKind::EQ, left, right};
    }

    NonSymbolic::NumberConstraint<Number> operator==(NCMakerVar maker) {
      auto first = NumberExpression<Number>(id);
      auto second = NumberExpression<Number>(maker.id);
      return {NonSymbolic::NumberComparatorKind::EQ, first, second};
    }

    NonSymbolic::NumberConstraint<Number> operator!=(Number num) {
      NumberExpression<Number> left{id};
      NumberExpression<Number> right = NumberExpression<Number>::constant(num);
      return {NonSymbolic::NumberComparatorKind::NE, left, right};
    }

    NonSymbolic::NumberConstraint<Number> operator!=(NCMakerVar maker) {
      auto first = NumberExpression<Number>(id);
      auto second = NumberExpression<Number>(maker.id);
      return {NonSymbolic::NumberComparatorKind::NE, first, second};
    }

    NonSymbolic::NumberConstraint<Number> operator>(Number num) {
      NumberExpression<Number> expr{id};
      return {NonSymbolic::NumberComparatorKind::GT, expr, num};
    }

    NonSymbolic::NumberConstraint<Number> operator>(NCMakerVar maker) {
      auto first = NumberExpression<Number>(id);
      auto second = NumberExpression<Number>(maker.id);
      return {NonSymbolic::NumberComparatorKind::GT, first, second};
    }

  private:
    const VariableID id;
  };
} // namespace NonSymbolic
