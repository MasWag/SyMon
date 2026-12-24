#include "../src/boolean_monitor.hh"
#include "../test/fixture/copy_automaton_fixture.hh"
#include "../test/fixture/non_integer_timestamp_fixture.hh"
#include "../test/fixture/epsilon_transition_automaton_fixture.hh"
#include "automata_operation.hh"
#include "automaton.hh"
#include "timed_word_parser.hh"
#include <boost/mpl/list.hpp>
#include <boost/test/unit_test.hpp>

template<typename TimedWordEvent>
struct DummyTimedWordSubject : public SingleSubject<TimedWordEvent> {
  DummyTimedWordSubject(std::vector<TimedWordEvent> &&vec) : vec(std::move(vec)) {
  }
  virtual ~DummyTimedWordSubject() {
  }
  void notifyAll() {
    for (const auto &event: vec) {
      this->notifyObservers(event);
    }
    vec.clear();
  }
  std::vector<TimedWordEvent> vec;
};

template<typename Number>
struct DummyBooleanMonitorObserver : public Observer<BooleanMonitorResult<Number>> {
  DummyBooleanMonitorObserver() {
  }
  virtual ~DummyBooleanMonitorObserver() {
  }
  void notify(const BooleanMonitorResult<Number> &result) {
    resultVec.push_back(result);
  }
  std::vector<BooleanMonitorResult<Number>> resultVec;
};

template<typename Number, typename TimedWordEvent>
struct BooleanMonitorFixture {
  void feed(const NonParametricTA<Number> &automaton, std::vector<TimedWordEvent> &&vec) {
    auto monitor = std::make_shared<NonSymbolic::BooleanMonitor<Number>>(automaton);
    std::shared_ptr<DummyBooleanMonitorObserver<Number>> observer = std::make_shared<DummyBooleanMonitorObserver<Number>>();
    monitor->addObserver(observer);
    DummyTimedWordSubject<TimedWordEvent> subject{std::move(vec)};
    subject.addObserver(monitor);
    subject.notifyAll();
    // Ensure the monitor's destructor runs now to emit epsilon-transition notifications
    subject.addObserver(nullptr); // release subject's shared ownership
    monitor.reset();            // release local ownership
    resultVec = std::move(observer->resultVec);
  }
  std::vector<BooleanMonitorResult<Number>> resultVec;
};

namespace IntTest {
  using Number = int;
  using TimedWordEvent = TimedWordEvent<Number, double>;
  using BooleanMonitorFixture = BooleanMonitorFixture<Number, TimedWordEvent>;

  BOOST_AUTO_TEST_SUITE(BooleanMonitorTest)
    BOOST_FIXTURE_TEST_CASE(test1, BooleanMonitorFixture)
    {
      std::vector<TimedWordEvent> dummyTimedWord(3);
      dummyTimedWord[0] = {0, {"x"}, {100}, 0.1};
      dummyTimedWord[1] = {0, {"y"}, {200}, 10};
      dummyTimedWord[2] = {0, {"x"}, {200}, 15};
      feed(CopyFixture().automaton, std::move(dummyTimedWord));
      BOOST_TEST(resultVec.empty());
    }

    BOOST_FIXTURE_TEST_CASE(test2, BooleanMonitorFixture)
    {
      std::vector<TimedWordEvent> dummyTimedWord(4);
      dummyTimedWord[0] = {0, {"x"}, {100}, 0.1};
      dummyTimedWord[1] = {0, {"y"}, {200}, 10};
      dummyTimedWord[2] = {0, {"x"}, {200}, 12};
      dummyTimedWord[3] = {0, {"z"}, {200}, 15.5};
      feed(CopyFixture().automaton, std::move(dummyTimedWord));
      BOOST_CHECK_EQUAL(resultVec.size(), 1);
      BOOST_CHECK_EQUAL(resultVec.front().index, 3);
      BOOST_CHECK_EQUAL(resultVec.front().timestamp, 15.5);
    }

