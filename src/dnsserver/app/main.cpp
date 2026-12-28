#include <signal.h>
#include <unistd.h>

#include <algorithm>
#include <cerrno>
#include <chrono>
#include <csignal>
#include <cstring>
#include <filesystem>
#include <format>
#include <iostream>
#include <iterator>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "config/config.hpp"
#include "config/configmgr.hpp"
#include "core/log.hpp"
#include "core/version.hpp"
#include "service/ctlsvc.hpp"

namespace {

using namespace nine;

struct Options {
  std::string conf_file = "9ns.yaml";
  std::string log_file = "stdout";
  std::string work_dir;
  std::vector<std::string> personal;
  bool personal_mode = false;
  bool check_config = false;
  bool help = false;
  bool verbose = false;
  bool version = false;
};

struct OptionSpec {
  std::string_view long_name;
  std::string_view short_name;
  std::string_view value_type;
  std::string_view description;
  std::string_view default_display;
  bool is_bool;
};

const std::vector<OptionSpec>& option_specs() {
  static const std::vector<OptionSpec> specs = {
      {"config", "c", "path", "Path to the config file.", "9ns.yaml", false},
      {"logfile", "l", "path",
       "Path to log file.  Special values include \"stdout\", \"stderr\", and \"syslog\".",
       "stdout", false},
      {"work-dir", "w", "path",
       "Path to the working directory.  It is applied before all other configuration is read, so "
       "all relative paths are relative to it.",
       "", false},
      {"check-config", "", "", "Check configuration, print errors to stdout, and quit.", "", true},
      {"help", "h", "", "Print this help message and quit.", "", true},
      {"verbose", "v", "", "Enable verbose logging.", "", true},
      {"version", "", "",
       "Print the version to stdout and quit.  Print a more detailed version description with -v.",
       "", true},
  };
  return specs;
}

void print_usage(std::string_view cmd, std::ostream& out) {
  auto specs = option_specs();
  std::sort(specs.begin(), specs.end(),
            [](const auto& a, const auto& b) { return a.long_name < b.long_name; });
  out << "Usage of " << cmd << ":\n";
  for (const auto& s : specs) {
    if (s.short_name.empty()) {
      if (s.value_type.empty()) {
        out << "  --" << s.long_name << "\n";
      } else {
        out << "  --" << s.long_name << "=" << s.value_type << "\n";
      }
    } else {
      if (s.value_type.empty()) {
        out << "  --" << s.long_name << "/-" << s.short_name << "\n";
      } else {
        out << "  --" << s.long_name << "=" << s.value_type << "/-" << s.short_name << " "
            << s.value_type << "\n";
      }
    }
    out << "    \t" << s.description;
    if (!s.is_bool && !s.default_display.empty()) {
      out << "  (Default value: \"" << s.default_display << "\")";
    }
    out << "\n";
  }
  out << "  personal <command>\n";
  out << "    \tSend a command to the running server over <config dir>/control.sock.\n";
  out << "    \tCommands: health, info, settings get, settings patch-dns (JSON on stdin)\n";
}

bool parse_bool_value(std::string_view v, bool& out) {
  if (v == "true" || v == "1" || v == "t" || v == "TRUE" || v == "True") {
    out = true;
    return true;
  }
  if (v == "false" || v == "0" || v == "f" || v == "FALSE" || v == "False") {
    out = false;
    return true;
  }
  return false;
}

bool parse_options(int argc, char** argv, Options& opts, std::string& error) {
  for (int i = 1; i < argc; ++i) {
    std::string_view arg = argv[i];
    if (arg.empty() || arg[0] != '-') {
      if (!opts.personal_mode) {
        if (arg != "personal") {
          error = std::format("unexpected argument: {}", arg);
          return false;
        }
        opts.personal_mode = true;
        continue;
      }
      opts.personal.emplace_back(arg);
      continue;
    }
    if (arg.size() < 2) {
      error = std::format("flag provided but not defined: {}", arg);
      return false;
    }
    std::string_view name = arg.substr(arg[1] == '-' ? 2 : 1);
    std::string_view value;
    bool has_value = false;
    if (const auto eq = name.find('='); eq != std::string_view::npos) {
      value = name.substr(eq + 1);
      name = name.substr(0, eq);
      has_value = true;
    }
    OptionSpec spec;
    bool found = false;
    for (const auto& s : option_specs()) {
      if (s.long_name == name || (!s.short_name.empty() && s.short_name == name)) {
        spec = s;
        found = true;
        break;
      }
    }
    if (!found) {
      error = std::format("flag provided but not defined: -{}", name);
      return false;
    }
    if (!spec.is_bool && !has_value) {
      if (i + 1 >= argc) {
        error = std::format("flag needs an argument: -{}", name);
        return false;
      }
      value = argv[++i];
      has_value = true;
    }
    if (spec.is_bool) {
      bool b = true;
      if (has_value && !parse_bool_value(value, b)) {
        error = std::format("invalid value for flag -{}", name);
        return false;
      }
      if (spec.long_name == "check-config")
        opts.check_config = b;
      else if (spec.long_name == "help")
        opts.help = b;
      else if (spec.long_name == "verbose")
        opts.verbose = b;
      else if (spec.long_name == "version")
        opts.version = b;
    } else {
      if (spec.long_name == "config")
        opts.conf_file = std::string(value);
      else if (spec.long_name == "logfile")
        opts.log_file = std::string(value);
      else if (spec.long_name == "work-dir")
        opts.work_dir = std::string(value);
    }
  }
  return true;
}

std::string personal_operation(const std::vector<std::string>& words) {
  if (words == std::vector<std::string>{"health"}) return "health";
  if (words == std::vector<std::string>{"info"}) return "info";
  if (words == std::vector<std::string>{"settings", "get"}) return "settings.get";
  if (words == std::vector<std::string>{"settings", "patch-dns"}) return "settings.patch_dns";
  return {};
}

int run_personal(const Options& opts) {
  const std::string op = personal_operation(opts.personal);
  if (op.empty()) {
    std::cerr << "usage: 9ns [--config=<path>] personal "
                 "health|info|settings get|settings patch-dns\n";
    return 2;
  }
  std::string body;
  if (op == "settings.patch_dns") {
    body.assign(std::istreambuf_iterator<char>(std::cin), std::istreambuf_iterator<char>());
    if (body.size() > ctlsvc::kMaxRequestBytes) {
      std::cerr << "request body is too large\n";
      return 2;
    }
  }
  auto request_line = ctlsvc::make_request(op, body);
  if (!request_line) {
    std::cerr << request_line.error() << "\n";
    return 2;
  }
  auto response = ctlsvc::request(ctlsvc::socket_path_for_config(opts.conf_file), *request_line);
  if (!response) {
    std::cerr << response.error() << "\n";
    return 1;
  }
  std::cout << *response << "\n";
  return 0;
}

struct ServiceManagerConfig {
  configmgr::ManagerConfig conf_mgr;
  Logger logger;
  Logger base_logger;
};

class ServiceManager {
 public:
  explicit ServiceManager(ServiceManagerConfig cfg) : cfg_(std::move(cfg)) {}

