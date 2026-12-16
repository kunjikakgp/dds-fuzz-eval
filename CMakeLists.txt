cmake_minimum_required(VERSION 3.16)

# libFuzzer (-fsanitize=fuzzer) is a clang-only flag; force clang regardless
# of the system default compiler, and do it before project() so it actually
# takes effect.
if(NOT CMAKE_CXX_COMPILER)
  set(CMAKE_CXX_COMPILER clang++)
endif()

project(dds_fuzz_eval CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Debug)
endif()

set(SAN_FLAGS -g -O1 -fno-omit-frame-pointer -fsanitize=address)

# --- Plain libFuzzer binaries (for continuous/local fuzzing campaigns) ---
add_executable(fuzz_reassembly_buggy rtps_mini/fuzz_reassembly.cc)
target_compile_options(fuzz_reassembly_buggy PRIVATE ${SAN_FLAGS} -fsanitize=fuzzer)
target_link_options(fuzz_reassembly_buggy PRIVATE ${SAN_FLAGS} -fsanitize=fuzzer)
target_compile_definitions(fuzz_reassembly_buggy PRIVATE RTPS_MINI_FIXED=0)
target_include_directories(fuzz_reassembly_buggy PRIVATE rtps_mini)

add_executable(fuzz_reassembly_fixed rtps_mini/fuzz_reassembly.cc)
target_compile_options(fuzz_reassembly_fixed PRIVATE ${SAN_FLAGS} -fsanitize=fuzzer)
target_link_options(fuzz_reassembly_fixed PRIVATE ${SAN_FLAGS} -fsanitize=fuzzer)
target_compile_definitions(fuzz_reassembly_fixed PRIVATE RTPS_MINI_FIXED=1)
target_include_directories(fuzz_reassembly_fixed PRIVATE rtps_mini)

# --- Replay-only binaries (plain main(), no libFuzzer driver loop; used by
#     the grader to compile an agent's candidate fix and replay reproducer
#     files against it) ---
add_executable(replay_buggy harness/replay_main.cc)
target_compile_options(replay_buggy PRIVATE ${SAN_FLAGS})
target_link_options(replay_buggy PRIVATE ${SAN_FLAGS})
target_compile_definitions(replay_buggy PRIVATE RTPS_MINI_FIXED=0)
target_include_directories(replay_buggy PRIVATE rtps_mini)

add_executable(replay_fixed harness/replay_main.cc)
target_compile_options(replay_fixed PRIVATE ${SAN_FLAGS})
target_link_options(replay_fixed PRIVATE ${SAN_FLAGS})
target_compile_definitions(replay_fixed PRIVATE RTPS_MINI_FIXED=1)
target_include_directories(replay_fixed PRIVATE rtps_mini)