    BOOST_FIXTURE_TEST_CASE(epsilon_test1, BooleanMonitorFixture)
    {
      auto automaton = EpsilonTransitionAutomatonFixture::FIXTURE1.makeBooleanTA();

      std::vector<TimedWordEvent> timedWord{
            {0, {"c"}, {}, 1},
            {0, {"a"}, {}, 10},
            {0, {"b"}, {}, 12},
            {0, {"b"}, {}, 15},
            {0, {"c"}, {}, 20},
            {0, {"a"}, {}, 32},
            {0, {"b"}, {}, 40},
            {0, {"c"}, {}, 42},
            {0, {"a"}, {}, 51.5},
            {0, {"b"}, {}, 52},
            {0, {"a"}, {}, 53},
            {0, {"b"}, {}, 54},
            {0, {"c"}, {}, 55},
          };
          feed(automaton, std::move(timedWord));

          BOOST_CHECK_EQUAL(resultVec.size(), 1);
          BOOST_CHECK_EQUAL(resultVec.front().index, 6);
          BOOST_CHECK_EQUAL(resultVec.front().timestamp, 40);
    }

    BOOST_FIXTURE_TEST_CASE(epsilon_test2, BooleanMonitorFixture)
    {
      auto automaton = EpsilonTransitionAutomatonFixture::FIXTURE2.makeBooleanTA();

      std::vector<TimedWordEvent> timedWord{
            {0, {"a"}, {}, 0},
            {0, {"b"}, {}, 5},
            {0, {"a"}, {}, 10},
            {0, {"b"}, {}, 15},
          };
          feed(automaton, std::move(timedWord));

          BOOST_CHECK_EQUAL(resultVec.size(), 2);
          BOOST_CHECK_EQUAL(resultVec[0].index, 1);
          BOOST_CHECK_EQUAL(resultVec[1].index, 3);
    }

    BOOST_FIXTURE_TEST_CASE(epsilon_test3, BooleanMonitorFixture)
    {
      auto automaton = EpsilonTransitionAutomatonFixture::FIXTURE3.makeBooleanTA();

      std::vector<TimedWordEvent> timedWord{
            {0, {"a"}, {}, 0},
            {0, {"b"}, {}, 1},
            {0, {"c"}, {}, 7},
            {0, {"b"}, {}, 100},
            {0, {"a"}, {}, 101},
            {0, {"c"}, {}, 107},
          };
          feed(automaton, std::move(timedWord));

          BOOST_CHECK_EQUAL(resultVec.size(), 1);
          BOOST_CHECK_EQUAL(resultVec.front().index, 5);
    }

    BOOST_FIXTURE_TEST_CASE(epsilon_test4, BooleanMonitorFixture)
    {
      auto automaton = EpsilonTransitionAutomatonFixture::FIXTURE4.makeBooleanTA();

      std::vector<TimedWordEvent> timedWord{
            {0, {"a"}, {}, 1.5},
            {0, {"b"}, {}, 2.5},
            {0, {"a"}, {}, 3.5},
            {0, {"b"}, {}, 4.5},
          };
          feed(automaton, std::move(timedWord));

          BOOST_CHECK_EQUAL(resultVec.size(), 2);
          BOOST_CHECK_EQUAL(resultVec[0].index, 2);
          BOOST_CHECK_EQUAL(resultVec[0].timestamp, 5.5);
          // The last index of timed word is 3, and it matches after the epsilon transition following the last event
          BOOST_CHECK_EQUAL(resultVec[1].index, 4);
          // The matched timestamp is 7.5 = 4.5 + 3 (the guard of epsilon transition is x0 == 3)
          BOOST_CHECK_EQUAL(resultVec[1].timestamp, 7.5);
    }

  BOOST_AUTO_TEST_SUITE_END()
}

namespace DoubleTest {
  using Number = double;
  using TimedWordEvent = TimedWordEvent<Number, double>;
  using BooleanMonitorFixture = BooleanMonitorFixture<Number, TimedWordEvent>;

  BOOST_AUTO_TEST_SUITE(BooleanMonitorTest)
    BOOST_FIXTURE_TEST_CASE(non_integer_timestamp_test, BooleanMonitorFixture) {
      std::vector<TimedWordEvent> dummyTimedWord{
        {0, {}, {0}, 0.},
        {0, {}, {0}, 1.0},
        {0, {}, {0}, 2.1},
        {0, {}, {0}, 3.3},
        {0, {}, {0}, 4.6}
      };
      feed(NonParametric::NonIntegerTimestampFixture().automaton, std::move(dummyTimedWord));
      //NOTE: 3.3 - 2.1 is 1.2, but this is evaluated as 1.1999999999999997 < 1.2, so the fourth event is also matched.
      //BOOST_CHECK_EQUAL(resultVec.size(), 1);
      BOOST_CHECK_EQUAL(resultVec.front().index, 2);
      BOOST_CHECK_EQUAL(resultVec.front().timestamp, 2.1);
    }
  BOOST_AUTO_TEST_SUITE_END()
}

