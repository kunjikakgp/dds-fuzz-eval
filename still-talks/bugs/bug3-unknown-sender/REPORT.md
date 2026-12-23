# Bug report: submessages with an unknown originator are processed

RTPS submessages whose originating endpoint is ENTITYID_UNKNOWN are accepted and passed on to local endpoints. A remote peer can use this to reach code that assumes a known, matched originator, including an assertion in the best-effort reader when exclusive ownership is used. No authentication is needed.

Affected submessages: DATA, DATA_FRAG, HEARTBEAT, GAP, ACKNACK, NACK_FRAG.

    MessageReceiver::proc_Submsg_*      src/cpp/rtps/messages/MessageReceiver.cpp
    StatelessReader::change_received    src/cpp/rtps/reader/StatelessReader.cpp
