#include <sstream>
#include <boost/test/unit_test.hpp>
#include "../src/io_operators.hh"

template <class T> static T parse(const std::string &str) {
  std::stringstream stream(str);
  T result;
  stream >> result;
  if (stream.fail() || stream.peek() != std::stringstream::traits_type::eof()) {
    throw std::runtime_error("failed to parse " + str);
  }
  return result;
}

BOOST_AUTO_TEST_SUITE(IOOperatorsTest)
  BOOST_AUTO_TEST_SUITE(SymbolicNumberExpression)

    BOOST_AUTO_TEST_CASE(readEof) {
      const std::string str = "x1";
      std::stringstream stream;
      stream << str;
      Symbolic::NumberExpression expr;
      stream >> expr;
      BOOST_TEST(stream.eof());
    }

    BOOST_AUTO_TEST_CASE(readNotEof) {
      const std::string str = "x1}";
      std::stringstream stream;
      stream << str;
      Symbolic::NumberExpression expr;
      stream >> expr;
      BOOST_TEST(!stream.eof());
      BOOST_TEST(!stream.fail());
      BOOST_CHECK_EQUAL(static_cast<char>(stream.peek()), '}');
    }

    BOOST_AUTO_TEST_CASE(decimalConstants) {
      using Parma_Polyhedra_Library::Variable;
      const auto expr = parse<Symbolic::NumberExpression>("x0 + 1.5 - 0.25");
      BOOST_TEST(expr.is_equal_to(Symbolic::NumberExpression{Variable(0)} += PPLRational(5, 4)));
      BOOST_TEST(!expr.is_equal_to(Variable(0) + 1));
      // The constants are exact
      std::stringstream stream("x0 - 0.1 > -0.3");
      auto constraint = Variable(0) == 0;
      stream >> constraint;
      BOOST_TEST(!stream.fail());
      BOOST_TEST(constraint.is_equivalent_to(10 * Variable(0) > -2));
      BOOST_CHECK_THROW(parse<Symbolic::NumberExpression>("()"), std::runtime_error);
      BOOST_CHECK_THROW(parse<Symbolic::NumberExpression>("x0 + -"), std::runtime_error);
    }

    BOOST_AUTO_TEST_CASE(parentheses) {
      using Parma_Polyhedra_Library::Variable;
      const auto expr = parse<Symbolic::NumberExpression>("(x0 - (x1 - (2 + 0.5))) - (1)");
      BOOST_TEST(expr.is_equal_to(Symbolic::NumberExpression{Variable(0) - Variable(1)} += PPLRational(3, 2)));
      BOOST_CHECK_THROW(parse<Symbolic::NumberExpression>("(1 + 1"), std::runtime_error);
      BOOST_CHECK_THROW(parse<Symbolic::NumberExpression>("1 + 1)"), std::runtime_error);
    }

  BOOST_AUTO_TEST_SUITE_END() // SymbolicNumberExpression

  BOOST_AUTO_TEST_CASE(nonSymbolicParentheses) {
    const auto constraint = parse<NonSymbolic::NumberConstraint<double>>("(x0 - (x1 - (2 + 0.5))) == (1)");
    BOOST_TEST(constraint.eval({1.5, 3}));
    BOOST_TEST(!constraint.eval({1.5, 2}));
    BOOST_CHECK_THROW(parse<NonSymbolic::NumberConstraint<double>>("(1 + 1 == x0"), std::runtime_error);
  }

  BOOST_AUTO_TEST_CASE(nonSymbolicDecimalConstants) {
    const auto constraint = parse<NonSymbolic::NumberConstraint<double>>("x0 + 0.5 > -1.25");
    BOOST_TEST(constraint.eval({-1.5}));
    BOOST_TEST(!constraint.eval({-1.75}));
  }

BOOST_AUTO_TEST_SUITE_END() // IOOperatorsTest