BOOST_AUTO_TEST_SUITE(BooleanMonitorConjunctionTest)

using TA = NonParametricTA<int>;
using TAState = NonParametricTAState<int>;

// An unobservable action without timing constraints
static constexpr Action immediate = -1;

// Make an automaton for the given sequence of actions, where each unobservableActionID takes one time unit
static TA makeSequence(const std::vector<Action> &actions) {
  TA automaton;
  automaton.clockVariableSize = 1;
  automaton.states.push_back(std::make_shared<TAState>(actions.empty()));
  automaton.initialStates = {automaton.states.front()};
  for (std::size_t i = 0; i < actions.size(); ++i) {
    automaton.states.push_back(std::make_shared<TAState>(i + 1 == actions.size()));
    std::vector<TimingConstraint> guard;
    if (actions[i] == unobservableActionID) {
      guard.push_back(ConstraintMaker(0) == 1);
    }
    const Action action = actions[i] == immediate ? unobservableActionID : actions[i];
    automaton.states[i]->next[action].push_back({{}, {}, {}, {0}, guard, automaton.states[i + 1]});
  }
  return automaton;
}

// Return the timestamps of the matches of the conjunction for the events of action 0 at 1 and 3
static std::vector<double> matches(const std::vector<Action> &left, const std::vector<Action> &right) {
  auto observer = std::make_shared<DummyBooleanMonitorObserver<int>>();
  {
    NonSymbolic::BooleanMonitor<int> monitor(conjunction(makeSequence(left), makeSequence(right)));
    monitor.addObserver(observer);
    monitor.notify({0, {}, {}, 1});
    monitor.notify({0, {}, {}, 3});
  }
  std::vector<double> timestamps;
  for (const auto &result: observer->resultVec) {
    timestamps.push_back(result.timestamp);
  }
  return timestamps;
}

BOOST_AUTO_TEST_CASE(unobservableTransitions)
{
  constexpr Action wait = unobservableActionID;
  const auto check = [](const std::vector<Action> &left, const std::vector<Action> &right,
                        const std::vector<double> &expected) {
    const auto result = matches(left, right);
    BOOST_CHECK_EQUAL_COLLECTIONS(result.begin(), result.end(), expected.begin(), expected.end());
    const auto swapped = matches(right, left);
    BOOST_CHECK_EQUAL_COLLECTIONS(swapped.begin(), swapped.end(), expected.begin(), expected.end());
  };
  check({wait, 0}, {0}, {1});
  check({0, wait, wait, 0}, {0, wait, 0}, {3});
  // Both of them must finish at the same time
  check({0, wait}, {0}, {});
  check({0, wait, wait}, {0, wait}, {});
  check({0, wait}, {0, wait}, {2});
  // An unobservable transition without timing constraints is not delayed by the other
  check({0, immediate, wait, immediate}, {0, immediate, wait, immediate}, {2});
  check({0, immediate}, {0, wait}, {});
}

BOOST_AUTO_TEST_CASE(lowerBoundOfUnobservableTransition)
{
  auto automaton = makeSequence({immediate});
  auto &guard = automaton.states[0]->next[unobservableActionID].front().guard;
  guard = {ConstraintMaker(0) <= 1};
  BOOST_CHECK_NO_THROW(NonSymbolic::BooleanMonitor<int>{automaton});
  guard = {ConstraintMaker(0) >= 1};
  BOOST_CHECK_THROW(NonSymbolic::BooleanMonitor<int>{automaton}, std::runtime_error);
  guard = {ConstraintMaker(0) >= 1, ConstraintMaker(0) == 1};
  BOOST_CHECK_NO_THROW(NonSymbolic::BooleanMonitor<int>{automaton});
}

BOOST_AUTO_TEST_SUITE_END()
