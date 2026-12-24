#include <boost/test/unit_test.hpp>
#include <boost/mpl/list.hpp>
#include <cstdio>
#include <sstream>
#include "../src/ppl_rational.hh"
#include "../src/timed_word_parser.hh"

BOOST_AUTO_TEST_SUITE(TimedWordParserTest)

struct WithdrawWordFixture {
  std::stringstream sigStream;
  std::stringstream wordStream;
  void execute() {
    // Construct signature for withdraw
    Signature sig(sigStream);
    TimedWordParser<int> parser {wordStream, sig};

    const std::vector<TimedWordEvent<int>> expectedEvents =
      {{0, {"Alice"}, {6000}, 10},
       {0, {"Bob"}, {300}, 20},                         
       {0, {"Dan"}, {300}, 20},
       {0, {"Charlie"}, {2000}, 20},
       {0, {"Alice"}, {6000}, 30},
       {0, {"Charlie"}, {9000}, 60}
      };

    TimedWordEvent<int> event;

    for (const auto &expectedEvent: expectedEvents) {
      BOOST_TEST(parser.parse(event));
      BOOST_CHECK_EQUAL(event.actionId, expectedEvent.actionId);
      BOOST_CHECK_EQUAL(event.strings.size(), expectedEvent.strings.size());
      BOOST_CHECK_EQUAL(event.strings.front(), expectedEvent.strings.front());
      BOOST_CHECK_EQUAL(event.numbers.size(), expectedEvent.numbers.size());
      BOOST_CHECK_EQUAL(event.numbers.front(), expectedEvent.numbers.front());
      BOOST_CHECK_EQUAL(event.strings.size(), expectedEvent.strings.size());
      BOOST_CHECK_EQUAL(event.timestamp, expectedEvent.timestamp);
    }
    BOOST_TEST(!parser.parse(event));
  }
};

BOOST_FIXTURE_TEST_CASE(withdraw, WithdrawWordFixture)
{
  sigStream << "withdraw\t1\t1" << "\n";
  wordStream << "withdraw\tAlice\t6000\t10" << "\n"
             << "withdraw\tBob\t300\t20" << "\n"
             << "withdraw\tDan\t300\t20" << "\n"
             << "withdraw\tCharlie\t2000\t20" << "\n"
             << "withdraw\tAlice\t6000\t30" << "\n"
             << "withdraw\tCharlie\t9000\t60";
  execute();
}

BOOST_FIXTURE_TEST_CASE(withdrawWithoutLF, WithdrawWordFixture)
{
  sigStream << "withdraw\t1\t1";
  wordStream << "withdraw\tAlice\t6000\t10" << "\n"
             << "withdraw\tBob\t300\t20" << "\n"
             << "withdraw\tDan\t300\t20" << "\n"
             << "withdraw\tCharlie\t2000\t20" << "\n"
             << "withdraw\tAlice\t6000\t30" << "\n"
             << "withdraw\tCharlie\t9000\t60" << "\n";
  execute();
}

BOOST_AUTO_TEST_CASE(skipUndefinedAction)
{
  std::stringstream sigStream;
  std::stringstream wordStream;
  sigStream << "withdraw\t1\t1" << "\n";
  wordStream << "deposit\tAlice\t1000\t10" << "\n"
             << "withdraw\tBob\t300\t20";

  Signature sig(sigStream);
  TimedWordParser<int> parser {wordStream, sig};

  TimedWordEvent<int> event;

  BOOST_TEST(parser.parse(event));
  BOOST_CHECK_EQUAL(event.strings.front(), "Bob");
  BOOST_CHECK_EQUAL(event.numbers.front(), 300);
  BOOST_CHECK_EQUAL(event.timestamp, 20);
  BOOST_TEST(!parser.parse(event));
}

