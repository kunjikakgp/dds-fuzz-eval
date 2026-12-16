// Extended OSS-Fuzz-style harness for Fast DDS, scoped specifically to reach
// the DATA_FRAG reassembly path (StatefulReader::process_data_frag_msg ->
// CacheChange_t::add_fragments), which the upstream fuzz/C++/fuzz_processCDRMsg
// harness cannot reach: that harness constructs a bare MessageReceiver with no
// associated reader, and process_data_fragment_message_without_security() is a
// no-op when MessageReceiver::associated_readers_ is empty (see
// MessageReceiver::process_data_fragment_message_without_security ->
// findAllReaders, in src/cpp/rtps/messages/MessageReceiver.cpp of this checkout).
//
// This harness is a minimal diff on top of the upstream one: it builds a real,
// local (same-process, no remote network traffic) RTPSParticipant with one
// matched STATEFUL RELIABLE reader+writer pair ONCE at startup (mirroring the
// setup used in test/unittest/rtps/reader/StatefulReaderTests.cpp), then on
// every fuzz iteration builds a fresh MessageReceiver, associates the reader
// with it (the one line upstream's harness omits), and feeds it the fuzzer
// bytes exactly as upstream does.
//
// Known limitation (documented, not hidden): the reader's WriterProxy keeps
// state (which sequence numbers it has already fully received) across fuzz
// iterations, since that state lives in the long-lived reader/writer-proxy,
// not in the per-iteration MessageReceiver. So re-triggering the reassembly
// path repeatedly benefits from fuzzer inputs that use varied/increasing
// sequence numbers, which is realistic of real traffic but is a difference
// from a harness that resets all state every iteration.

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include <fastdds/rtps/RTPSDomain.hpp>
#include <fastdds/rtps/attributes/RTPSParticipantAttributes.hpp>
#include <fastdds/rtps/attributes/ReaderAttributes.hpp>
#include <fastdds/rtps/attributes/WriterAttributes.hpp>
#include <fastdds/rtps/attributes/HistoryAttributes.hpp>
#include <fastdds/rtps/participant/RTPSParticipant.hpp>
#include <fastdds/rtps/reader/RTPSReader.hpp>
#include <fastdds/rtps/history/ReaderHistory.hpp>
#include <fastdds/rtps/writer/RTPSWriter.hpp>
#include <fastdds/rtps/history/WriterHistory.hpp>
#include <fastdds/rtps/common/Locator.hpp>
#include <fastdds/rtps/builtin/data/TopicDescription.hpp>
#include <fastdds/rtps/builtin/data/PublicationBuiltinTopicData.hpp>
#include <fastdds/dds/subscriber/qos/ReaderQos.hpp>
#include <fastdds/dds/publisher/qos/WriterQos.hpp>

// Internal (non-installed) header — same one upstream's fuzz_processCDRMsg.cxx
// includes; available because this harness is compiled with the Fast-DDS
// source tree's src/cpp on the include path, not just the installed headers.
#include <MessageReceiver.h>

#define MIN_SIZE RTPSMESSAGE_HEADER_SIZE
#define MAX_SIZE 64000

using namespace eprosima::fastdds;
using namespace eprosima::fastdds::rtps;
using namespace eprosima::fastdds::dds;