  Result<> init() {
    auto mgr = configmgr::Manager::create(cfg_.conf_mgr);
    if (!mgr) {
      return std::unexpected(std::format("creating config manager: {}", mgr.error()));
    }
    mgr_ = std::move(*mgr);
    ctl_ = std::make_unique<ctlsvc::Service>(make_ctl_config());
    return {};
  }

  Result<> start() {
    if (!mgr_) return std::unexpected(std::string("no config manager"));
    std::vector<std::string> errs;
    if (auto dns = mgr_->dns()) {
      if (auto res = dns->start(); !res) {
        errs.push_back(std::format("starting dnssvc: {}", res.error()));
      }
    }
    if (errs.empty() && ctl_) {
      if (auto res = ctl_->start(); !res) {
        errs.push_back(std::format("starting control service: {}", res.error()));
      }
    }
    if (!errs.empty()) {
      std::string msg;
      for (const auto& e : errs) {
        if (!msg.empty()) msg += '\n';
        msg += e;
      }
      return std::unexpected(msg);
    }
    return {};
  }

  Result<> shutdown() {
    std::vector<std::string> errs;
    if (ctl_) {
      if (auto res = ctl_->shutdown(); !res) {
        errs.push_back(std::format("shutting down control service: {}", res.error()));
      }
    }
    if (mgr_) {
      if (auto dns = mgr_->dns()) {
        if (auto res = dns->shutdown(); !res) {
          errs.push_back(std::format("shutting down dnssvc: {}", res.error()));
        }
      }
    }
    if (!errs.empty()) {
      std::string msg;
      for (const auto& e : errs) {
        if (!msg.empty()) msg += '\n';
        msg += e;
      }
      return std::unexpected(msg);
    }
    return {};
  }

