#pragma once

#include <algorithm>
#include <array>
#include <optional>
#include <stdexcept>
#include <string>
#include <variant>
#include <vector>

#include "common_types.hh"

template <typename T> void insert_sorted(std::vector<T> &vec, const T &value) {
  auto it = std::lower_bound(vec.begin(), vec.end(), value);
  if (it == vec.end()) {
    vec.push_back(value);
  } else if (*it != value) {
    vec.insert(it, value);
  }
}

namespace Symbolic {
  using StringValuation = std::vector<std::variant<std::vector<std::string>, std::string>>;

  struct StringAtom {
    std::variant<VariableID, std::string> value;

    void eval(const StringValuation &env, std::variant<std::vector<std::string>, std::string> &result) const {
      if (value.index() == 1) {
        result = std::get<std::string>(value);
      } else {
        result = env.at(std::get<std::size_t>(value));
      }
    }
  };

  /*!
    @brief Constraint on strings

    @note The value of at least one of the children must be concrete. See also evalStringConstraints.
  */
  struct StringConstraint {
    std::array<StringAtom, 2> children;
    enum class kind_t { EQ, NE } kind;

    //! @brief Return if the constraint can be evaluated, i.e., at least one of the children has a concrete value
    [[nodiscard]] bool hasConcreteChild(const StringValuation &env) const {
      return std::any_of(children.begin(), children.end(), [&env](const StringAtom &child) {
        return std::holds_alternative<std::string>(child.value) ||
               std::holds_alternative<std::string>(env.at(std::get<VariableID>(child.value)));
      });
    }

    bool eval(StringValuation &env) const {
      std::array<std::variant<std::vector<std::string>, std::string>, 2> evaluated;
      for (int i = 0; i < 2; i++) {
        children[i].eval(env, evaluated[i]);
      }
      switch (kind) {
        case kind_t::EQ: {
          if (evaluated[0].index() == 0 && evaluated[1].index() == 0) {
            throw std::runtime_error("At least one of the strings in a constraint must have a concrete value");
          } else if (evaluated[0].index() == 0 && evaluated[1].index() == 1) {
            const VariableID assignedID = std::get<VariableID>(children[0].value);
            const std::string &assignedString = std::get<std::string>(evaluated[1]);
            return assignIfPossible(env, assignedID, assignedString);
          } else if (evaluated[0].index() == 1 && evaluated[1].index() == 0) {
            const VariableID assignedID = std::get<VariableID>(children[1].value);
            const std::string &assignedString = std::get<std::string>(evaluated[0]);
            return assignIfPossible(env, assignedID, assignedString);
          } else {
            return std::get<std::string>(evaluated[0]) == std::get<std::string>(evaluated[1]);
          }
          break;
        }
        case kind_t::NE: {
          if (evaluated[0].index() == 0 && evaluated[1].index() == 0) {
            throw std::runtime_error("At least one of the strings in a constraint must have a concrete value");
          } else if (evaluated[0].index() == 0 && evaluated[1].index() == 1) {
            const std::string &disabledString = std::get<std::string>(evaluated[1]);
            insert_sorted(std::get<0>(env[std::get<VariableID>(children[0].value)]), disabledString);
            return true;
          } else if (evaluated[0].index() == 1 && evaluated[1].index() == 0) {
            const std::string &disabledString = std::get<std::string>(evaluated[0]);
            insert_sorted(std::get<0>(env[std::get<VariableID>(children[1].value)]), disabledString);
            return true;
          } else {
            return std::get<std::string>(evaluated[0]) != std::get<std::string>(evaluated[1]);
          }
        }
      }
      return false;
    }

  private:
    bool assignIfPossible(StringValuation &env, const VariableID assignedID, const std::string &assignedString) const {
      std::vector<std::string> &disabledStrings = std::get<0>(env[assignedID]);
      if (!std::binary_search(disabledStrings.begin(), disabledStrings.end(), assignedString)) {
        // assignedString is not disabled
        env[assignedID] = assignedString;
        return true;
      } else {
        // assignedString is not disabled
        return false;
      }
    }
  };

  /*!
    @brief Evaluate the conjunction of the constraints independently of their order

    A constraint between two unknown strings is postponed until another constraint gives a value to one of them.

    @return If the constraints are satisfied. It is std::nullopt if the constraints with a concrete value are satisfied
            but there are remaining constraints between unknown strings, which env cannot represent.
  */
  static inline std::optional<bool> evalStringConstraints(const std::vector<StringConstraint> &constraints,
                                                          StringValuation &env) {
    std::vector<const StringConstraint *> postponed;
    for (const StringConstraint &constraint: constraints) {
      if (!constraint.hasConcreteChild(env)) {
        postponed.push_back(&constraint);
      } else if (!constraint.eval(env)) {
        return false;
      }
    }
    while (!postponed.empty()) {
      const auto it = std::find_if(postponed.begin(), postponed.end(), [&env](const StringConstraint *constraint) {
        return constraint->hasConcreteChild(env);
      });
      if (it == postponed.end()) {
        return std::nullopt;
      }
      if (!(*it)->eval(env)) {
        return false;
      }
      postponed.erase(it);
    }
    return true;
  }

  class SCMaker {
  public:
    explicit SCMaker(VariableID id) : first({id}) {
    }

    StringConstraint operator==(const std::string &str) {
      const StringAtom second{str};
      return {{first, second}, StringConstraint::kind_t::EQ};
    }

    StringConstraint operator==(const VariableID id) {
      const StringAtom second{id};
      return {{first, second}, StringConstraint::kind_t::EQ};
    }

    StringConstraint operator!=(const std::string &str) {
      const StringAtom second{str};
      return {{first, second}, StringConstraint::kind_t::NE};
    }

    StringConstraint operator!=(const VariableID id) {
      const StringAtom second{id};
      return {{first, second}, StringConstraint::kind_t::NE};
    }

  private:
    const StringAtom first;
  };
} // namespace Symbolic
