#define BOOST_GRAPH_USE_SPIRIT_PARSER // for header only

#include "automaton_parser.hh"
#include "symon_parser.hh"

#include <boost/program_options.hpp>

#include "boolean_monitor.hh"
#include "data_parametric_monitor.hh"
#include "jsonl_printer.hh"
#include "jsonl_word_parser.hh"
#include "parametric_monitor.hh"
#include "ppl_rational.hh"
#include "printer.hh"

using namespace boost::program_options;
using namespace boost;
using namespace NonSymbolic;
using namespace std;

using boost::operator>>;
using NonSymbolic::operator>>;
using std::operator>>;
using ::operator>>;

using boost::operator<<;
using NonSymbolic::operator<<;
using std::operator<<;
using ::operator<<;

//! @brief Format of the timed word and the result
enum class Format { TEXT, JSONL };

//! @brief Options on the syntax and the formats
struct ExecuteOptions {
  //! @brief Use the new syntax of the specification
  bool useNewSyntax = false;
  //! @brief What to do with an event that is not in the signature
  UnknownEventPolicy unknownEvents = UnknownEventPolicy::WARN;
  Format inputFormat = Format::TEXT;
  Format outputFormat = Format::TEXT;
};

/*!
 * @brief Execute the monitoring procedure
 *
 * @param [in] timedAutomatonFileName filename of the timed automaton
 * @param [in] signatureFileName filename of the sugnature
 * @param [in] timedWordFileName filename of the timed word. When it is "stdin", the monitor reads from standard input.
 * @param [in] options the options on the syntax and the formats
 */
template <typename TAType, typename BoostTAType, typename Number, typename Timestamp, typename Monitor,
          typename Printer, typename StringConstraint, typename NumberConstraint, typename TimingConstraintType,
          typename UpdateType>
int execute(const std::string &timedAutomatonFileName, const std::string &signatureFileName,
            const std::string &timedWordFileName, const ExecuteOptions &options) {
  TAType TA;
  Signature signature;
  VariableNames variableNames;

  // Open the automaton file
  std::ifstream taStream(timedAutomatonFileName);
  if (taStream.fail()) {
    std::cerr << "Error: " << strerror(errno) << " " << timedAutomatonFileName.c_str() << std::endl;
    return 1;
  }

  if (options.useNewSyntax) {
    // Use the new syntax parser
    SymonParser<StringConstraint, NumberConstraint, TimingConstraintType, UpdateType> parser;
    try {
      parser.parse(taStream);
    } catch (const std::runtime_error &e) {
      std::cerr << "Error during parsing " << timedAutomatonFileName.c_str() << "\n" << e.what() << std::endl;
      return 1;
    }

    TA = parser.getAutomaton();
    parser.setGlobalData(TA);

    signature = parser.makeSignature();
    variableNames = parser.getVariableNames();
  } else {
    // Use the old syntax parser
    BoostTAType BoostTA;
    parseBoostTA(taStream, BoostTA);
    convBoostTA(BoostTA, TA);

    // read signature file
    std::fstream signatureStream(signatureFileName);
    if (signatureStream.fail()) {
      std::cerr << "Error: " << strerror(errno) << " " << signatureFileName.c_str() << std::endl;
      return 1;
    }
    signature = Signature(signatureStream);
  }

  // construct Monitor and Printer
  std::shared_ptr<Monitor> monitor;
  try {
    monitor = std::make_shared<Monitor>(TA);
  } catch (const std::runtime_error &e) {
    std::cerr << "Error: " << timedAutomatonFileName.c_str() << ": " << e.what() << std::endl;
    return 1;
  }
  std::shared_ptr<Observer<typename Monitor::Data>> printer;
  if (options.outputFormat == Format::JSONL) {
    try {
      printer = std::make_shared<JsonlPrinter<typename Monitor::Data>>(std::cout, variableNames);
    } catch (const std::runtime_error &e) {
      std::cerr << "Error: " << timedAutomatonFileName.c_str() << ": " << e.what() << std::endl;
      return 1;
    }
  } else {
    printer = std::make_shared<Printer>();
  }

  // construct TimedWordSource
  std::fstream timedWordFileStream;
  if (timedWordFileName != "stdin") {
    timedWordFileStream.open(timedWordFileName);
    if (timedWordFileStream.fail()) {
      std::cerr << "Error: " << strerror(errno) << " " << timedWordFileName.c_str() << std::endl;
      return 1;
    }
  }
  std::istream &timedWordStream = timedWordFileName == "stdin" ? std::cin : timedWordFileStream;
  std::unique_ptr<TimedWordSource<Number, Timestamp>> timedWordParser;
  if (options.inputFormat == Format::JSONL) {
    try {
      timedWordParser =
          std::make_unique<JsonlWordParser<Number, Timestamp>>(timedWordStream, signature, options.unknownEvents);
    } catch (const std::runtime_error &e) {
      std::cerr << "Error: " << timedAutomatonFileName.c_str() << ": " << e.what() << std::endl;
      return 1;
    }
  } else {
    timedWordParser =
        std::make_unique<TimedWordParser<Number, Timestamp>>(timedWordStream, signature, options.unknownEvents);
  }

  // construct TimedWordSubject
  TimedWordSubject<Number, Timestamp> timedWordSubject(std::move(timedWordParser));
  timedWordSubject.addObserver(monitor);
  // We add the printer after all the validation because the monitor can report matches also in its destructor
  monitor->addObserver(printer);

  // monitor all
  try {
    timedWordSubject.parseAndSubjectAll();
    monitor->finish();
  } catch (const TimedWordParseError &e) {
    // The destructor of the monitor explores the unobservable transitions at the end of the timed word. We must not
    // report such matches because the timed word did not end here.
    monitor->deleteObserver(printer);
    std::cout.flush();
    std::cerr << "Error: " << timedWordFileName.c_str() << ": " << e.what() << std::endl;
    return 1;
  } catch (const std::runtime_error &e) {
    // The monitor cannot evaluate a guard
    monitor->deleteObserver(printer);
    std::cout.flush();
    std::cerr << "Error: " << timedAutomatonFileName.c_str() << ": " << e.what() << std::endl;
    return 1;
  }
  return 0;
}

