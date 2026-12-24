#pragma once
#include "signature.hh"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <iostream>
#include <istream>
#include <optional>
#include <sstream>
#include <stdexcept>
#include <string>
#include <type_traits>
#include <vector>

template <typename Number, typename TimeStamp = double> struct TimedWordEvent {
  std::size_t actionId;
  std::vector<std::string> strings;
  std::vector<Number> numbers;
  TimeStamp timestamp;
};

/*!
  @brief Error in the content of a timed word
 */
class TimedWordParseError : public std::runtime_error {
public:
  TimedWordParseError(std::size_t line, const std::string &message)
      : std::runtime_error("line " + std::to_string(line) + ": " + message) {
  }
};

/*!
  @brief What to do with an event that is not in the signature
 */
enum class UnknownEventPolicy {
  //! Skip the event with a warning
  WARN,
  //! Reject the timed word
  ERROR
};

/*!
  @brief Rewrite a decimal number, possibly with an exponent, without an exponent

  Rewriting the text keeps the value exact, for example, "1.5e-3" becomes "0.0015".

  @return The rewritten number, or std::nullopt if the text is not a decimal number
 */
static inline std::optional<std::string> expandDecimal(const std::string &text) {
  // We bound the exponent because the result has as many digits as its magnitude.
  constexpr long maxExponent = 1000;
  const auto isDigit = [](char c) { return '0' <= c && c <= '9'; };
  std::size_t pos = 0;
  std::string sign;
  if (pos < text.size() && (text[pos] == '-' || text[pos] == '+')) {
    if (text[pos] == '-') {
      sign = "-";
    }
    ++pos;
  }
  std::string digits;
  while (pos < text.size() && isDigit(text[pos])) {
    digits += text[pos++];
  }
  // The position of the decimal point in digits
  long point = static_cast<long>(digits.size());
  if (pos < text.size() && text[pos] == '.') {
    ++pos;
    while (pos < text.size() && isDigit(text[pos])) {
      digits += text[pos++];
    }
  }
  if (digits.empty()) {
    return std::nullopt;
  }
  if (pos == text.size()) {
    return text;
  }
  if (text[pos] != 'e' && text[pos] != 'E') {
    return std::nullopt;
  }
  ++pos;
  bool negativeExponent = false;
  if (pos < text.size() && (text[pos] == '-' || text[pos] == '+')) {
    negativeExponent = text[pos++] == '-';
  }
  if (pos == text.size()) {
    return std::nullopt;
  }
  long exponent = 0;
  for (; pos < text.size(); ++pos) {
    if (!isDigit(text[pos])) {
      return std::nullopt;
    }
    exponent = exponent * 10 + (text[pos] - '0');
    if (exponent > maxExponent) {
      return std::nullopt;
    }
  }
  point += negativeExponent ? -exponent : exponent;
  if (point <= 0) {
    return sign + "0." + std::string(-point, '0') + digits;
  }
  if (point >= static_cast<long>(digits.size())) {
    return sign + digits + std::string(point - digits.size(), '0');
  }
  return sign + digits.substr(0, point) + "." + digits.substr(point);
}

/*!
  @brief Compare decimal numbers without an exponent exactly

  @param [in] left, right results of expandDecimal
  @return A negative number, zero, or a positive number if left is smaller than, equal to, or larger than right
 */
static inline int compareDecimal(const std::string &left, const std::string &right) {
  struct Decimal {
    bool negative;
    //! @brief The digits of the integral part without leading zeros
    std::string integral;
    //! @brief The digits of the fractional part without trailing zeros
    std::string fraction;

    explicit Decimal(const std::string &text) {
      const std::size_t begin = text.find_first_not_of("+-");
      const std::size_t point = std::min(text.find('.'), text.size());
      integral = text.substr(begin, point - begin);
      integral.erase(0, std::min(integral.find_first_not_of('0'), integral.size()));
      fraction = point == text.size() ? "" : text.substr(point + 1);
      fraction.erase(fraction.find_last_not_of('0') + 1);
      // -0 is not negative
      negative = text.front() == '-' && !(integral.empty() && fraction.empty());
    }
  };
  const Decimal l(left), r(right);
  if (l.negative != r.negative) {
    return l.negative ? -1 : 1;
  }
  int result;
  if (l.integral.size() != r.integral.size()) {
    result = l.integral.size() < r.integral.size() ? -1 : 1;
  } else {
    result = l.integral.compare(r.integral);
    if (result == 0) {
      result = l.fraction.compare(r.fraction);
    }
  }
  return l.negative ? -result : result;
}

