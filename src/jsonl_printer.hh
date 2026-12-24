#pragma once

#include "ppl_rational.hh"

#include "boolean_monitor.hh"
#include "data_parametric_monitor.hh"
#include "parametric_monitor.hh"
#include "variable_names.hh"

#include <boost/json/serialize.hpp>
#include <boost/json/value.hpp>
#include <cstdlib>
#include <iomanip>
#include <iostream>
#include <limits>
#include <sstream>
#include <string>
#include <vector>

/*!
  @brief Conversion of the values in a result to JSON
 */
namespace jsonl {
  static inline std::string toJson(const std::string &value) {
    return boost::json::serialize(boost::json::value(boost::json::string_view(value)));
  }

  //! @brief The shortest decimal number that is read as the same value
  static inline std::string toDecimal(double value) {
    std::string result;
    for (int precision = std::numeric_limits<double>::digits10; precision <= std::numeric_limits<double>::max_digits10;
         ++precision) {
      std::ostringstream stream;
      stream << std::setprecision(precision) << value;
      result = stream.str();
      if (std::strtod(result.c_str(), nullptr) == value) {
        break;
      }
    }
    return result;
  }

  /*!
    @brief Exact representation of a rational number

    The result is a decimal number if possible, and a fraction, such as 1/3, otherwise.
   */
  static inline std::string toDecimal(const PPLRational &value) {
    using Parma_Polyhedra_Library::Coefficient;
    using Parma_Polyhedra_Library::IO_Operators::operator<<;
    Coefficient numerator = value.getNumerator();
    const Coefficient denominator = value.getDenominator();
    // Find the number of the digits after the decimal point
    Coefficient rest = denominator;
    std::size_t twos = 0, fives = 0;
    while (rest % 2 == 0) {
      rest /= 2;
      ++twos;
    }
    while (rest % 5 == 0) {
      rest /= 5;
      ++fives;
    }
    std::ostringstream stream;
    if (rest != 1) {
      stream << numerator << "/" << denominator;
      return stream.str();
    }
    const std::size_t width = std::max(twos, fives);
    for (std::size_t i = twos; i < width; ++i) {
      numerator *= 2;
    }
    for (std::size_t i = fives; i < width; ++i) {
      numerator *= 5;
    }
    const bool negative = numerator < 0;
    if (negative) {
      numerator = -numerator;
    }
    stream << numerator;
    std::string digits = stream.str();
    if (width > 0) {
      if (digits.size() <= width) {
        digits.insert(0, width + 1 - digits.size(), '0');
      }
      digits.insert(digits.size() - width, ".");
    }
    return negative ? "-" + digits : digits;
  }

  static inline std::string toJson(double value) {
    return toDecimal(value);
  }

  //! @brief A number if it is exact as a decimal number, and a string of a fraction otherwise
  static inline std::string toJson(const PPLRational &value) {
    const std::string result = toDecimal(value);
    return result.find('/') == std::string::npos ? result : toJson(result);
  }

  /*!
    @brief Make a constraint readable, for example, "x < 0.5" and "x - 2*y >= 3"
   */
  static inline std::string toString(const Parma_Polyhedra_Library::Constraint &constraint,
                                     const std::vector<std::string> &names) {
    using Parma_Polyhedra_Library::Coefficient;
    using Parma_Polyhedra_Library::Variable;
    // The constraint is of the form: a_0 * x_0 + ... + b (= | >= | >) 0
    std::vector<std::pair<std::size_t, Coefficient>> terms;
    for (std::size_t i = 0; i < constraint.space_dimension(); ++i) {
      if (constraint.coefficient(Variable(i)) != 0) {
        terms.emplace_back(i, constraint.coefficient(Variable(i)));
      }
    }
    Coefficient bound = -constraint.inhomogeneous_term();
    const char *comparison = constraint.is_equality() ? " = " : constraint.is_strict_inequality() ? " > " : " >= ";
    // Make the first coefficient positive
    if (!terms.empty() && terms.front().second < 0) {
      for (auto &term: terms) {
        term.second = -term.second;
      }
      bound = -bound;
      comparison = constraint.is_equality() ? " = " : constraint.is_strict_inequality() ? " < " : " <= ";
    }
    if (terms.size() == 1) {
      return names.at(terms.front().first) + comparison + toDecimal(PPLRational(bound, terms.front().second));
    }
    std::string result;
    for (std::size_t i = 0; i < terms.size(); ++i) {
      Coefficient coefficient = terms[i].second;
      if (i > 0) {
        result += coefficient < 0 ? " - " : " + ";
        if (coefficient < 0) {
          coefficient = -coefficient;
        }
      }
      if (coefficient != 1) {
        result += toDecimal(PPLRational(coefficient, 1)) + "*";
      }
      result += names.at(terms[i].first);
    }
    return result + comparison + toDecimal(PPLRational(bound, 1));
  }
} // namespace jsonl

