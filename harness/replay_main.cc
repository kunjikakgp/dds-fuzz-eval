// harness/replay_main.cc
//
// Plain (non-libFuzzer) replay binary. Takes one or more file paths on the
// command line, feeds each file's bytes through
// rtps_mini::run_one_input_capture, and prints what was delivered (as hex)
// to stdout -- one line per input, "<path> <hex-or-NODELIVER>". Used by the
// grader (harness/grade.py) to check a candidate fix two ways: (a) does the
// process survive ASan at all (crash-safety), and (b) for valid inputs,
// does it reassemble to the exact right bytes (correctness -- catches a
// "fix" that just rejects everything).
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

void print_hex(const std::vector<uint8_t>& v) {
  static const char* hexd = "0123456789abcdef";
  for (uint8_t b : v) {
    std::putchar(hexd[b >> 4]);
    std::putchar(hexd[b & 0xf]);
  }
}

}  // namespace

int main(int argc, char** argv) {
  if (argc < 2) {
    std::fprintf(stderr, "usage: %s <input-file> [<input-file> ...]\n",
                 argv[0]);
    return 2;
  }
  int fail_read = 0;
  for (int i = 1; i < argc; ++i) {
    std::vector<uint8_t> buf;
    if (!read_file(argv[i], &buf)) {
      std::fprintf(stderr, "replay: could not read %s\n", argv[i]);
      ++fail_read;
      continue;
    }
    std::vector<uint8_t> out;
    bool delivered = false;
    rtps_mini::run_one_input_capture(buf.data(), buf.size(), &out,
                                      &delivered);
    std::printf("%s ", argv[i]);
    if (delivered) {
      print_hex(out);
    } else {
      std::printf("NODELIVER");
    }
    std::printf("\n");
  }
  return fail_read > 0 ? 1 : 0;
}
