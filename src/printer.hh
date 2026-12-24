#pragma once

#include <iomanip>
#include <iostream>
#include <string>

#include "boolean_monitor.hh"

/*!
  @brief Escape the control characters so that each match is in one line

  Strings can have control characters if the timed word is given in JSON Lines.
 */
static inline std::string escapeControlCharacters(const std::string &text) {
  constexpr const char *digits = "0123456789abcdef";
  std::string result;
  result.reserve(text.size());
  for (const char c: text) {
    const auto byte = static_cast<unsigned char>(c);
    if (c == '\n') {
      result += "\\n";
    } else if (c == '\r') {
      result += "\\r";
    } else if (c == '\t') {
      result += "\\t";
    } else if (byte < 0x20 || byte == 0x7F) {
      result += "\\x";
      result += digits[byte / 16];
      result += digits[byte % 16];
    } else {
      result += c;
    }
  }
  return result;
}

template <class Number> struct BooleanPrinter : public Observer<BooleanMonitorResult<Number>> {
  BooleanPrinter() = default;

  virtual ~BooleanPrinter() = default;

  void notify(const BooleanMonitorResult<Number> &result) override {
    std::cout << "@" << std::fixed << result.timestamp << std::defaultfloat << ".\t(time-point " << result.index << ")\t";
    for (std::size_t i = 0; i < result.stringValuation.size(); i++) {
      if (result.stringValuation[i]) {
        std::cout << 'x' << i << " == " << escapeControlCharacters(*result.stringValuation[i]).c_str() << '\t';
      }
    }

    for (std::size_t i = 0; i < result.numberValuation.size(); i++) {
      if (result.numberValuation[i]) {
        std::cout << "x" << i << " == " << *(result.numberValuation[i]) << "\t";
      }
    }
    std::cout << '\n';
  }
};

#include "data_parametric_monitor.hh"

struct DataParametricPrinter : public Observer<DataParametricMonitorResult> {
  DataParametricPrinter() = default;

  virtual ~DataParametricPrinter() = default;

  void notify(const DataParametricMonitorResult &result) override {
    using Parma_Polyhedra_Library::IO_Operators::operator<<;
    std::cout << "@" << std::fixed << result.timestamp << ".\t(time-point " << result.index << ")\t";
    for (std::size_t i = 0; i < result.stringValuation.size(); i++) {
      if (result.stringValuation[i].index() == 0) {
        std::cout << "x" << i << " != {";
        for (const auto &r: std::get<0>(result.stringValuation[i])) {
          std::cout << escapeControlCharacters(r).c_str() << ", ";
        }
        std::cout << "}\t";
      } else {
        std::cout << "x" << i << " == " << escapeControlCharacters(std::get<1>(result.stringValuation[i])).c_str() << "\t";
      }
    }

    std::cout << result.numberValuation << "\n";
  }
};

#include "parametric_monitor.hh"

struct ParametricPrinter : public Observer<ParametricMonitorResult> {
  ParametricPrinter() = default;

  virtual ~ParametricPrinter() = default;

  void notify(const ParametricMonitorResult &result) override {
    using Parma_Polyhedra_Library::IO_Operators::operator<<;
    std::cout << "@" << result.timestamp << ".\t(time-point " << result.index << ")\t";
    for (std::size_t i = 0; i < result.stringValuation.size(); i++) {
      if (result.stringValuation[i].index() == 0) {
        std::cout << "x" << i << " != {";
        for (const auto &r: std::get<0>(result.stringValuation[i])) {
          std::cout << escapeControlCharacters(r).c_str() << ", ";
        }
        std::cout << "}\t";
      } else {
        std::cout << "x" << i << " == " << escapeControlCharacters(std::get<1>(result.stringValuation[i])).c_str() << "\t";
      }
    }

    std::cout << "Num: " << result.numberValuation << "\tClock: " << result.parametricTimingValuation << "\n";
  }
};
