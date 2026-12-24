#pragma once

#include "automaton.hh"
#include "common_types.hh"
#include "parametric_timing_constraint.hh"
#include <algorithm>
#include <boost/unordered_map.hpp>
#include <memory>
#include <ostream>
#include <ppl.hh>
#include <tuple>
#include <unordered_map>
#include <utility>
#include <vector>

/*!
 * @brief Compute the disjunction of two timed automata.
 *
 * @param[in] left   The first (left-hand) timed automaton.
 * @param[in] right  The second (right-hand) timed automaton.
 * @return A TimedAutomaton representing the logical disjunction (union) of the two input automata.
 */
template <typename StringConstraint, typename NumberConstraint, typename TimingConstraint, typename Update>
TimedAutomaton<StringConstraint, NumberConstraint, TimingConstraint, Update>
disjunction(TimedAutomaton<StringConstraint, NumberConstraint, TimingConstraint, Update> &&left,
            TimedAutomaton<StringConstraint, NumberConstraint, TimingConstraint, Update> &&right) {
  // Juxtapose two automata
  left.clockVariableSize = std::max(left.clockVariableSize, right.clockVariableSize);
  left.stringVariableSize = std::max(left.stringVariableSize, right.stringVariableSize);
  left.numberVariableSize = std::max(left.numberVariableSize, right.numberVariableSize);
  left.states.reserve(left.states.size() + right.states.size());
  std::move(right.states.begin(), right.states.end(), std::back_inserter(left.states));
  left.initialStates.reserve(left.initialStates.size() + right.initialStates.size());
  std::move(right.initialStates.begin(), right.initialStates.end(), std::back_inserter(left.initialStates));

  return left;
}

/*!
 * @brief Compute the intersection of two timed automata.
 *
 * We take the intersection of two timed automata by taking a product of them.
 * @note We assume that the string and number variables and timing parameters are global,
 *       i.e., they are shared between the two automata. In contrast, the clock variables are local to each automaton.
 * @note For each event, both guards are evaluated first, and then the left and right updates are executed in this order.
 * @note An unobservable transition moves only one of the automata. Since both automata must finish at the same time, we
 *       use one more clock variable for each automaton for the time since its latest transition.
 * @note Without timing parameters, the monitors take an unobservable transition immediately unless its guard has an
 *       equality constraint. We use the same clock variables so that the other automaton does not delay it.
 *
 * @param[in] left   The first (left-hand) timed automaton.
 * @param[in] right  The second (right-hand) timed automaton.
 * @return A TimedAutomaton representing the intersection of two automata.
 */
