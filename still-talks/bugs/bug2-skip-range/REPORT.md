# Bug report: one GAP submessage exhausts memory and CPU

A remote peer can make a reliable reader allocate memory without limit and stop responding, using one crafted GAP submessage. No authentication is needed.

Observed after one normal sample (sequence number 1) was received, with gapStart = 10, gapList.base = 4294967295 and an empty bitmap.

The process spends its time and memory in the loop over the gap range:

    StatefulReader::process_gap_msg         src/cpp/rtps/reader/StatefulReader.cpp
      calls WriterProxy::irrelevant_change_set for each sequence number   src/cpp/rtps/reader/WriterProxy.cpp
