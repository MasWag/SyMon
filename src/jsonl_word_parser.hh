#pragma once

#include "timed_word_parser.hh"

#include <boost/json/basic_parser_impl.hpp>
#include <boost/system/error_code.hpp>
#include <cstdint>
#include <limits>
#include <unordered_map>
#include <unordered_set>

/*!
  @brief Handler of Boost.JSON to read a flat JSON object

  We use a handler rather than boost::json::value to keep the original text of numbers, which can be inexact in double.
  The content of nested values is discarded.
 */
class FlatObjectHandler {
public:
  static constexpr std::size_t max_object_size = std::numeric_limits<std::size_t>::max();
  static constexpr std::size_t max_array_size = std::numeric_limits<std::size_t>::max();
  static constexpr std::size_t max_key_size = std::numeric_limits<std::size_t>::max();
  static constexpr std::size_t max_string_size = std::numeric_limits<std::size_t>::max();

  enum class Kind { STRING, NUMBER, OTHER };
  struct Value {
    Kind kind;
    //! @brief The content of a string or the text of a number
    std::string text;
  };

  std::unordered_map<std::string, Value> values;
  //! @brief The top-level value is an object
  bool isObject = false;
  std::string duplicatedKey;
  bool hasDuplicatedKey = false;

  using error_code = boost::system::error_code;
  using string_view = boost::json::string_view;

  bool on_document_begin(error_code &) {
    return true;
  }
  bool on_document_end(error_code &) {
    return true;
  }
  bool on_object_begin(error_code &) {
    if (depth == 0) {
      isObject = true;
    }
    ++depth;
    return true;
  }
  bool on_object_end(std::size_t, error_code &) {
    return endNested();
  }
  bool on_array_begin(error_code &) {
    ++depth;
    return true;
  }
  bool on_array_end(std::size_t, error_code &) {
    return endNested();
  }
  bool on_key_part(string_view s, std::size_t, error_code &) {
    return append(s);
  }
  bool on_key(string_view s, std::size_t, error_code &) {
    append(s);
    if (depth == 1) {
      key = buffer;
    }
    buffer.clear();
    return true;
  }
  bool on_string_part(string_view s, std::size_t, error_code &) {
    return append(s);
  }
  bool on_string(string_view s, std::size_t, error_code &) {
    append(s);
    return add(Kind::STRING);
  }
  bool on_number_part(string_view s, error_code &) {
    return append(s);
  }
  bool on_int64(std::int64_t, string_view s, error_code &) {
    append(s);
    return add(Kind::NUMBER);
  }
  bool on_uint64(std::uint64_t, string_view s, error_code &) {
    append(s);
    return add(Kind::NUMBER);
  }
  bool on_double(double, string_view s, error_code &) {
    append(s);
    return add(Kind::NUMBER);
  }
  bool on_bool(bool, error_code &) {
    return add(Kind::OTHER);
  }
  bool on_null(error_code &) {
    return add(Kind::OTHER);
  }
  bool on_comment_part(string_view, error_code &) {
    return true;
  }
  bool on_comment(string_view, error_code &) {
    return true;
  }

private:
  bool append(string_view s) {
    buffer.append(s.data(), s.size());
    return true;
  }
  bool add(Kind kind) {
    if (depth == 1 && !values.emplace(key, Value{kind, std::move(buffer)}).second && !hasDuplicatedKey) {
      hasDuplicatedKey = true;
      duplicatedKey = key;
    }
    buffer.clear();
    return true;
  }
  bool endNested() {
    --depth;
    return depth == 1 ? add(Kind::OTHER) : true;
  }

  std::size_t depth = 0;
  std::string key;
  std::string buffer;
};

/*!
  @brief Parser of a timed word in JSON Lines

  Each line is an object with the name of the event in "event", its timestamp in "time", and its strings and numbers in
  the fields of the names in the signature. The other fields are ignored. Blank lines are skipped.
 */
template <typename Number, typename TimeStamp = double>
class JsonlWordParser : public TimedWordSource<Number, TimeStamp> {
public:
  /*!
    @param [in] sig signature with the names of the fields
    @throw std::runtime_error If the signature has a reserved or duplicated name
   */
  JsonlWordParser(std::istream &is, const Signature &sig, UnknownEventPolicy unknownEvents = UnknownEventPolicy::WARN)
      : TimedWordSource<Number, TimeStamp>(is, sig, unknownEvents) {
    for (const std::string &action: sig.getKeys()) {
      const auto &names = sig.getFieldNames(action);
      std::unordered_set<std::string> used;
      for (const auto *fields: {&names.strings, &names.numbers}) {
        for (const std::string &name: *fields) {
          if (name == "event" || name == "time") {
            throw std::runtime_error("the field name " + name + " in the signature of " + action +
                                     " is reserved in JSON Lines");
          }
          if (!used.insert(name).second) {
            throw std::runtime_error("the field name " + name + " in the signature of " + action +
                                     " is declared more than once");
          }
        }
      }
    }
  }

  bool parse(TimedWordEvent<Number, TimeStamp> &event) override {
    std::string line;
    while (this->readLine(line)) {
      if (line.find_first_not_of(" \t\r") == std::string::npos) {
        continue;
      }
      const auto values = parseObject(line);
      const std::string &action = get(values, "event", Kind::STRING);
      if (!this->checkDefined(action)) {
        continue;
      }
      const auto &names = this->sig.getFieldNames(action);
      event.actionId = this->sig.getId(action);
      event.strings.clear();
      for (const std::string &name: names.strings) {
        event.strings.push_back(get(values, name, Kind::STRING));
      }
      event.numbers.clear();
      for (const std::string &name: names.numbers) {
        event.numbers.push_back(this->toNumber(get(values, name, Kind::NUMBER)));
      }
      event.timestamp = this->toTimestamp(get(values, "time", Kind::NUMBER));
      return true;
    }
    return false;
  }

private:
  using Kind = FlatObjectHandler::Kind;
  using Values = std::unordered_map<std::string, FlatObjectHandler::Value>;

  Values parseObject(const std::string &line) const {
    boost::json::basic_parser<FlatObjectHandler> parser{boost::json::parse_options{}};
    boost::system::error_code error;
    const std::size_t consumed = parser.write_some(false, line.data(), line.size(), error);
    if (error) {
      this->fail("invalid JSON: " + error.message());
    }
    if (line.find_first_not_of(" \t\r", consumed) != std::string::npos) {
      this->fail("a line must have only one JSON object");
    }
    if (!parser.handler().isObject) {
      this->fail("the event must be a JSON object");
    }
    if (parser.handler().hasDuplicatedKey) {
      this->fail("duplicated field " + parser.handler().duplicatedKey);
    }
    return std::move(parser.handler().values);
  }

  const std::string &get(const Values &values, const std::string &name, Kind kind) const {
    const auto it = values.find(name);
    if (it == values.end()) {
      this->fail("missing field " + name);
    }
    if (it->second.kind != kind) {
      this->fail("field " + name + " must be a " + (kind == Kind::STRING ? "string" : "number"));
    }
    return it->second.text;
  }
};