template <typename StringConstraint, typename NumberConstraint, typename TimingConstraint, typename Update>
TimedAutomaton<StringConstraint, NumberConstraint, TimingConstraint, Update>
conjunction(const TimedAutomaton<StringConstraint, NumberConstraint, TimingConstraint, Update> &left,
            const TimedAutomaton<StringConstraint, NumberConstraint, TimingConstraint, Update> &right) {
  using State = AutomatonState<StringConstraint, NumberConstraint, TimingConstraint, Update>;
  using Transition = AutomatonTransition<StringConstraint, NumberConstraint, TimingConstraint, Update>;
  using StatePtr = std::shared_ptr<State>;
  // Create a new automaton for the intersection
  TimedAutomaton<StringConstraint, NumberConstraint, TimingConstraint, Update> result;
  const auto hasUnobservable = [](const auto &automaton) {
    return std::any_of(automaton.states.begin(), automaton.states.end(),
                       [](const auto &state) { return state->next.find(unobservableActionID) != state->next.end(); });
  };
  const bool useLatestClocks = hasUnobservable(left) || hasUnobservable(right);
  // The clock variables for the time since the latest transition of each automaton
  const VariableID leftLatestClock = left.clockVariableSize + right.clockVariableSize;
  const VariableID rightLatestClock = leftLatestClock + 1;
  result.clockVariableSize = left.clockVariableSize + right.clockVariableSize + (useLatestClocks ? 2 : 0);
  result.stringVariableSize = std::max(left.stringVariableSize, right.stringVariableSize);
  result.numberVariableSize = std::max(left.numberVariableSize, right.numberVariableSize);
  if constexpr (std::is_same_v<TimingConstraint, ParametricTimingConstraint>) {
    result.parameterSize = left.parameterSize;
  }
  result.initialStates.reserve(left.initialStates.size() * right.initialStates.size());

  // The kinds of the states of the product automaton
  enum class Kind {
    // It is final if both states are final
    NORMAL,
    // It is final and has no successors
    ONLY_FINAL,
    // It is not final even if both states are final
    NON_FINAL
  };
  // Create a map to hold the states of the product automaton
  std::unordered_map<State *, std::pair<StatePtr, StatePtr>> stateMap;
  boost::unordered_map<std::tuple<State *, State *, int>, StatePtr> reverseStateMap;
  std::vector<StatePtr> waitingStates;
  waitingStates.reserve(left.states.size() * right.states.size());
  // Return the state of the product automaton. We create it if it does not exist
  const auto getState = [&](const StatePtr &leftState, const StatePtr &rightState, Kind kind) {
    auto &state = reverseStateMap[std::make_tuple(leftState.get(), rightState.get(), static_cast<int>(kind))];
    if (!state) {
      state = std::make_shared<State>(kind != Kind::NON_FINAL && leftState->isMatch && rightState->isMatch);
      // The transitions do not own their targets
      result.states.push_back(state);
      if (kind != Kind::ONLY_FINAL) {
        stateMap[state.get()] = {leftState, rightState};
        waitingStates.push_back(state);
      }
    }
    return state;
  };

  // Adjust the guard of each automaton to the clock variables of the product automaton
  const auto liftGuard = [&](const TimingConstraint &guard, bool isLeft) {
    if constexpr (std::is_same_v<TimingConstraint, ParametricTimingConstraint>) {
      const std::size_t dimension = result.parameterSize + result.clockVariableSize;
      if (isLeft) {
        return adjustDimension(guard, dimension);
      }
      return adjustDimension(shift(adjustDimension(guard, result.parameterSize + right.clockVariableSize),
                                   left.clockVariableSize, result.parameterSize),
                             dimension);
    } else {
      return isLeft ? guard : shift(guard, left.clockVariableSize);
    }
  };
  // The guard that the clock variable is zero
  const auto isZero = [&](VariableID clock) {
    if constexpr (std::is_same_v<TimingConstraint, ParametricTimingConstraint>) {
      TimingConstraint guard(result.parameterSize + result.clockVariableSize);
      guard.add_constraint(Parma_Polyhedra_Library::Variable(result.parameterSize + clock) == 0);
      return guard;
    } else {
      return TimingConstraint{ConstraintMaker(clock) == 0};
    }
  };
  // Append the clock variables reset by a transition of one of the automata
  const auto appendResetVars = [&](std::vector<VariableID> &resetVars, const Transition &transition, bool isLeft) {
    for (const VariableID var: transition.resetVars) {
      resetVars.push_back(isLeft ? var : var + left.clockVariableSize);
    }
    if (useLatestClocks) {
      resetVars.push_back(isLeft ? leftLatestClock : rightLatestClock);
    }
  };
  const auto append = [](auto &to, const auto &from) { to.insert(to.end(), from.begin(), from.end()); };

  // Create the initial states of the product automaton
  for (const auto &leftInitial: left.initialStates) {
    for (const auto &rightInitial: right.initialStates) {
      result.initialStates.push_back(getState(leftInitial, rightInitial, Kind::NORMAL));
    }
  }

  // Process the waiting states
  while (!waitingStates.empty()) {
    const auto currentState = waitingStates.back();
    waitingStates.pop_back();
    const auto [leftState, rightState] = stateMap.at(currentState.get());

    // For the observable actions, both automata move together
    for (const auto &[label, leftTransitions]: leftState->next) {
      const auto it = rightState->next.find(label);
      if (label == unobservableActionID || it == rightState->next.end()) {
        continue;
      }
      for (const auto &leftTransition: leftTransitions) {
        for (const auto &rightTransition: it->second) {
          Transition transition = leftTransition;
          append(transition.stringConstraints, rightTransition.stringConstraints);
          append(transition.numConstraints, rightTransition.numConstraints);
          append(transition.update.stringUpdate, rightTransition.update.stringUpdate);
          append(transition.update.numberUpdate, rightTransition.update.numberUpdate);
          transition.resetVars.clear();
          appendResetVars(transition.resetVars, leftTransition, true);
          appendResetVars(transition.resetVars, rightTransition, false);
          transition.guard = liftGuard(leftTransition.guard, true) && liftGuard(rightTransition.guard, false);
          transition.target = getState(leftTransition.target.lock(), rightTransition.target.lock(), Kind::NORMAL);
          currentState->next[label].push_back(std::move(transition));
        }
      }
    }

    // For the unobservable action, only one of the automata moves
    for (const bool isLeft: {true, false}) {
      const auto &movingState = isLeft ? leftState : rightState;
      const auto it = movingState->next.find(unobservableActionID);
      if (it == movingState->next.end()) {
        continue;
      }
      for (const auto &original: it->second) {
        Transition transition = original;
        transition.resetVars.clear();
        appendResetVars(transition.resetVars, original, isLeft);
        transition.guard = liftGuard(original.guard, isLeft);
        if constexpr (!std::is_same_v<TimingConstraint, ParametricTimingConstraint>) {
          // Guards with a lower bound but no equality are not supported by the monitors. We keep them to be rejected
          if (!hasEquality(original.guard) && !hasLowerBound(original.guard)) {
            transition.guard = transition.guard && isZero(isLeft ? leftLatestClock : rightLatestClock);
          }
        }
        const auto leftTarget = isLeft ? original.target.lock() : leftState;
        const auto rightTarget = isLeft ? rightState : original.target.lock();
        auto &transitions = currentState->next[unobservableActionID];
        if (!leftTarget->isMatch || !rightTarget->isMatch) {
          transition.target = getState(leftTarget, rightTarget, Kind::NORMAL);
          transitions.push_back(std::move(transition));
          continue;
        }
        // It is a match only if the other automaton finished at the same time
        Transition finalTransition = transition;
        finalTransition.guard = transition.guard && isZero(isLeft ? rightLatestClock : leftLatestClock);
        finalTransition.target = getState(leftTarget, rightTarget, Kind::ONLY_FINAL);
        transitions.push_back(std::move(finalTransition));
        if (!leftTarget->next.empty() || !rightTarget->next.empty()) {
          transition.target = getState(leftTarget, rightTarget, Kind::NON_FINAL);
          transitions.push_back(std::move(transition));
        }
      }
    }
  }

  return result;
}