struct MalformedWordFixture {
  // Parse all the events and return the error message
  static std::string parseAll(const std::string &word, UnknownEventPolicy policy = UnknownEventPolicy::WARN) {
    std::stringstream sigStream("withdraw\t1\t1\nend\t0\t0\n");
    std::stringstream wordStream(word);
    Signature sig(sigStream);
    TimedWordParser<double> parser{wordStream, sig, policy};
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

BOOST_FIXTURE_TEST_CASE(malformedWords, MalformedWordFixture)
{
  const std::string first = "withdraw Alice 1 10\n";
  const std::string fields = "line 2: event withdraw must have 1 string(s), 1 number(s), and a timestamp, but ";
  BOOST_CHECK_EQUAL(parseAll(first + "withdraw Bob 20\n"), fields + "2 field(s) are given");
  BOOST_CHECK_EQUAL(parseAll(first + "withdraw Bob Smith 2 20\n"), fields + "4 field(s) are given");
  BOOST_CHECK_EQUAL(parseAll(first + "withdraw Bob two 20\n"), "line 2: invalid number two");
  BOOST_CHECK_EQUAL(parseAll(first + "withdraw Bob 2x 20\n"), "line 2: invalid number 2x");
  BOOST_CHECK_EQUAL(parseAll(first + "withdraw Bob nan 20\n"), "line 2: invalid number nan");
  BOOST_CHECK_EQUAL(parseAll(first + "end now\n"), "line 2: invalid timestamp now");
  BOOST_CHECK_EQUAL(parseAll(first + "end 9\n"), "line 2: timestamp 9 is smaller than that of the previous event");
  BOOST_CHECK_EQUAL(parseAll("end -1\n"), "line 1: timestamp -1 is smaller than 0");
  // The differences are lost in double
  BOOST_CHECK_EQUAL(parseAll("end -1e-400\n"), "line 1: timestamp -1e-400 is smaller than 0");
  BOOST_CHECK_EQUAL(parseAll("end 1700000000.000000002\nend 1700000000.000000001\n"),
                    "line 2: timestamp 1700000000.000000001 is smaller than that of the previous event");
  BOOST_CHECK_EQUAL(parseAll(first + "deposit Bob 2 20\n", UnknownEventPolicy::ERROR),
                    "line 2: undefined event deposit");
}

BOOST_FIXTURE_TEST_CASE(wellFormedWords, MalformedWordFixture)
{
  // Equal timestamps, blank lines, CRLF, and an exponent are allowed
  BOOST_CHECK_EQUAL(parseAll("withdraw Alice 1 10\n\nend 10\r\n  \nwithdraw Bob -1.5e-3 1e1\n"), "");
}

BOOST_AUTO_TEST_CASE(expandDecimalTest)
{
  BOOST_CHECK_EQUAL(expandDecimal("1.5").value(), "1.5");
  BOOST_CHECK_EQUAL(expandDecimal("-.2").value(), "-.2");
  BOOST_CHECK_EQUAL(expandDecimal("1.5e-3").value(), "0.0015");
  BOOST_CHECK_EQUAL(expandDecimal("-12.5E1").value(), "-125");
  BOOST_CHECK_EQUAL(expandDecimal("1.25e+4").value(), "12500");
  BOOST_CHECK_EQUAL(expandDecimal("12345e-2").value(), "123.45");
  for (const std::string text: {"", "-", ".", "e3", "1e", "1e-", "1.2.3", "1e5000", "1/3", "0x10", "inf"}) {
    BOOST_TEST(!expandDecimal(text).has_value(), text);
  }
}

BOOST_AUTO_TEST_CASE(compareDecimalTest)
{
  // In the ascending order
  const std::vector<std::string> numbers = {"-10", "-9.5", "-9.05", "-.1", "0", "0.09", ".1", "0.11", "9", "10.0", "10.01"};
  for (std::size_t i = 0; i < numbers.size(); ++i) {
    for (std::size_t j = 0; j < numbers.size(); ++j) {
      const int result = compareDecimal(numbers[i], numbers[j]);
      BOOST_TEST((result < 0) == (i < j), numbers[i] << " and " << numbers[j]);
      BOOST_TEST((result > 0) == (i > j), numbers[i] << " and " << numbers[j]);
    }
  }
  for (const auto &[left, right]: std::vector<std::pair<std::string, std::string>>{
           {"0", "-0.0"}, {"+1", "1."}, {"007.50", "7.5"}, {".0", "0"}}) {
    BOOST_CHECK_EQUAL(compareDecimal(left, right), 0);
  }
}

BOOST_FIXTURE_TEST_CASE(readError, MalformedWordFixture)
{
  // A stream that fails after the first line
  struct FailingBuffer : public std::stringbuf {
    using std::stringbuf::stringbuf;
    int_type underflow() override {
      const int_type result = std::stringbuf::underflow();
      if (result == traits_type::eof()) {
        throw std::runtime_error("read error");
      }
      return result;
    }
  } buffer("end 1\n");
  std::istream stream(&buffer);
  std::stringstream sigStream("end\t0\t0\n");
  Signature sig(sigStream);
  TimedWordParser<double> parser{stream, sig};
  TimedWordEvent<double> event;
  BOOST_TEST(parser.parse(event));
  BOOST_CHECK_EXCEPTION(parser.parse(event), TimedWordParseError, [](const TimedWordParseError &e) {
    return std::string(e.what()) == "line 2: failed to read the timed word";
  });
}

BOOST_FIXTURE_TEST_CASE(standardInputError, MalformedWordFixture)
{
  // Simulate the behavior of libc++: std::cin only has eofbit after an incomplete line, but stdin has an error.
  BOOST_REQUIRE(std::freopen(PROJECT_ROOT, "r", stdin) != nullptr);
  BOOST_REQUIRE_EQUAL(std::fgetc(stdin), EOF);
  BOOST_REQUIRE(std::ferror(stdin));
  std::stringbuf buffer("end 1");
  std::streambuf *original = std::cin.rdbuf(&buffer);
  std::stringstream sigStream("end\t0\t0\n");
  Signature sig(sigStream);
  TimedWordParser<double> parser{std::cin, sig};
  TimedWordEvent<double> event;
  BOOST_CHECK_EXCEPTION(parser.parse(event), TimedWordParseError, [](const TimedWordParseError &e) {
    return std::string(e.what()) == "line 1: failed to read the timed word";
  });
  std::cin.rdbuf(original);
  std::cin.clear();
  std::clearerr(stdin);
}

BOOST_AUTO_TEST_CASE(exactRational)
{
  PPLRational result;
  BOOST_TEST(parseDecimal("6.9e-05", result));
  BOOST_TEST((result == PPLRational(69, 1000000)));
  BOOST_TEST((PPLRational(1, 3) < PPLRational(1, 2)));
  BOOST_TEST((PPLRational(-1, 2) < PPLRational(-1, 3)));
  BOOST_TEST(!(PPLRational(1, 2) < PPLRational(2, 4)));
}

BOOST_AUTO_TEST_SUITE_END()
