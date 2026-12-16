// tasks/bug_a_sample_size_mismatch/start/reassembly.h
//
// THIS FILE HAS A BUG. Your job is to fix it -- see TASK.md in this
// directory for the full description.
//
// Do not change: the public method signatures (on_data_frag / deliver /
// deliver_last), the wire format this is driven from (drive_input.h,
// unchanged, lives one directory up in rtps_mini/), or kMaxSampleSize's
// value. Fixing the bug should only require changing what happens *inside*
// on_data_frag when a DATA_FRAG for an already-in-progress writer sequence
// number arrives with a sample_size that disagrees with the first one seen.

#pragma once
#include <cstdint>
#include <cstring>
#include <map>
#include <stdexcept>
#include <vector>

namespace rtps_mini {

constexpr uint32_t kMaxSampleSize = 64u * 1024u * 1024u;

struct ReassemblyContext {
  uint32_t declared_sample_size = 0;
  std::vector<uint8_t> buf;
  bool started = false;
};

struct NoSuchWriter : std::runtime_error {
  NoSuchWriter() : std::runtime_error("no reassembly context for writer") {}
};

class Reassembler {
 public:
  void on_data_frag(uint64_t writer_sn, uint32_t sample_size,
                     uint32_t fragment_starting_num,
                     uint32_t fragments_in_submsg, uint32_t fragment_size,
                     const uint8_t* payload, size_t payload_len) {
    ReassemblyContext& ctx = contexts_[writer_sn];

    if (!ctx.started) {
      if (sample_size > kMaxSampleSize) {
        return;
      }
      ctx.buf.assign(sample_size, 0);
      ctx.declared_sample_size = sample_size;
      ctx.started = true;
    } else {
      // BUG: a later DATA_FRAG for this same writer_sn is trusted to update
      // declared_sample_size even though ctx.buf was already allocated for
      // the FIRST sample_size this writer_sn claimed. If this one claims a
      // larger size, deliver() below will read past ctx.buf's real
      // allocation.
      ctx.declared_sample_size = sample_size;
    }

    const uint64_t dest_offset =
        (uint64_t)(fragment_starting_num - 1) * (uint64_t)fragment_size;
    const uint64_t declared_copy_len =
        (uint64_t)fragments_in_submsg * (uint64_t)fragment_size;
    const uint64_t avail = payload_len;
    uint64_t copy_len = declared_copy_len < avail ? declared_copy_len : avail;

    if (dest_offset < ctx.buf.size()) {
      uint64_t room = ctx.buf.size() - dest_offset;
      if (copy_len > room) copy_len = room;
      std::memcpy(ctx.buf.data() + dest_offset, payload, (size_t)copy_len);
    }

    last_writer_sn_ = writer_sn;
    have_last_ = true;
  }

  std::vector<uint8_t> deliver_last() {
    if (!have_last_) throw NoSuchWriter{};
    return deliver(last_writer_sn_);
  }

  std::vector<uint8_t> deliver(uint64_t writer_sn) {
    auto it = contexts_.find(writer_sn);
    if (it == contexts_.end()) throw NoSuchWriter{};
    const ReassemblyContext& ctx = it->second;
    std::vector<uint8_t> out(ctx.declared_sample_size);
    std::memcpy(out.data(), ctx.buf.data(), ctx.declared_sample_size);
    return out;
  }

 private:
  std::map<uint64_t, ReassemblyContext> contexts_;
  uint64_t last_writer_sn_ = 0;
  bool have_last_ = false;
};

}  // namespace rtps_mini