/*!
  @brief Parse a decimal number

  The result is rounded if Number is double.

  @retval true If the whole text is a number representable in Number
 */
template <typename Number> bool parseDecimal(const std::string &text, Number &result) {
  const auto expanded = expandDecimal(text);
  if (!expanded) {
    return false;
  }
  if constexpr (std::is_same_v<Number, double>) {
    result = std::strtod(text.c_str(), nullptr);
    return std::isfinite(result);
  } else {
    std::istringstream stream(*expanded);
    stream >> result;
    return !stream.fail() && (stream.eof() || stream.peek() == std::istringstream::traits_type::eof());
  }
}

/*!
  @brief Parser of a timed word

  Each line has one event: the name of the event, its strings, its numbers, and its timestamp, separated by white
  spaces. Blank lines are skipped.
 */
template <typename Number, typename TimeStamp = double> class TimedWordParser {
public:
  TimedWordParser(std::istream &is, const Signature &sig, UnknownEventPolicy unknownEvents = UnknownEventPolicy::WARN)
      : is(is), sig(sig), unknownEvents(unknownEvents) {
  }
  /*!
    @brief Parse and return an event with data
    @retval true If an event is parsed
    @retval false If there are no more events
    @throw TimedWordParseError If the timed word is malformed
   */
  bool parse(TimedWordEvent<Number, TimeStamp> &event) {
    std::string line;
    while (readLine(line)) {
      const std::vector<std::string> fields = split(line);
      if (fields.empty()) {
        continue;
      }
      const std::string &action = fields.front();
      if (!sig.isDefined(action)) {
        if (unknownEvents == UnknownEventPolicy::ERROR) {
          throw TimedWordParseError(lineNumber, "undefined event " + action);
        }
        std::cerr << "Undefined action: " << action.c_str() << std::endl;
        continue;
      }
      const std::size_t stringSize = sig.getStringSize(action);
      const std::size_t numberSize = sig.getNumberSize(action);
      if (fields.size() != stringSize + numberSize + 2) {
        throw TimedWordParseError(lineNumber, "event " + action + " must have " + std::to_string(stringSize) +
                                                  " string(s), " + std::to_string(numberSize) +
                                                  " number(s), and a timestamp, but " +
                                                  std::to_string(fields.size() - 1) + " field(s) are given");
      }
      event.actionId = sig.getId(action);
      event.strings.assign(fields.begin() + 1, fields.begin() + 1 + stringSize);
      event.numbers.resize(numberSize);
      for (std::size_t i = 0; i < numberSize; i++) {
        const std::string &field = fields[1 + stringSize + i];
        if (!parseDecimal(field, event.numbers[i])) {
          throw TimedWordParseError(lineNumber, "invalid number " + field);
        }
      }
      if (!parseDecimal(fields.back(), event.timestamp)) {
        throw TimedWordParseError(lineNumber, "invalid timestamp " + fields.back());
      }
      // We compare the timestamps in decimal because the difference can be lost in double
      const std::string timestamp = *expandDecimal(fields.back());
      if (compareDecimal(timestamp, lastTimestamp) < 0) {
        throw TimedWordParseError(lineNumber, "timestamp " + fields.back() + " is smaller than " +
                                                  (hasEvent ? "that of the previous event" : "0"));
      }
      lastTimestamp = timestamp;
      hasEvent = true;
      return true;
    }
    return false;
  }

private:
  /*!
    @brief Read the next line, and count it

    @retval false If there are no more lines
    @throw TimedWordParseError If reading fails. The line can be incomplete in this case.
   */
  bool readLine(std::string &line) {
    ++lineNumber;
    const bool result = static_cast<bool>(std::getline(is, line));
    // libc++ handles read errors of the standard input as the end of the input. We have to check them in stdio.
    if (is.bad() || (&is == &std::cin && std::ferror(stdin))) {
      throw TimedWordParseError(lineNumber, "failed to read the timed word");
    }
    return result;
  }

  static std::vector<std::string> split(const std::string &line) {
    constexpr const char *spaces = " \t\r\v\f";
    std::vector<std::string> fields;
    for (std::size_t begin = line.find_first_not_of(spaces); begin != std::string::npos;) {
      const std::size_t end = line.find_first_of(spaces, begin);
      fields.push_back(line.substr(begin, end - begin));
      begin = line.find_first_not_of(spaces, end);
    }
    return fields;
  }

  std::istream &is;
  const Signature &sig;
  const UnknownEventPolicy unknownEvents;
  std::size_t lineNumber = 0;
  //! @brief The last timestamp in decimal
  std::string lastTimestamp = "0";
  bool hasEvent = false;
};
