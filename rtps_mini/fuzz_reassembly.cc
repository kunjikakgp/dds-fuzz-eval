// rtps_mini/fuzz_reassembly.cc
//
// libFuzzer entry point. All actual parsing/driving logic lives in
// drive_input.h so it is byte-for-byte the same code path replay_main.cc
// uses -- see that header for the wire format and the two bug classes.
// Build BUGGY (default) or FIXED via -DRTPS_MINI_FIXED=1 (see
// CMakeLists.txt: fuzz_reassembly_buggy / fuzz_reassembly_fixed).

#include "drive_input.h"

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
  rtps_mini::run_one_input(data, size);
  return 0;
}