/*!
 * @brief Check if the given automaton accepts the empty word.
 *
 * @param[in] automaton The timed automaton to check.
 * @return True if the automaton accepts the empty word, false otherwise.
 */
template <typename StringConstraint, typename NumberConstraint, typename TimingConstraint, typename Update>
bool acceptsEmptyWord(const TimedAutomaton<StringConstraint, NumberConstraint, TimingConstraint, Update> &automaton) {
  // Check if there is an initial state that is also a final state
  for (const auto &state: automaton.initialStates) {
    if (state->isMatch) {
      return true; // The automaton accepts the empty word
    }
  }
  return false; // No initial state is a final state
}

/*!
 * @brief Compute the concatenation of two timed automata.
 *
 * @param[in] left   The first (left-hand) timed automaton.
 * @param[in] right  The second (right-hand) timed automaton.
 * @return A TimedAutomaton representing the concatenation of two automata.
 */
template <typename StringConstraint, typename NumberConstraint, typename TimingConstraint, typename Update>
TimedAutomaton<StringConstraint, NumberConstraint, TimingConstraint, Update>
concatenate(TimedAutomaton<StringConstraint, NumberConstraint, TimingConstraint, Update> &&left,
            TimedAutomaton<StringConstraint, NumberConstraint, TimingConstraint, Update> &&right) {
  // Concatenate two automata
  left.clockVariableSize = std::max(left.clockVariableSize, right.clockVariableSize);
  left.stringVariableSize = std::max(left.stringVariableSize, right.stringVariableSize);
  left.numberVariableSize = std::max(left.numberVariableSize, right.numberVariableSize);

  std::vector<std::shared_ptr<AutomatonState<StringConstraint, NumberConstraint, TimingConstraint, Update>>>
      removedStates;
  removedStates.reserve(left.states.size());
  std::vector<std::shared_ptr<AutomatonState<StringConstraint, NumberConstraint, TimingConstraint, Update>>>
      leftFinalStates;
  leftFinalStates.reserve(left.states.size());
  for (const auto &state: left.states) {
    if (state->isMatch) {
      leftFinalStates.push_back(state);
      // The left final state is removed if it has no successor
      if (state->next.empty()) {
        removedStates.push_back(state);
      }
    }
  }

  // For any transition to the left final state, we make a transition with the same meta data to the right initial
  // state
  for (const auto &source: left.states) {
    for (auto &[label, transitions]: source->next) {
      std::vector<AutomatonTransition<StringConstraint, NumberConstraint, TimingConstraint, Update>> newTransitions;
      for (auto it = transitions.begin(); it != transitions.end();) {
        if (it->target.lock()->isMatch) {
          for (auto &ri: right.initialStates) {
            // Create a new transition to the initial state of the right automaton
            // We need to reset all clock variables
            std::vector<VariableID> resetVars;
            resetVars.reserve(right.clockVariableSize);
            for (VariableID i = 0; i < right.clockVariableSize; ++i) {
              resetVars.push_back(i);
            }
            newTransitions.push_back({it->stringConstraints, it->numConstraints, it->update, resetVars, it->guard, ri});
          }
          // If the target state has no successor, we remove it
          if (it->target.lock()->next.empty()) {
            it = transitions.erase(it);
          } else {
            ++it;
          }
        } else {
          ++it;
        }
      }
      // Add the new transitions to the left automaton
      transitions.reserve(transitions.size() + newTransitions.size());
      std::move(newTransitions.begin(), newTransitions.end(), std::back_inserter(transitions));
    }
  }

  // If the left automaton accepts the empty word, we need to add the right initial states as the initial states
  if (acceptsEmptyWord(left)) {
    left.initialStates.reserve(left.initialStates.size() + right.initialStates.size());
    std::move(right.initialStates.begin(), right.initialStates.end(), std::back_inserter(left.initialStates));
  }

  // Make the left final states non-final
  for (const auto &state: leftFinalStates) {
    state->isMatch = false;
  }
  // Remove the unnecessary states
  for (const auto &state: removedStates) {
    left.states.erase(std::remove(left.states.begin(), left.states.end(), state), left.states.end());
    left.initialStates.erase(std::remove(left.initialStates.begin(), left.initialStates.end(), state),
                             left.initialStates.end());
  }

  // Move the right states to left
  left.states.reserve(left.states.size() + right.states.size());
  std::move(right.states.begin(), right.states.end(), std::back_inserter(left.states));

  // For each transition, we update the dimensions of the guard
  for (const auto &sourceState: left.states) {
    for (auto &[label, transitions]: sourceState->next) {
      for (auto &transition: transitions) {
        // Update the guard to include the new clock variable
        if constexpr (std::is_same_v<TimingConstraint, std::vector<::TimingConstraint>>) {
          transition.guard = adjustDimension(transition.guard, left.clockVariableSize);
        } else if constexpr (std::is_same_v<TimingConstraint, ParametricTimingConstraint>) {
          transition.guard = adjustDimension(transition.guard, left.clockVariableSize + left.parameterSize);
        }
      }
    }
  }

  return left;
}

