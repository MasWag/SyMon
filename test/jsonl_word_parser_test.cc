#include <boost/test/unit_test.hpp>
#include <sstream>
#include "../src/jsonl_word_parser.hh"
#include "../src/ppl_rational.hh"

BOOST_AUTO_TEST_SUITE(JsonlWordParserTest)

struct JsonlFixture {
  static Signature makeSignature() {
    Signature sig{{{"put", 0}, {"end", 1}}, {{"put", 2}, {"end", 0}}, {{"put", 1}, {"end", 0}}};
    sig.setFieldNames("put", {{"file", "user"}, {"size"}});
    sig.setFieldNames("end", {});
    return sig;
  }
  // Parse all the events and return the error message
  static std::string parseAll(const std::string &word, UnknownEventPolicy policy = UnknownEventPolicy::WARN) {
    std::stringstream stream(word);
    const Signature sig = makeSignature();
    JsonlWordParser<double> parser{stream, sig, policy};
    TimedWordEvent<double> event;
    try {
      while (parser.parse(event)) {
      }
    } catch (const TimedWordParseError &e) {
      return e.what();
    }
    return "";
  }
};

BOOST_FIXTURE_TEST_CASE(parse, JsonlFixture)
{
  std::stringstream stream(R"({"event": "put", "file": "a b.txt", "user": "\"\u00e9\n", "size": 0.1, "time": 6.9e-05}

{"time": 1, "size": 12345678901234567890.5, "extra": {"event": "end", "x": [1, {"time": 9}]}, "user": "", "file": "}", "event": "put"}
{"event": "unknown"}
{"event": "end", "time": 1})" "\r\n");
  const Signature sig = makeSignature();
  JsonlWordParser<PPLRational, PPLRational> parser{stream, sig};
  TimedWordEvent<PPLRational, PPLRational> event;
  BOOST_REQUIRE(parser.parse(event));
  BOOST_CHECK_EQUAL(event.actionId, 0);
  BOOST_REQUIRE_EQUAL(event.strings.size(), 2);
  BOOST_CHECK_EQUAL(event.strings[0], "a b.txt");
  BOOST_CHECK_EQUAL(event.strings[1], "\"\xc3\xa9\n");
  BOOST_REQUIRE_EQUAL(event.numbers.size(), 1);
  // The numbers are exact
  BOOST_TEST((event.numbers[0] == PPLRational(1, 10)));
  BOOST_TEST((event.timestamp == PPLRational(69, 1000000)));

  BOOST_REQUIRE(parser.parse(event));
  BOOST_CHECK_EQUAL(event.strings[0], "}");
  BOOST_CHECK_EQUAL(event.strings[1], "");
  BOOST_TEST((event.numbers[0] == PPLRational(Parma_Polyhedra_Library::Coefficient("24691357802469135781"), 2)));

  BOOST_REQUIRE(parser.parse(event));
  BOOST_CHECK_EQUAL(event.actionId, 1);
  BOOST_CHECK_EQUAL(event.strings.size(), 0);
  BOOST_CHECK_EQUAL(event.numbers.size(), 0);
  BOOST_TEST((event.timestamp == 1));
  BOOST_TEST(!parser.parse(event));
}

BOOST_FIXTURE_TEST_CASE(malformed, JsonlFixture)
{
  const std::string first = R"({"event": "end", "time": 5})" "\n";
  const auto error = [&](const std::string &line) { return parseAll(first + line); };
  BOOST_CHECK_EQUAL(error(R"({"event": "end"})"), "line 2: missing field time");
  BOOST_CHECK_EQUAL(error(R"({"time": 6})"), "line 2: missing field event");
  BOOST_CHECK_EQUAL(error(R"({"event": "put", "file": "a", "size": 1, "time": 6})"), "line 2: missing field user");
  BOOST_CHECK_EQUAL(error(R"({"event": "put", "file": 1, "user": "b", "size": 1, "time": 6})"),
                    "line 2: field file must be a string");
  BOOST_CHECK_EQUAL(error(R"({"event": "put", "file": "a", "user": "b", "size": "1", "time": 6})"),
                    "line 2: field size must be a number");
  BOOST_CHECK_EQUAL(error(R"({"event": "put", "file": "a", "user": "b", "size": [1], "time": 6})"),
                    "line 2: field size must be a number");
  BOOST_CHECK_EQUAL(error(R"({"event": "end", "time": null})"), "line 2: field time must be a number");
  BOOST_CHECK_EQUAL(error(R"({"event": "end", "time": 4})"),
                    "line 2: timestamp 4 is smaller than that of the previous event");
  // The differences are lost in double
  BOOST_CHECK_EQUAL(parseAll(R"({"event": "end", "time": -1e-400})"), "line 1: timestamp -1e-400 is smaller than 0");
  BOOST_CHECK_EQUAL(parseAll(R"({"event": "end", "time": 1700000000.000000002})" "\n"
                             R"({"event": "end", "time": 1700000000.000000001})"),
                    "line 2: timestamp 1700000000.000000001 is smaller than that of the previous event");
  BOOST_CHECK_EQUAL(error(R"({"event": "end", "time": 6, "time": 7})"), "line 2: duplicated field time");
  BOOST_CHECK_EQUAL(error(R"(["end", 6])"), "line 2: the event must be a JSON object");
  BOOST_CHECK_EQUAL(error(R"({"event": "end", "time": 6} {})"), "line 2: a line must have only one JSON object");
  BOOST_TEST(error(R"({"event": "end", "time": )").rfind("line 2: invalid JSON: ", 0) == 0);
  BOOST_CHECK_EQUAL(parseAll(R"({"event": "foo", "time": 1})", UnknownEventPolicy::ERROR),
                    "line 1: undefined event foo");
}

BOOST_AUTO_TEST_CASE(duplicatedFieldNames)
{
  for (const Signature::FieldNames &names: std::vector<Signature::FieldNames>{{{}, {"n", "n"}}, {{"n"}, {"n"}}}) {
    Signature sig{{{"a", 0}}, {{"a", names.strings.size()}}, {{"a", names.numbers.size()}}};
    sig.setFieldNames("a", names);
    std::stringstream stream;
    BOOST_CHECK_THROW((JsonlWordParser<double>{stream, sig}), std::runtime_error);
  }
}

BOOST_AUTO_TEST_CASE(reservedNames)
{
  for (const std::string name: {"event", "time"}) {
    Signature sig{{{"a", 0}}, {{"a", 1}}, {{"a", 0}}};
    sig.setFieldNames("a", {{name}, {}});
    std::stringstream stream;
    BOOST_CHECK_THROW((JsonlWordParser<double>{stream, sig}), std::runtime_error);
  }
}

BOOST_AUTO_TEST_SUITE_END()
