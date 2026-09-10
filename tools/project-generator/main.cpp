#include <filesystem>
#include <fstream>
#include <iostream>
#include <regex>
#include <string>
#include <vector>

namespace fs = std::filesystem;

struct Options {
  std::string name;                   // Project name
  std::string platform = "LINUX_X11"; // PLATFORM macro for generated CMake
  std::string backend;                // Derived from platform if empty
  fs::path destination = fs::current_path();
  bool force = false; // Overwrite existing directory
};

static const char *templateRelativePath =
    "test_projects/template_drzengineproject"; // relative to repo root

void print_usage(const char *argv0) {
  std::cout << "Usage: " << argv0 << " -n <project_name> [options]\n"
            << "Options:\n"
            << "  -n, --name <name>          Project name (required)\n"
            << "  -p, --platform <platform>  PLATFORM (default: LINUX_X11)\n"
            << "  -d, --dest <path>          Destination parent directory "
               "(default: cwd)\n"
            << "  -f, --force                Overwrite existing project dir\n"
            << "  -h, --help                 Show this help\n";
}

std::string derive_backend(const std::string &platform) {
  if (platform == "LINUX_X11" || platform == "PI_X11" || platform == "WASM" ||
      platform == "WIN")
    return "PGE";
  if (platform == "BUILDROOT" || platform == "LINUX_FB" || platform == "PI_FB")
    return "PGEFB";
  return "PGE"; // default fallback
}

bool parse_args(int argc, char **argv, Options &opt) {
  for (int i = 1; i < argc; ++i) {
    std::string a = argv[i];
    if (a == "-n" || a == "--name") {
      if (++i < argc)
        opt.name = argv[i];
      else
        return false;
    } else if (a == "-p" || a == "--platform") {
      if (++i < argc)
        opt.platform = argv[i];
      else
        return false;
    } else if (a == "-d" || a == "--dest") {
      if (++i < argc)
        opt.destination = argv[i];
      else
        return false;
    } else if (a == "-f" || a == "--force") {
      opt.force = true;
    } else if (a == "-h" || a == "--help") {
      print_usage(argv[0]);
      std::exit(0);
    } else {
      std::cerr << "Unknown arg: " << a << "\n";
      return false;
    }
  }
  if (opt.name.empty())
    return false;
  if (opt.backend.empty())
    opt.backend = derive_backend(opt.platform);
  return true;
}

std::string read_file(const fs::path &p) {
  std::ifstream ifs(p, std::ios::binary);
  if (!ifs)
    throw std::runtime_error("Cannot open template file: " + p.string());
  std::string content((std::istreambuf_iterator<char>(ifs)),
                      std::istreambuf_iterator<char>());
  return content;
}

void write_file(const fs::path &p, const std::string &content) {
  fs::create_directories(p.parent_path());
  std::ofstream ofs(p, std::ios::binary);
  if (!ofs)
    throw std::runtime_error("Cannot write file: " + p.string());
  ofs << content;
}

std::string
replace_all(std::string s,
            const std::vector<std::pair<std::string, std::string>> &repl) {
  for (const auto &[from, to] : repl) {
    s = std::regex_replace(s, std::regex(from), to);
  }
  return s;
}

int main(int argc, char **argv) {
  Options opt;
  if (!parse_args(argc, argv, opt)) {
    print_usage(argv[0]);
    return 1;
  }

  fs::path repoRoot = fs::current_path();
  // climb upward until we find vanassistant root marker (CMakeLists.txt +
  // test_projects)
  int maxUp = 5;
  while (maxUp-- && (!fs::exists(repoRoot / "CMakeLists.txt") ||
                     !fs::exists(repoRoot / "test_projects"))) {
    repoRoot = repoRoot.parent_path();
  }
  if (!fs::exists(repoRoot / "test_projects" / "template_drzengineproject")) {
    std::cerr << "Error: could not locate template directory from current path."
              << std::endl;
    return 2;
  }

  fs::path templateDir = repoRoot / templateRelativePath;
  fs::path destProjectDir = opt.destination / opt.name;

  if (fs::exists(destProjectDir)) {
    if (!opt.force) {
      std::cerr << "Destination already exists: " << destProjectDir
                << " (use -f to overwrite)\n";
      return 3;
    }
  }

  // Copy directory tree, doing replacements
  std::vector<fs::path> filesToProcess;
  for (auto &entry : fs::recursive_directory_iterator(templateDir)) {
    if (entry.is_regular_file()) {
      filesToProcess.push_back(entry.path());
    }
  }

  for (const auto &srcFile : filesToProcess) {
    auto rel = fs::relative(srcFile, templateDir);
    fs::path outFile = destProjectDir / rel;
    try {
      std::string content = read_file(srcFile);
      // Replace occurrences of template values
      content =
          replace_all(content, {{"testproject", opt.name},
                                {"testproject", opt.name}, // duplicate safe
                                {"LINUX_X11", opt.platform}});
      // Also adapt OUTPUT name pattern if present
      content = replace_all(content, {{"PROJECT_NAME\\.${OUTPUTFILE}",
                                       opt.name + ".${OUTPUTFILE}"}});
      write_file(outFile, content);
    } catch (const std::exception &ex) {
      std::cerr << "Error processing file " << srcFile << ": " << ex.what()
                << std::endl;
      return 4;
    }
  }

  std::cout << "Project generated at: " << destProjectDir << "\n";
  std::cout << "Next steps:\n";
  std::cout << "  cd " << destProjectDir
            << " && mkdir build && cd build && cmake -DPLATFORM="
            << opt.platform << " .. && cmake --build .\n";
  return 0;
}