/*!
 * @brief Compute the automaton that accepts the empty string or the words accepted by the given timed automaton.
 *
 * @param[in] given The given timed automaton.
 * @return A TimedAutomaton recognizing the empty string or the words accepted by the given automaton.
 */
template <typename StringConstraint, typename NumberConstraint, typename TimingConstraint, typename Update>
TimedAutomaton<StringConstraint, NumberConstraint, TimingConstraint, Update>
emptyOr(TimedAutomaton<StringConstraint, NumberConstraint, TimingConstraint, Update> &&given) {
  // Create a new initial state that is also a final state and has no outgoing transitions.
  auto newInitialState =
      std::make_shared<AutomatonState<StringConstraint, NumberConstraint, TimingConstraint, Update>>(true);
  given.states.push_back(newInitialState);
  given.initialStates.push_back(std::move(newInitialState));

  return given;
}

/*!
 * @brief Compute the Kleene-Plus of the given timed automaton.
 *
 * @param[in] given The given timed automaton.
 * @return A TimedAutomaton representing the concatenation of two automata.
 */
template <typename StringConstraint, typename NumberConstraint, typename TimingConstraint, typename Update>
TimedAutomaton<StringConstraint, NumberConstraint, TimingConstraint, Update>
plus(TimedAutomaton<StringConstraint, NumberConstraint, TimingConstraint, Update> &&given) {
  // For each transition to the final state, we duplicate it and make a transition to the initial state
  for (const auto &sourceState: given.states) {
    for (auto &[label, transitions]: sourceState->next) {
      std::vector<AutomatonTransition<StringConstraint, NumberConstraint, TimingConstraint, Update>> newTransitions;

      for (const auto &transition: transitions) {
        if (transition.target.lock()->isMatch) {
          // If this transition leads to a final state, duplicate it to also lead to all initial states
          for (auto &initialState: given.initialStates) {
            // Create a new transition to the initial state
            // We need to reset all clock variables
            std::vector<VariableID> resetVars;
            resetVars.reserve(given.clockVariableSize);
            for (VariableID i = 0; i < given.clockVariableSize; ++i) {
              resetVars.push_back(i);
            }
            newTransitions.push_back({transition.stringConstraints, transition.numConstraints, transition.update,
                                      resetVars, transition.guard, initialState});
          }
        }
      }

      // Add the new transitions
      transitions.reserve(transitions.size() + newTransitions.size());
      std::move(newTransitions.begin(), newTransitions.end(), std::back_inserter(transitions));
    }
  }

  return given;
}