/*!
  @brief Print the results in JSON Lines

  Each result is an object with the following fields.

  - "time": the timestamp of the last event of the match
  - "index": the index of the last event of the match
  - "values": the variables with a unique value
  - "constraints": the constraints on the other variables
 */
template <typename Result> class JsonlPrinter : public Observer<Result> {
public:
  JsonlPrinter(std::ostream &os, VariableNames names) : os(os), names(std::move(names)) {
  }
  virtual ~JsonlPrinter() = default;

  void notify(const Result &result) override {
    values.clear();
    constraints.clear();
    add(result);
    // We construct the line as a string because operator<< for std::string can be hidden by the one for containers.
    const std::string line = "{\"time\": " + jsonl::toJson(result.timestamp) +
                             ", \"index\": " + std::to_string(result.index) + ", \"values\": {" + join(values) +
                             "}, \"constraints\": [" + join(constraints) + "]}\n";
    os.write(line.data(), static_cast<std::streamsize>(line.size()));
  }

private:
  template <typename Number> void add(const BooleanMonitorResult<Number> &result) {
    for (std::size_t i = 0; i < names.strings.size(); ++i) {
      if (result.stringValuation.at(i)) {
        addValue(names.strings[i], *result.stringValuation[i]);
      }
    }
    for (std::size_t i = 0; i < names.numbers.size(); ++i) {
      if (result.numberValuation.at(i)) {
        addValue(names.numbers[i], *result.numberValuation[i]);
      }
    }
  }

  void add(const DataParametricMonitorResult &result) {
    addStrings(result.stringValuation);
    addPolyhedron(result.numberValuation, names.numbers);
  }

  void add(const ParametricMonitorResult &result) {
    addStrings(result.stringValuation);
    addPolyhedron(result.numberValuation, names.numbers);
    addPolyhedron(result.parametricTimingValuation, names.parameters);
  }

  void addStrings(const Symbolic::StringValuation &valuation) {
    for (std::size_t i = 0; i < names.strings.size(); ++i) {
      if (valuation.at(i).index() == 1) {
        addValue(names.strings[i], std::get<1>(valuation[i]));
      } else {
        for (const std::string &excluded: std::get<0>(valuation[i])) {
          constraints.push_back(jsonl::toJson(names.strings[i] + " != " + jsonl::toJson(excluded)));
        }
      }
    }
  }

  //! @param [in] polyhedron constraints whose first dimensions are the variables. The other dimensions are projected out.
  void addPolyhedron(Parma_Polyhedra_Library::NNC_Polyhedron polyhedron, const std::vector<std::string> &variables) {
    using namespace Parma_Polyhedra_Library;
    polyhedron.remove_higher_space_dimensions(variables.size());
    std::vector<bool> isUnique(variables.size());
    for (std::size_t i = 0; i < variables.size(); ++i) {
      Coefficient maxNumerator, maxDenominator, minNumerator, minDenominator;
      bool isMaximum, isMinimum;
      const Linear_Expression variable = Variable(i);
      if (polyhedron.maximize(variable, maxNumerator, maxDenominator, isMaximum) && isMaximum &&
          polyhedron.minimize(variable, minNumerator, minDenominator, isMinimum) && isMinimum &&
          maxNumerator * minDenominator == minNumerator * maxDenominator) {
        isUnique[i] = true;
        addValue(variables[i], PPLRational(maxNumerator, maxDenominator));
      }
    }
    for (const Constraint &constraint: polyhedron.minimized_constraints()) {
      for (std::size_t i = 0; i < constraint.space_dimension(); ++i) {
        // The constraints only on variables with a unique value are redundant
        if (!isUnique[i] && constraint.coefficient(Variable(i)) != 0) {
          constraints.push_back(jsonl::toJson(jsonl::toString(constraint, variables)));
          break;
        }
      }
    }
  }

  template <typename Value> void addValue(const std::string &name, const Value &value) {
    values.push_back(jsonl::toJson(name) + ": " + jsonl::toJson(value));
  }

  static std::string join(const std::vector<std::string> &items) {
    std::string result;
    for (std::size_t i = 0; i < items.size(); ++i) {
      result += (i > 0 ? ", " : "") + items[i];
    }
    return result;
  }

  std::ostream &os;
  const VariableNames names;
  std::vector<std::string> values;
  std::vector<std::string> constraints;
};

//! @brief Construct a printer of the results of the monitor
template <typename Result>
std::shared_ptr<JsonlPrinter<Result>> makeJsonlPrinter(const SingleSubject<Result> &, std::ostream &os,
                                                       VariableNames names) {
  return std::make_shared<JsonlPrinter<Result>>(os, std::move(names));
}
