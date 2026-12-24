#pragma once

#include <algorithm>
#include <functional>
#include <iomanip>
#include <iostream>

// Workaround: PPL uses std::mem_fun_ref, which is removed in C++17
#ifndef mem_fun_ref
#define mem_fun_ref mem_fn
#endif
#include <ppl.hh>

/*!
 * @brief Rational coefficient representation for PPL.
 */
class PPLRational {
private:
  Parma_Polyhedra_Library::Coefficient numerator;
  Parma_Polyhedra_Library::Coefficient denominator;

  /*!
   * @brief Compute the greatest common divisor (GCD) of two coefficients with
   * the Euclidean algorithm.
   */
  static Parma_Polyhedra_Library::Coefficient gcd(Parma_Polyhedra_Library::Coefficient a,
                                                  Parma_Polyhedra_Library::Coefficient b) {
    while (b != 0) {
      Parma_Polyhedra_Library::Coefficient temp = b;
      b = a % b;
      a = temp;
    }

    return a < 0 ? -a : a;
  }

public:
  /*!
   * @brief Compute the power exactly. Unlike std::pow, it does not go through floating-point numbers.
   */
  static Parma_Polyhedra_Library::Coefficient power(int base, std::size_t exponent) {
    Parma_Polyhedra_Library::Coefficient result = 1;
    for (std::size_t i = 0; i < exponent; ++i) {
      result *= base;
    }
    return result;
  }

protected:
  /*
   * @brief Reduce the rational number to its simplest form.
   */
  void reduce() {
    if (denominator < 0) {
      numerator = -numerator;
      denominator = -denominator;
    }

    const Parma_Polyhedra_Library::Coefficient gcd = this->gcd(numerator, denominator);

    if (gcd != 0 && gcd != 1) {
      numerator /= gcd;
      denominator /= gcd;
    }
  }

public:
  PPLRational() : numerator(0), denominator(1) {
  }

  PPLRational(int c) : numerator(c), denominator(1) {
  }

  //! @brief Rational numbers must be parsed as they are, rather than through floating-point numbers
  PPLRational(double) = delete;

  PPLRational(Parma_Polyhedra_Library::Coefficient numerator, Parma_Polyhedra_Library::Coefficient denominator)
      : numerator(numerator), denominator(denominator) {
    if (denominator == 0) {
      throw std::invalid_argument("Denominator cannot be zero.");
    }
    reduce();
  }

  Parma_Polyhedra_Library::Coefficient getNumerator() const {
    return numerator;
  }

  Parma_Polyhedra_Library::Coefficient getDenominator() const {
    return denominator;
  }

  /*
   * @brief Unary negation.
   */
  PPLRational operator-() const {
    return PPLRational(-numerator, denominator);
  }

  /*
   * @brief Subtraction between two rationals.
   */
  PPLRational operator-(const PPLRational &other) const {
    const Parma_Polyhedra_Library::Coefficient num = numerator * other.denominator - other.numerator * denominator;
    const Parma_Polyhedra_Library::Coefficient den = denominator * other.denominator;
    return PPLRational(num, den);
  }
};

static inline std::ostream &operator<<(std::ostream &os, const PPLRational &r) {
  if (r.getDenominator() == 1) {
    os << r.getNumerator();
  } else if (r.getDenominator() == -1) {
    os << -1 * r.getNumerator();
  } else {
    // Check if r can be represented as a decimal number
    Parma_Polyhedra_Library::Coefficient p = r.getNumerator();
    Parma_Polyhedra_Library::Coefficient q = r.getDenominator();
    int count2 = 0, count5 = 0;
    // remove all 2s
    while ((q % 2) == 0) {
      count2++;
      q /= 2;
    }
    // remove all 5s
    while ((q % 5) == 0) {
      q /= 5;
      count5++;
    }
    if (q == 1 || q == -1) {
      p *= q;
      // r can be represented as a decimal number
      const std::size_t width = std::max(count2, count5);
      const Parma_Polyhedra_Library::Coefficient offset = PPLRational::power(10, width);
      if (count2 > count5) {
        p *= PPLRational::power(5, count2 - count5);
      } else if (count5 > count2) {
        p *= PPLRational::power(2, count5 - count2);
      }
      // We explicitly handle the negative sign because 0 in integer does not have sign.
      if (p < 0) {
        os << '-';
        p *= -1;
      }
      os << p / offset;
      os << ".";
      const auto frac = p % offset;
      const auto absFrac = abs(frac);
      os << std::setw(width) << std::setfill('0') << absFrac;
    } else {
      // r cannot be represented as a decimal number
      os << r.getNumerator() << "/" << r.getDenominator();
    }
  }

  return os;
}

/*!
 * @brief Read a rational number from its decimal representation (e.g., "-1.05" or ".2").
 */
static inline std::istream &operator>>(std::istream &is, PPLRational &r) {
  Parma_Polyhedra_Library::Coefficient numerator, denominator;
  bool isNegative = false;
  bool lessThanOne = false;
  numerator = 0;
  denominator = 1;
  char ch;
  // Skip leading whitespace
  is >> std::ws;
  if (is.eof()) {
    is.setstate(std::ios::failbit);
    return is;
  }
  if (is.peek() == '-') {
    isNegative = true;
    is >> ch; // consume the '-'
  } else if (is.peek() == '+') {
    is >> ch; // consume the '+'
  }
  auto c = is.peek();
  bool hasDigit = false;
  while (c == '.' || isdigit(c)) {
    is >> ch;
    if (ch == '.') {
      if (lessThanOne) {
        // Second decimal point encountered, invalid input
        is.setstate(std::ios::failbit);
        return is;
      } else {
        lessThanOne = true;
      }
    } else if (isdigit(ch)) {
      hasDigit = true;
      numerator = numerator * 10 + (ch - '0');
      if (lessThanOne) {
        denominator *= 10;
      }
    } else {
      throw std::runtime_error("Unexpected character encountered while parsing rational number.");
    }
    c = is.peek();
  }
  
  if (!hasDigit) {
    is.setstate(std::ios::failbit);
    return is;
  }
  r = PPLRational(isNegative ? -numerator : numerator, denominator);
  return is;
}

static inline bool operator==(const PPLRational &lhs, const PPLRational &rhs) {
  return lhs.getNumerator() * rhs.getDenominator() == rhs.getNumerator() * lhs.getDenominator();
}

static inline bool operator==(const PPLRational &lhs, const int &rhs) {
  return lhs.getNumerator() == lhs.getDenominator() * rhs;
}

static inline bool operator==(const int &lhs, const PPLRational &rhs) {
  return rhs == lhs;
}

static inline bool operator<(const PPLRational &lhs, const PPLRational &rhs) {
  // The denominators are positive because PPLRational is always reduced.
  return lhs.getNumerator() * rhs.getDenominator() < rhs.getNumerator() * lhs.getDenominator();
}