/*!
 * @brief Compute the Kleene-Star of the given timed automaton.
 *
 * @param[in] given The given timed automaton.
 * @return A TimedAutomaton representing the Kleene-Star of the given automaton.
 */
template <typename StringConstraint, typename NumberConstraint, typename TimingConstraint, typename Update>
TimedAutomaton<StringConstraint, NumberConstraint, TimingConstraint, Update>
star(TimedAutomaton<StringConstraint, NumberConstraint, TimingConstraint, Update> &&given) {
  return emptyOr(plus(std::move(given)));
}

/*!
 * @brief Compute the time restriction of the given timed automaton.
 *
 * @param[in] given The given timed automaton.
 * @param[in] guard The timing constraint that restricts the time.
 * @return A TimedAutomaton with the new timing constraint on the total elapsed time.
 */
template <typename StringConstraint, typename NumberConstraint, typename TimingConstraint, typename Update>
TimedAutomaton<StringConstraint, NumberConstraint, TimingConstraint, Update>
timeRestriction(TimedAutomaton<StringConstraint, NumberConstraint, TimingConstraint, Update> &&given,
                TimingConstraint guard) {
  given.clockVariableSize += 1; // Add a new clock variable for the time restriction

  bool acceptEmpty = acceptsEmptyWord(given);

  if constexpr (std::is_same_v<TimingConstraint, std::vector<::TimingConstraint>>) {
    TimingValuation clockValuation(given.clockVariableSize, 0);
    acceptEmpty = acceptEmpty && eval(clockValuation, guard);
  }
  if constexpr (std::is_same_v<TimingConstraint, ParametricTimingConstraint>) {
    Parma_Polyhedra_Library::Variable var{given.parameterSize + given.clockVariableSize - 1};
    Parma_Polyhedra_Library::NNC_Polyhedron clockValuation{given.parameterSize + given.clockVariableSize};
    clockValuation.add_constraint(var == 0);
    clockValuation.intersection_assign(guard);
    acceptEmpty = acceptEmpty && !clockValuation.is_empty();
  }

  // Add a new final state that has no outgoing transitions and add transitions to this state from all transitions to
  // the original final states.
  auto newFinalState =
      std::make_shared<AutomatonState<StringConstraint, NumberConstraint, TimingConstraint, Update>>(true);
  given.states.push_back(newFinalState);
  if constexpr (std::is_same_v<TimingConstraint, std::vector<::TimingConstraint>>) {
    guard = adjustDimension(guard, given.clockVariableSize); // Adjust the guard to include the new clock variable
  }
  if constexpr (std::is_same_v<TimingConstraint, ParametricTimingConstraint>) {
    guard = adjustDimension(guard, given.parameterSize +
                                       given.clockVariableSize); // Adjust the guard to include the new clock variable
  }

  // For each transition, we update the dimensions of the guard
  for (const auto &sourceState: given.states) {
    for (auto &[label, transitions]: sourceState->next) {
      std::vector<AutomatonTransition<StringConstraint, NumberConstraint, TimingConstraint, Update>> newTransitions;
      for (auto it = transitions.begin(); it != transitions.end();) {
        // Update the guard to include the new clock variable
        if constexpr (std::is_same_v<TimingConstraint, std::vector<::TimingConstraint>>) {
          it->guard = adjustDimension(it->guard, given.clockVariableSize);
        }
        if constexpr (std::is_same_v<TimingConstraint, ParametricTimingConstraint>) {
          it->guard = adjustDimension(it->guard, given.parameterSize + given.clockVariableSize);
        }
        // If the target state is a final state, we add a transition to the new final state
        if (it->target.lock()->isMatch) {
          newTransitions.push_back({it->stringConstraints, it->numConstraints, it->update, it->resetVars,
                                    guard && it->guard, // Combine the original guard with the new time restriction
                                    newFinalState});
          // If the target state has no successor, we remove it
          if (it->target.lock()->next.empty()) {
            it = transitions.erase(it);
          } else {
            ++it;
          }
        } else {
          ++it; // If not a final state, just move to the next transition
        }
      }
      // Add the new transitions to the source state
      transitions.reserve(transitions.size() + newTransitions.size());
      std::move(newTransitions.begin(), newTransitions.end(), std::back_inserter(transitions));
    }
  }

  // Remove the original final states with no outgoing transitions
  for (auto it = given.states.begin(); it != given.states.end();) {
    if ((*it)->isMatch && (*it)->next.empty() && *it != newFinalState) {
      given.initialStates.erase(std::remove(given.initialStates.begin(), given.initialStates.end(), *it),
                                given.initialStates.end());
      it = given.states.erase(it);
    } else {
      ++it;
    }
  }

  // Make the original final states non-final
  for (auto &state: given.states) {
    if (state != newFinalState && state->isMatch) {
      state->isMatch = false;
    }
  }

  return acceptEmpty ? emptyOr(std::move(given)) : given;
}