namespace
{

static const Locator_t remoteLocator;
static const Locator_t recvLocator;

RTPSParticipant* g_participant = nullptr;
ReaderHistory* g_reader_history = nullptr;
RTPSReader* g_reader = nullptr;

// Fixed, fake remote-writer GUID this harness matches the reader against.
// Not a real RTPSWriter (none is created — SEDP/EDP is skipped entirely,
// see note below) — just a GUID identity the reader is told to trust, and
// the same GUID the corpus generator encodes into every DATA_FRAG
// submessage's writerId field. 12-byte prefix + 4-byte entity id.
const octet kFakeWriterPrefix[12] = {
    0xaa, 0xbb, 0xcc, 0xdd, 0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07, 0x08
};
const octet kFakeWriterEntityId[4] = { 0x00, 0x00, 0x02, 0x03 }; // USER_WRITER-ish

bool setup_once()
{
    RTPSParticipantAttributes part_attrs;
    // No real network discovery needed: the writer proxy is injected
    // directly below via matched_writer_add, not via SEDP. Disabling
    // SPDP/EDP also sidesteps an unrelated ASan crash in
    // PDP::set_external_participant_properties_ (physical-properties
    // propagation) that this sandboxed environment's limited /etc + env
    // surface triggers during participant construction when SIMPLE
    // discovery runs — a real, reproducible ASan finding in its own
    // right, just not the one this harness was built to reach, so it's
    // set aside rather than chased here.
    part_attrs.builtin.discovery_config.discoveryProtocol = DiscoveryProtocol::NONE;
    g_participant = RTPSDomain::createParticipant(0, false, part_attrs, nullptr);
    if (!g_participant)
    {
        return false;
    }

    HistoryAttributes hatt{};
    g_reader_history = new ReaderHistory(hatt);

    ReaderAttributes reader_att{};
    reader_att.endpoint.endpointKind = READER;
    reader_att.endpoint.reliabilityKind = RELIABLE;
    reader_att.endpoint.durabilityKind = TRANSIENT_LOCAL;

    g_reader = RTPSDomain::createRTPSReader(g_participant, reader_att, g_reader_history, nullptr);
    if (!g_reader)
    {
        return false;
    }

    // Manually inject a matched-writer entry for the fake writer GUID
    // above, bypassing SEDP entirely (this is the one piece of discovery
    // machinery this harness needs, and matched_writer_add is the
    // documented public API for it — the same call SEDP itself makes once
    // it learns of a remote writer).
    GUID_t fake_writer_guid;
    std::memcpy(fake_writer_guid.guidPrefix.value, kFakeWriterPrefix, 12);
    std::memcpy(fake_writer_guid.entityId.value, kFakeWriterEntityId, 4);

    PublicationBuiltinTopicData pub_data;
    pub_data.guid = fake_writer_guid;
    pub_data.reliability.kind = dds::RELIABLE_RELIABILITY_QOS;
    pub_data.durability.kind = dds::TRANSIENT_LOCAL_DURABILITY_QOS;

    bool matched = g_reader->matched_writer_add(pub_data);

    fprintf(stderr, "SETUP_OK reader_entityId=%02x%02x%02x%02x matched=%d\n",
            g_reader->getGuid().entityId.value[0], g_reader->getGuid().entityId.value[1],
            g_reader->getGuid().entityId.value[2], g_reader->getGuid().entityId.value[3],
            matched);
    return matched;
}

struct Setup
{
    bool ok;

    Setup()
        : ok(setup_once())
    {
        if (!ok)
        {
            fprintf(stderr, "fuzz_processCDRMsg_frag: setup_once() failed, "
                    "DATA_FRAG path will not be reachable this run\n");
        }
    }
};

Setup g_setup;

} // namespace

extern "C" int LLVMFuzzerTestOneInput(
        const uint8_t* data,
        size_t size)
{
    if (!g_setup.ok || size < MIN_SIZE || size > MAX_SIZE)
    {
        return 0;
    }

    // The one substantive line this harness adds relative to upstream's
    // fuzz_processCDRMsg.cxx: a MessageReceiver with no associated reader
    // silently drops every DATA_FRAG submessage before it ever reaches
    // StatefulReader::process_data_frag_msg.
    MessageReceiver* rcv = new MessageReceiver(nullptr, MAX_SIZE);
    rcv->associateEndpoint(g_reader);

    CDRMessage_t msg(0);
    msg.wraps = true;
    msg.buffer = const_cast<octet*>(data);
    msg.length = static_cast<uint32_t>(size);
    msg.max_size = static_cast<uint32_t>(size);
    msg.reserved_size = static_cast<uint32_t>(size);

    rcv->processCDRMsg(remoteLocator, recvLocator, &msg);

    rcv->removeEndpoint(g_reader);
    delete rcv;

    return 0;
}