  Result<> refresh() {
    cfg_.logger.info("reconfiguring started");
    auto candidate = configmgr::Manager::create(cfg_.conf_mgr);
    if (!candidate) {
      return std::unexpected(std::format("updating configuration manager: {}", candidate.error()));
    }
    auto old_manager = std::move(mgr_);
    auto old_ctl = std::move(ctl_);
    if (old_ctl) (void)old_ctl->shutdown();
    if (old_manager) {
      if (auto dns = old_manager->dns()) (void)dns->shutdown();
    }
    mgr_ = std::move(*candidate);
    ctl_ = std::make_unique<ctlsvc::Service>(make_ctl_config());
    auto res = start();
    if (!res) {
      (void)shutdown();
      mgr_ = std::move(old_manager);
      ctl_ = std::move(old_ctl);
      auto restored = start();
      if (!restored) {
        return std::unexpected(
            std::format("reload failed: {}; rollback failed: {}", res.error(), restored.error()));
      }
      return std::unexpected(
          std::format("reload failed; previous services restored: {}", res.error()));
    }
    cfg_.logger.info("reconfiguring finished");
    return {};
  }

 private:
  ctlsvc::Config make_ctl_config() {
    ctlsvc::Config c;
    c.logger = cfg_.base_logger.with("ctlsvc");
    c.socket_path = ctlsvc::socket_path_for_config(cfg_.conf_mgr.file_name);
    c.manager = mgr_.get();
    c.start = cfg_.conf_mgr.start;
    return c;
  }

  ServiceManagerConfig cfg_;
  std::unique_ptr<configmgr::Manager> mgr_;
  std::unique_ptr<ctlsvc::Service> ctl_;
};

}  // namespace

int main(int argc, char** argv) {
  using namespace nine;
  const std::string cmd_name = argc > 0 ? argv[0] : "9ns";

  Options opts;
  std::string parse_error;
  if (!parse_options(argc, argv, opts, parse_error)) {
    std::cerr << parse_error << "\n";
    print_usage(cmd_name, std::cerr);
    return 2;
  }
  if (opts.help) {
    print_usage(cmd_name, std::cout);
    return 0;
  }
  if (opts.version) {
    if (opts.verbose) {
      std::cout << version::verbose(configmgr::kLastSchemaVersion);
    } else {
      std::cout << "9ns " << version::version_string() << "\n";
    }
    return 0;
  }
  if (opts.personal_mode) return run_personal(opts);
  if (opts.check_config) {
    auto res = configmgr::Manager::validate_file(opts.conf_file);
    if (!res) {
      std::cout << res.error() << "\n";
      return 1;
    }
    return 0;
  }

  sigset_t set;
  sigemptyset(&set);
  sigaddset(&set, SIGINT);
  sigaddset(&set, SIGTERM);
  sigaddset(&set, SIGHUP);
  pthread_sigmask(SIG_BLOCK, &set, nullptr);

  auto logger_res = Logger::create_for_destination(
      opts.log_file, opts.verbose ? LogLevel::debug : LogLevel::info, "9ns");
  if (!logger_res) {
    std::cerr << logger_res.error() << "\n";
    return 1;
  }
  Logger base_logger = std::move(*logger_res);

  base_logger.info("starting 9ns", {{"version", version::version_string()},
                                      {"pid", std::to_string(::getpid())}});
  if (!opts.work_dir.empty()) {
    base_logger.info("changing working directory", {{"dir", opts.work_dir}});
    std::error_code ec;
    std::filesystem::current_path(opts.work_dir, ec);
    if (ec) {
      std::cerr << "changing working directory: " << ec.message() << "\n";
      return 1;
    }
  }

  ServiceManagerConfig sm;
  sm.base_logger = base_logger;
  sm.conf_mgr.base_logger = base_logger;
  sm.conf_mgr.logger = base_logger.with("configmgr");
  sm.conf_mgr.start = std::chrono::system_clock::now();
  sm.conf_mgr.file_name = opts.conf_file;
  sm.logger = base_logger.with("svc");

  ServiceManager svc(std::move(sm));
  if (auto init_res = svc.init(); !init_res) {
    std::cerr << init_res.error() << "\n";
    return 1;
  }
  if (auto start_res = svc.start(); !start_res) {
    std::cerr << start_res.error() << "\n";
    if (auto stop_res = svc.shutdown(); !stop_res) std::cerr << stop_res.error() << "\n";
    return 1;
  }

  for (;;) {
    int sig = 0;
    if (sigwait(&set, &sig) != 0) continue;
    if (sig == SIGHUP) {
      auto res = svc.refresh();
      if (!res) std::cerr << res.error() << "\n";
      continue;
    }
    auto res = svc.shutdown();
    if (!res) std::cerr << res.error() << "\n";
    return res ? 0 : 1;
  }
}