/*!
 * @brief Skip certain sets of actions.
 *
 * This function adds a self-loop transition for each action in the ignored set,
 *
 * @param[in] given The given timed automaton.
 * @param[in] ignored The set of actions to ignore.
 * @return A TimedAutomaton with the specified actions ignored.
 */
template <typename StringConstraint, typename NumberConstraint, typename TimingConstraint, typename Update>
TimedAutomaton<StringConstraint, NumberConstraint, TimingConstraint, Update>
ignoreActions(TimedAutomaton<StringConstraint, NumberConstraint, TimingConstraint, Update> &&given,
              const std::vector<Action> &ignored) {
  // Add a self-loop transition for each ignored action
  for (const auto &state: given.states) {
    for (const auto &action: ignored) {
      // Self-loop with no constraints or updates
      AutomatonTransition<StringConstraint, NumberConstraint, TimingConstraint, Update> transition;
      transition.target = state;
      state->next[action].push_back(transition);
    }
  }

  return given;
}

/*!
 * @brief Add a timing constraint to all transitions in the given automaton.
 *
 * This function adds the specified timing constraint to all transitions in the automaton.
 * The constraint is combined with the existing guard using logical AND.
 *
 * @param[in,out] automaton The timed automaton to modify.
 * @param[in] constraint The timing constraint to add to all transitions.
 * @return A reference to the modified automaton.
 */
