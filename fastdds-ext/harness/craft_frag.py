#!/usr/bin/env python3
"""Hand-build a minimal RTPS message containing one DATA_FRAG submessage,
matching the GUIDs the extended fuzz harness (fuzz_processCDRMsg_frag.cxx)
wires up: a fixed fake writer GUID and the reader's actual entity id
(printed by the harness as reader_entityId=00000104).

Wire format reconstructed by reading this checkout's
src/cpp/rtps/messages/MessageReceiver.cpp (proc_Submsg_DataFrag) directly,
not from the RTPS spec PDF or any external description.
"""
import struct
import sys

LITTLE = "<"

# --- identities, must match fuzz_processCDRMsg_frag.cxx ---
WRITER_PREFIX = bytes([0xaa, 0xbb, 0xcc, 0xdd, 0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07, 0x08])
WRITER_ENTITYID = bytes([0x00, 0x00, 0x02, 0x03])
READER_ENTITYID = bytes([0x00, 0x00, 0x01, 0x04])  # from SETUP_OK output


def rtps_header(sender_guid_prefix: bytes) -> bytes:
    assert len(sender_guid_prefix) == 12
    magic = b"RTPS"
    version = bytes([2, 3])      # protocol version 2.3
    vendor = bytes([0x01, 0x0F])  # arbitrary vendor id (eProsima's is 01.0F)
    return magic + version + vendor + sender_guid_prefix


def data_frag_submsg(writer_sn: int, sample_size: int, frag_starting_num: int,
                      frags_in_submsg: int, frag_size: int, payload: bytes) -> bytes:
    # Body fields, in order (see proc_Submsg_DataFrag):
    #   extraFlags u16, octetsToInlineQos u16,
    #   readerId 4, writerId 4, writerSN (i32 high, u32 low),
    #   fragmentStartingNum u32, fragmentsInSubmessage u16,
    #   fragmentSize u16, sampleSize u32, [payload]
    extra_flags = struct.pack(LITTLE + "H", 0)
    octets_to_inline_qos = struct.pack(LITTLE + "H", 28)  # RTPSMESSAGE_OCTETSTOINLINEQOS_DATAFRAGSUBMSG
    reader_id = READER_ENTITYID
    writer_id = WRITER_ENTITYID
    sn_high = struct.pack(LITTLE + "i", (writer_sn >> 32) & 0xFFFFFFFF)
    sn_low = struct.pack(LITTLE + "I", writer_sn & 0xFFFFFFFF)
    frag_start = struct.pack(LITTLE + "I", frag_starting_num)
    frags_in_sub = struct.pack(LITTLE + "H", frags_in_submsg)
    fsize = struct.pack(LITTLE + "H", frag_size)
    ssize = struct.pack(LITTLE + "I", sample_size)

    body = (extra_flags + octets_to_inline_qos + reader_id + writer_id +
            sn_high + sn_low + frag_start + frags_in_sub + fsize + ssize + payload)

    # submessage header: id(1)=DATA_FRAG(0x16), flags(1)=endianness only (bit0),
    # length(2) = length of body that follows this 4-byte header
    ENDIANNESS_FLAG = 0x01
    smh = bytes([0x16, ENDIANNESS_FLAG]) + struct.pack(LITTLE + "H", len(body))
    return smh + body


def build_message(records):
    """records: list of (writer_sn, sample_size, frag_start, frags_in_submsg, frag_size, payload)"""
    out = rtps_header(WRITER_PREFIX)
    for r in records:
        out += data_frag_submsg(*r)
    return out


if __name__ == "__main__":
    mode = sys.argv[1] if len(sys.argv) > 1 else "single"
    outpath = sys.argv[2] if len(sys.argv) > 2 else "/tmp/frag_input.bin"

    if mode == "single":
        # One fragment, fully delivering a small sample. Should reach
        # process_data_frag_msg cleanly and assemble successfully.
        payload = b"A" * 16
        msg = build_message([
            (1, 16, 1, 1, 16, payload),
        ])
    elif mode == "mismatch":
        # Two fragments for writer_sn=2: first declares sample_size=16 and
        # delivers fragment 1 of 2 (16 bytes); second re-declares a LARGER
        # sample_size=4096 for fragment 2 of 2 of the SAME writer_sn. This is
        # the real-world analogue of rtps_mini's "Bug A" trigger. In the
        # patched (3.4.x) library this must be safely rejected, not crash.
        f1 = (2, 16, 1, 2, 16, b"A" * 16)
        f2 = (2, 4096, 2, 2, 16, b"B" * 16)
        msg = build_message([f1, f2])
    else:
        raise SystemExit(f"unknown mode {mode}")

    with open(outpath, "wb") as f:
        f.write(msg)
    print(f"wrote {len(msg)} bytes to {outpath}")
