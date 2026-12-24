#include <boost/test/unit_test.hpp>

#include "../src/timing_constraint.hh"
#include "../src/automaton_parser.hh"

BOOST_AUTO_TEST_SUITE(TimingConstraintTest)
    BOOST_AUTO_TEST_CASE(Shift) {
        constexpr TimingConstraint constraint{0, TimingConstraint::Order::lt, 10};
        auto [x, odr, c] = constraint.shift(1);
        BOOST_CHECK_EQUAL(x, 1);
        BOOST_CHECK_EQUAL(odr, TimingConstraint::Order::lt);
        BOOST_CHECK_EQUAL(c, 10);
    }

    BOOST_AUTO_TEST_CASE(Satisfy) {
        constexpr TimingConstraint constraint{0, TimingConstraint::Order::lt, 10};
        BOOST_CHECK(constraint.satisfy(5));
        BOOST_CHECK(!constraint.satisfy(10));
        BOOST_CHECK(!constraint.satisfy(15));
    }

    BOOST_AUTO_TEST_CASE(Decimal) {
        constexpr TimingConstraint constraint{1, TimingConstraint::Order::ge, 0.5};
        BOOST_CHECK(!constraint.satisfy(0.4));
        BOOST_CHECK(constraint.satisfy(0.5));
        BOOST_CHECK(constraint.satisfy(0.6));
    }

    BOOST_AUTO_TEST_CASE(Diff) {
        const std::vector<TimingConstraint> guard = {ConstraintMaker(0) == 2};
        BOOST_CHECK(diff({0.5}, guard) == std::optional<double>(1.5));
        BOOST_CHECK(diff({2}, guard) == std::optional<double>(0));
        // Inequalities are not considered
        BOOST_CHECK(diff({0.5, 0}, {ConstraintMaker(0) == 2, ConstraintMaker(1) <= 1}) == std::optional<double>(1.5));
        BOOST_CHECK(diff({0.5}, {ConstraintMaker(0) <= 2}) == std::optional<double>(0));
        // We cannot go back to the past
        BOOST_CHECK(diff({3}, guard) == std::nullopt);
    }

BOOST_AUTO_TEST_SUITE_END() // TimingConstraintTest