template <typename StringConstraint, typename NumberConstraint, typename TimingConstraint, typename Update>
TimedAutomaton<StringConstraint, NumberConstraint, TimingConstraint, Update> &
addConstraintToAllTransitions(TimedAutomaton<StringConstraint, NumberConstraint, TimingConstraint, Update> &automaton,
                              const TimingConstraint &constraint) {

  TimingConstraint adjustedConstraint = constraint;
  // Ensure the constraint has the correct dimension for the automaton
  if constexpr (std::is_same_v<TimingConstraint, std::vector<::TimingConstraint>>) {
    adjustedConstraint = adjustDimension(constraint, automaton.clockVariableSize);
  } else if constexpr (std::is_same_v<TimingConstraint, ParametricTimingConstraint>) {
    adjustedConstraint = adjustDimension(constraint, automaton.parameterSize + automaton.clockVariableSize);
  }

  // Iterate through all states in the automaton
  for (const auto &state: automaton.states) {
    // Iterate through all transitions for each action
    for (auto &[action, transitions]: state->next) {
      // Add the constraint to each transition
      for (auto &transition: transitions) {
        // Combine the existing guard with the new constraint using logical AND
        transition.guard = transition.guard && adjustedConstraint;
      }
    }
  }

  return automaton;
}

/*!
 * @brief Add a timing constraint to all transitions in the given automaton.
 *
 * This function adds the specified timing constraint to all transitions in the automaton.
 * The constraint is combined with the existing guard using logical AND.
 *
 * @param[in,out] automaton The timed automaton to modify.
 * @param[in] constraint The timing constraint to add to all transitions.
 * @return A reference to the modified automaton.
 */
template <typename StringConstraint, typename NumberConstraint, typename TimingConstraint, typename Update>
TimedAutomaton<StringConstraint, NumberConstraint, TimingConstraint, Update> &
adjustAllDimensions(TimedAutomaton<StringConstraint, NumberConstraint, TimingConstraint, Update> &&automaton) {

  std::size_t totalDimension = automaton.clockVariableSize;
  if constexpr (std::is_same_v<TimingConstraint, ParametricTimingConstraint>) {
    totalDimension += automaton.parameterSize;
  }

  for (const auto &state: automaton.states) {
    for (auto &[action, transitions]: state->next) {
      for (auto &transition: transitions) {
        transition.guard = adjustDimension(transition.guard, totalDimension);
      }
    }
  }

  return automaton;
}