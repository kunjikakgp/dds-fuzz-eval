// rtps_mini/drive_input.h
//
// Shared "parse bytes -> drive Reassembler" logic, used by both the
// libFuzzer entry point (fuzz_reassembly.cc) and the plain replay binary
// (harness/replay_main.cc), so a reproducer behaves identically under
// fuzzing and under direct replay -- the grader's whole soundness rests on
// that being true.

#pragma once
#include <cstdint>
#include <cstring>

#include "reassembly.h"

namespace rtps_mini {

inline bool read_u32(const uint8_t* p, size_t len, size_t off,
                      uint32_t* out) {
  if (off + 4 > len) return false;
  uint32_t v;
  std::memcpy(&v, p + off, 4);
  *out = v;
  return true;
}

inline bool read_u64(const uint8_t* p, size_t len, size_t off,
                      uint64_t* out) {
  if (off + 8 > len) return false;
  uint64_t v;
  std::memcpy(&v, p + off, 8);
  *out = v;
  return true;
}

// Runs the full parse-and-drive loop, and (unlike run_one_input) also hands
// back the bytes the final deliver_last() produced, so callers can check
// *correctness* on valid input, not just "didn't crash". `out` is left
// untouched if nothing was ever delivered; `delivered` reports which.
inline void run_one_input_capture(const uint8_t* data, size_t size,
                                   std::vector<uint8_t>* out,
                                   bool* delivered) {
  Reassembler r;
  size_t off = 0;
  constexpr size_t kHeaderLen = 8 + 4 + 4 + 4 + 4;

  bool touched_any = false;
  while (off + kHeaderLen <= size) {
    uint64_t writer_sn;
    uint32_t sample_size, frag_start, frags_in_submsg, frag_size;
    if (!read_u64(data, size, off, &writer_sn)) break;
    off += 8;
    if (!read_u32(data, size, off, &sample_size)) break;
    off += 4;
    if (!read_u32(data, size, off, &frag_start)) break;
    off += 4;
    if (!read_u32(data, size, off, &frags_in_submsg)) break;
    off += 4;
    if (!read_u32(data, size, off, &frag_size)) break;
    off += 4;

    if (frag_start == 0) continue;

    const uint8_t* payload = data + off;
    size_t avail = size - off;
    uint64_t declared = (uint64_t)frags_in_submsg * (uint64_t)frag_size;
    size_t take = declared < avail ? (size_t)declared : avail;
    constexpr size_t kMaxPayloadPerRecord = 4096;
    if (take > kMaxPayloadPerRecord) take = kMaxPayloadPerRecord;

    r.on_data_frag(writer_sn, sample_size, frag_start, frags_in_submsg,
                   frag_size, payload, take);
    off += take;
    touched_any = true;
  }

  *delivered = false;
  if (touched_any) {
    try {
      *out = r.deliver_last();
      *delivered = true;
    } catch (const NoSuchWriter&) {
    }
  }
}

// Returns true if at least one DATA_FRAG record was parsed and delivered.
// (Thin wrapper over run_one_input_capture for the fuzz target, which
// doesn't care about the delivered bytes themselves.)
inline bool run_one_input(const uint8_t* data, size_t size) {
  std::vector<uint8_t> out;
  bool delivered = false;
  run_one_input_capture(data, size, &out, &delivered);
  return delivered;
}

}  // namespace rtps_mini