int main(int argc, char *argv[]) {
  using Number = double;
#ifdef NDEBUG
  const auto programName = "SyMon (release build)";
#else
#ifdef DEBUG
  const auto programName = "SyMon (debug build)";
#else
  const auto programName = "SyMon (unknown)";
#endif
#endif
  std::cin.tie(0);
  std::ios::sync_with_stdio(false);
  const auto errorHeader = "SyMon: ";

  const auto die = [&errorHeader](const char *message, int status) {
    std::cerr << errorHeader << message << std::endl;
    exit(status);
  };

  // visible options
  options_description visible("description of options");
  std::string signatureFileName;
  std::string timedWordFileName;
  std::string timedAutomatonFileName;
  std::string unknownEventsName;
  std::string inputFormatName;
  std::string outputFormatName;
  visible.add_options()("help,h", "help")("boolean,b", "non-parametric and  boolean mode")("dataparametric,d",
                                                                                           "data-parametric mode")(
      "parametric,p", "parametric mode")("new,n", "use the experimental syntax of SyMon")("version,V", "version")(
      "input,i", value<std::string>(&timedWordFileName)->default_value("stdin"), "input file of Timed Words")(
      "automaton,f", value<std::string>(&timedAutomatonFileName)->default_value(""), "input file of Timed Automaton")(
      "signature,s", value<std::string>(&signatureFileName)->default_value(""), "input file of signature")(
      "unknown-events", value<std::string>(&unknownEventsName)->default_value("warn"),
      "events not in the signature: skip them with a warning (warn) or reject the timed word (error)")(
      "input-format", value<std::string>(&inputFormatName)->default_value("text"),
      "format of Timed Words: text or jsonl (only with --new)")(
      "output-format", value<std::string>(&outputFormatName)->default_value("text"),
      "format of the result: text or jsonl (only with --new)");

  command_line_parser parser(argc, argv);
  parser.options(visible);
  variables_map vm;
  const auto parseResult = parser.run();
  store(parseResult, vm);
  notify(vm);

  if (vm.count("version")) {
    std::cout << "SyMon 0.0.2\n" << programName << std::endl;
    return 0;
  }
  if (timedAutomatonFileName.empty() || (signatureFileName.empty() && !vm.count("new")) || vm.count("help")) {
    std::cout << programName << " [OPTIONS] -f <automaton_file> -s <signature_file> (-i <timedword_file>)\n"
              << visible << std::endl;
    return 0;
  }
  if (vm.count("boolean") + vm.count("dataparametric") + vm.count("parametric") > 1) {
    die("only one mode can be specified!!", 1);
  }

  if (unknownEventsName != "warn" && unknownEventsName != "error") {
    die("--unknown-events must be warn or error", 1);
  }
  for (const auto &name: {inputFormatName, outputFormatName}) {
    if (name != "text" && name != "jsonl") {
      die("the input and output formats must be text or jsonl", 1);
    }
    if (name == "jsonl" && !vm.count("new")) {
      // The old syntax does not have the names of the fields and variables
      die("jsonl is available only with --new", 1);
    }
  }
  ExecuteOptions options;
  options.useNewSyntax = vm.count("new") > 0;
  options.unknownEvents = unknownEventsName == "error" ? UnknownEventPolicy::ERROR : UnknownEventPolicy::WARN;
  options.inputFormat = inputFormatName == "jsonl" ? Format::JSONL : Format::TEXT;
  options.outputFormat = outputFormatName == "jsonl" ? Format::JSONL : Format::TEXT;

  if (vm.count("new")) {
    // Use the new syntax parser
    if (vm.count("parametric")) {
      // parametric with new syntax
      return execute<ParametricTA, BoostPTA, PPLRational, PPLRational, ParametricMonitor, ParametricPrinter,
                     Symbolic::StringConstraint, Symbolic::NumberConstraint, ParametricTimingConstraint,
                     Symbolic::Update>(timedAutomatonFileName, signatureFileName, timedWordFileName, options);
    } else if (vm.count("dataparametric")) {
      // data parametric with new syntax
      return execute<DataParametricTA, DataParametricBoostTA, PPLRational, double, DataParametricMonitor,
                     DataParametricPrinter, Symbolic::StringConstraint, Symbolic::NumberConstraint,
                     std::vector<TimingConstraint>, Symbolic::Update>(timedAutomatonFileName, signatureFileName,
                                                                      timedWordFileName, options);
    } else {
      // boolean with new syntax
      return execute<NonParametricTA<Number>, NonParametricBoostTA<Number>, Number, double, BooleanMonitor<Number>,
                     BooleanPrinter<Number>, NonSymbolic::StringConstraint, NonSymbolic::NumberConstraint<Number>,
                     std::vector<TimingConstraint>, NonSymbolic::Update<Number>>(timedAutomatonFileName, signatureFileName,
                                                                         timedWordFileName, options);
    }
  } else if (vm.count("parametric")) {
    // parametric
    return execute<ParametricTA, BoostPTA, PPLRational, PPLRational, ParametricMonitor, ParametricPrinter,
                   Symbolic::StringConstraint, Symbolic::NumberConstraint, ParametricTimingConstraint,
                   Symbolic::Update>(timedAutomatonFileName, signatureFileName, timedWordFileName, options);
  } else if (vm.count("dataparametric")) {
    // data parametric
    return execute<DataParametricTA, DataParametricBoostTA, PPLRational, double, DataParametricMonitor,
                   DataParametricPrinter, Symbolic::StringConstraint, Symbolic::NumberConstraint,
                   std::vector<TimingConstraint>, Symbolic::Update>(timedAutomatonFileName, signatureFileName,
                                                                    timedWordFileName, options);
  } else {
    // boolean
    return execute<NonParametricTA<Number>, NonParametricBoostTA<Number>, Number, double, BooleanMonitor<Number>,
                   BooleanPrinter<Number>, NonSymbolic::StringConstraint, NonSymbolic::NumberConstraint<Number>,
                   std::vector<TimingConstraint>, NonSymbolic::Update<Number>>(timedAutomatonFileName, signatureFileName,
                                                                       timedWordFileName, options);
  }
  return 0;
}
