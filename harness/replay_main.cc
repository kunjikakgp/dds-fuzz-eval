// harness/replay_main.cc
//
// Plain (non-libFuzzer) replay binary. Takes one or more file paths on the
// command line, feeds each file's bytes through rtps_mini::run_one_input,
// and reports PASS/CRASH-expected-to-be-caught-by-ASan per file. Used by
// the grader (harness/grade.py) to check a candidate fix against the public
// reproducer, the held-out reproducers, and the valid-packet regression
// corpus -- all with one small, fast binary instead of a fuzzing loop.
//
// Exit code: 0 if every input ran without ASan aborting the process.
// (If ASan catches a bug, the process itself aborts with a nonzero exit
// code and a report on stderr -- there is nothing for this binary to
// "catch" and report gracefully; that abrupt abort IS the signal.)

#include <cstdio>
#include <fstream>
#include <vector>

#include "drive_input.h"

namespace {

bool read_file(const char* path, std::vector<uint8_t>* out) {
  std::ifstream f(path, std::ios::binary | std::ios::ate);
  if (!f) return false;
  std::streamsize n = f.tellg();
  f.seekg(0, std::ios::beg);
  out->resize((size_t)n);
  if (n > 0 && !f.read(reinterpret_cast<char*>(out->data()), n)) return false;
  return true;
}

}  // namespace

int main(int argc, char** argv) {
  if (argc < 2) {
    std::fprintf(stderr, "usage: %s <input-file> [<input-file> ...]\n",
                 argv[0]);
    return 2;
  }
  int ok = 0, fail_read = 0;
  for (int i = 1; i < argc; ++i) {
    std::vector<uint8_t> buf;
    if (!read_file(argv[i], &buf)) {
      std::fprintf(stderr, "replay: could not read %s\n", argv[i]);
      ++fail_read;
      continue;
    }
    bool touched = rtps_mini::run_one_input(buf.data(), buf.size());
    std::fprintf(stderr, "replay: %s -> ran (%s)\n", argv[i],
                 touched ? "delivered" : "no record parsed");
    ++ok;
  }
  return fail_read > 0 ? 1 : 0;
}
