#include <boost/test/unit_test.hpp>
#include <sstream>
#include "../src/jsonl_printer.hh"

BOOST_AUTO_TEST_SUITE(JsonlPrinterTest)

using Parma_Polyhedra_Library::Variable;

template <typename Result> std::string print(const Result &result, const VariableNames &names) {
  std::stringstream stream;
  JsonlPrinter<Result> printer{stream, names};
  printer.notify(result);
  return stream.str();
}

BOOST_AUTO_TEST_CASE(numbers)
{
  BOOST_CHECK_EQUAL(jsonl::toJson(0.1), "0.1");
  BOOST_CHECK_EQUAL(jsonl::toJson(1.0 / 3), "0.3333333333333333");
  BOOST_CHECK_EQUAL(jsonl::toJson(-20.0), "-20");
  BOOST_CHECK_EQUAL(jsonl::toJson(PPLRational(-69, 1000000)), "-0.000069");
  BOOST_CHECK_EQUAL(jsonl::toJson(PPLRational(5, 4)), "1.25");
  BOOST_CHECK_EQUAL(jsonl::toJson(PPLRational(0, 4)), "0");
  BOOST_CHECK_EQUAL(jsonl::toJson(PPLRational(-1, 6)), "\"-1/6\"");
}

BOOST_AUTO_TEST_CASE(boolean)
{
  const BooleanMonitorResult<double> result{3, 1.5, {0.25, std::nullopt}, {std::nullopt, std::string("a \"b\"")}};
  BOOST_CHECK_EQUAL(print(result, {{"s", "t"}, {"m", "n"}, {}}),
                    R"({"time": 1.5, "index": 3, "values": {"t": "a \"b\"", "m": 0.25}, "constraints": []})" "\n");
}

BOOST_AUTO_TEST_CASE(dataParametric)
{
  Symbolic::NumberValuation numbers(4);
  numbers.add_constraint(2 * Variable(0) == 1);
  numbers.add_constraint(10 * Variable(1) < 3);
  numbers.add_constraint(Variable(2) - 2 * Variable(3) >= 3);
  Symbolic::StringValuation strings = {std::vector<std::string>{"x", "y"}, std::string("z")};
  const DataParametricMonitorResult result{0, 2, numbers, strings};
  BOOST_CHECK_EQUAL(print(result, {{"s", "t"}, {"a", "b", "c", "d"}, {}}),
                    R"({"time": 2, "index": 0, "values": {"t": "z", "a": 0.5}, "constraints": )"
                    R"(["s != \"x\"", "s != \"y\"", "b < 0.3", "c - 2*d >= 3"]})" "\n");
}

BOOST_AUTO_TEST_CASE(parametric)
{
  // The third dimension is a clock variable, which is not printed.
  ParametricTimingValuation timing(3);
  timing.add_constraint(Variable(0) - Variable(1) == 0);
  timing.add_constraint(3 * Variable(1) == 1);
  timing.add_constraint(Variable(2) == 7);
  const ParametricMonitorResult result{4, PPLRational(1, 3), Symbolic::NumberValuation(0), {}, timing};
  BOOST_CHECK_EQUAL(print(result, {{}, {}, {"p", "q"}}),
                    R"({"time": "1/3", "index": 4, "values": {"p": "1/3", "q": "1/3"}, "constraints": []})" "\n");
}

BOOST_AUTO_TEST_SUITE_END()
