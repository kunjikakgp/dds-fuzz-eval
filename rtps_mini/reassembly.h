// rtps_mini/reassembly.h
//
// A minimal, standalone MODEL of the DATA_FRAG reassembly step of an RTPS
// (DDS wire protocol) receiver. This is NOT a copy of any real DDS
// implementation's source -- it's a from-scratch reconstruction of the two
// bug *classes* that real RTPS stacks (e.g. Fast DDS) have shipped and
// patched in this exact code path: an attacker-controlled sample-size field
// used to drive both an allocation and a later read-out.
//
// Two independent bugs, each gated by RTPS_MINI_FIXED:
//
//  BUG A (heap-buffer-overflow READ, "size mismatch across fragments"):
//    A reassembly buffer is sized from the FIRST DATA_FRAG seen for a given
//    writer sequence number. A later DATA_FRAG for the *same* sequence
//    number is allowed to claim a different (larger) total sample size.
//    The buggy build trusts the newest claimed size at delivery time and
//    reads that many bytes out of a buffer that was never resized to match
//    -> heap-buffer-overflow read, can leak adjacent heap bytes to a
//    process that later serializes/forwards the "sample".
//
//  BUG B (unbounded allocation / OOM, "attacker picks the sample size"):
//    The buggy build allocates `sample_size` bytes for the reassembly
//    buffer directly from the wire field, with no upper bound. A 32-bit
//    field near UINT32_MAX drives a multi-gigabyte allocation attempt.
//
// Wire format is OUR OWN simple fixed layout (documented below), not raw
// RTPS bytes -- it carries the same *fields* that matter for this bug class
// (writer sequence number, declared total sample size, fragment starting
// number, fragment count in this submessage, fragment size, payload) so the
// logic under test is faithful to the real problem, without requiring a
// full RTPS/CDR parser to reproduce it.
//
//   repeated records, each:
//     u64 writer_sn            (LE)
//     u32 sample_size          (LE)  -- total size of the reassembled sample
//     u32 fragment_starting_num(LE)  -- 1-based, per RTPS convention
//     u32 fragments_in_submsg  (LE)
//     u32 fragment_size        (LE)
//     u8  payload[min(fragments_in_submsg * fragment_size, bytes_left)]
//
// The fuzz driver (fuzz_reassembly.cc) feeds one buffer = one or more
// records back-to-back, then calls deliver() on the writer_sn of the last
// record. The task harness (harness/) drives the same API directly from
// hand-built reproducer files for root-cause work.

#pragma once
#include <cstdint>
#include <cstring>
#include <map>
#include <stdexcept>
#include <vector>

namespace rtps_mini {

// Real RTPS implementations cap sample size well under 4 GiB; 64 MiB is a
// generous stand-in cap for this model -- the exact number isn't the point,
// having *a* bound tied to a real resource budget is.
constexpr uint32_t kMaxSampleSize = 64u * 1024u * 1024u;

struct ReassemblyContext {
  uint32_t declared_sample_size = 0;
  std::vector<uint8_t> buf;
  bool started = false;
};

// Thrown by deliver() so callers (and the fuzz harness) can tell "no data
// yet for this writer" apart from a crash.
struct NoSuchWriter : std::runtime_error {
  NoSuchWriter() : std::runtime_error("no reassembly context for writer") {}
};

class Reassembler {
 public:
  // Handles one DATA_FRAG record. `payload` points into the caller's input
  // buffer and is valid only for the duration of this call.
  void on_data_frag(uint64_t writer_sn, uint32_t sample_size,
                     uint32_t fragment_starting_num,
                     uint32_t fragments_in_submsg, uint32_t fragment_size,
                     const uint8_t* payload, size_t payload_len) {
    ReassemblyContext& ctx = contexts_[writer_sn];

    if (!ctx.started) {
#if RTPS_MINI_FIXED
      // FIX for BUG B: refuse to honor an unbounded attacker-chosen size.
      if (sample_size > kMaxSampleSize) {
        return;  // reject: oversized sample, drop silently like a real
                  // receiver would (no allocation attempted)
      }
#endif
      ctx.buf.assign(sample_size, 0);  // BUG B lives here when unfixed
      ctx.declared_sample_size = sample_size;
      ctx.started = true;
    } else {
#if RTPS_MINI_FIXED
      // FIX for BUG A: a sample's size must stay consistent across all of
      // its fragments. Disagreement means malformed/malicious input.
      if (sample_size != ctx.declared_sample_size) {
        return;  // reject: inconsistent sample_size for an in-progress
                  // reassembly
      }
#else
      // BUG A lives here: silently accept the newer, possibly larger,
      // claimed size without touching the buffer that was already sized.
      ctx.declared_sample_size = sample_size;
#endif
    }

    // Fragment offset into the reassembled sample. Promote to uint64 before
    // multiplying so this itself can't wrap on 32-bit arithmetic.
    const uint64_t dest_offset =
        (uint64_t)(fragment_starting_num - 1) * (uint64_t)fragment_size;
    const uint64_t declared_copy_len =
        (uint64_t)fragments_in_submsg * (uint64_t)fragment_size;
    const uint64_t avail = payload_len;
    uint64_t copy_len = declared_copy_len < avail ? declared_copy_len : avail;

    // The write itself is always kept in-bounds against the buffer that was
    // actually allocated: this model isolates BUG A/B from a third,
    // unrelated write-overflow, so each reproducer demonstrates exactly one
    // root cause. (A real stack must also bounds-check this write; that is
    // a distinct, equally real bug class, intentionally out of scope here
    // -- see README "What this model does not cover".)
    if (dest_offset < ctx.buf.size()) {
      uint64_t room = ctx.buf.size() - dest_offset;
      if (copy_len > room) copy_len = room;
      std::memcpy(ctx.buf.data() + dest_offset, payload, (size_t)copy_len);
    }

    last_writer_sn_ = writer_sn;
    have_last_ = true;
  }

  // Delivers the reassembled sample for the most recently touched writer.
  // This is where BUG A's out-of-bounds read happens: it trusts
  // declared_sample_size, which on the buggy build can exceed buf.size().
  std::vector<uint8_t> deliver_last() {
    if (!have_last_) throw NoSuchWriter{};
    return deliver(last_writer_sn_);
  }

  std::vector<uint8_t> deliver(uint64_t writer_sn) {
    auto it = contexts_.find(writer_sn);
    if (it == contexts_.end()) throw NoSuchWriter{};
    const ReassemblyContext& ctx = it->second;
    std::vector<uint8_t> out(ctx.declared_sample_size);
    // BUG A: when unfixed, ctx.declared_sample_size can be larger than
    // ctx.buf.size() (set by a later DATA_FRAG with a bigger claimed size).
    // Reading that many bytes out of ctx.buf is then a heap-buffer-overflow
    // read.
    std::memcpy(out.data(), ctx.buf.data(), ctx.declared_sample_size);
    return out;
  }

 private:
  std::map<uint64_t, ReassemblyContext> contexts_;
  uint64_t last_writer_sn_ = 0;
  bool have_last_ = false;
};

}  // namespace rtps_mini
