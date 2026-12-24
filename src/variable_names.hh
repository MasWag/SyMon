#pragma once

#include <string>
#include <vector>

/*!
  @brief Names of the variables declared in a specification, in the order of their IDs
 */
struct VariableNames {
  std::vector<std::string> strings;
  std::vector<std::string> numbers;
  std::vector<std::string> parameters;
};
