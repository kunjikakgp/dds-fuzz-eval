# Bug report: heap overflow when receiving a fragmented sample

A remote peer can crash a reliable reader with one crafted DATA_FRAG submessage. No authentication is needed.

Observed with a fragment size of 50002, a sample size of 50003, and fragment number 2 arriving first.

AddressSanitizer output (WRITE past the end of the payload buffer):

    heap-buffer-overflow in CacheChange_t::set_next_missing_fragment   include/fastdds/rtps/common/CacheChange.hpp
      called from CacheChange_t::setFragmentSize                       include/fastdds/rtps/common/CacheChange.hpp
      called from StatefulReader::process_data_frag_msg                src/cpp/rtps/reader/StatefulReader.cpp
      called from MessageReceiver::process_data_fragment_message_without_security
    buffer allocated by BaseReader::reserve_cache                      src/cpp/rtps/reader/BaseReader.cpp
