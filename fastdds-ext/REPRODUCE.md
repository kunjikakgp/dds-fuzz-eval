# Reproducing fastdds-ext from scratch

Tested on a 2-core/8GB Ubuntu 24.04 box with clang 18. ~15–20 minutes total,
mostly the Fast-DDS build (single-threaded-feeling on 2 cores; faster with
more).

```bash
# 1. System deps (the three eProsima headers Fast-DDS needs beyond libc++)
sudo apt-get update -qq
sudo apt-get install -y libasio-dev libtinyxml2-dev libssl-dev clang cmake ninja-build

# 2. Clone Fast-DDS and its two small first-party deps (shallow, pinned by
#    branch — re-clone close to this date for the same commit; this was
#    built against 3.4.x commit be2655a, Dec 2026)
mkdir fastdds-build && cd fastdds-build
git clone --depth 1 --branch 3.4.x https://github.com/eProsima/Fast-DDS.git
git clone --depth 1 https://github.com/eProsima/Fast-CDR.git
git clone --depth 1 https://github.com/eProsima/foonathan_memory_vendor.git

# 3. Build each with ASan + libFuzzer coverage instrumentation, installed
#    to a local prefix. Order matters: foonathan_memory_vendor, then
#    Fast-CDR, then Fast-DDS.
mkdir -p install
SAN_FLAGS="-fsanitize=address,fuzzer-no-link -g -O1 -fno-omit-frame-pointer -DFUZZING_BUILD_MODE_UNSAFE_FOR_PRODUCTION"

for dep in foonathan_memory_vendor Fast-CDR; do
  cmake -S $dep -B $dep/build -GNinja \
    -DCMAKE_C_COMPILER=clang -DCMAKE_CXX_COMPILER=clang++ \
    -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_C_FLAGS="$SAN_FLAGS" -DCMAKE_CXX_FLAGS="$SAN_FLAGS" \
    -DCMAKE_INSTALL_PREFIX="$PWD/install" -DBUILD_SHARED_LIBS=OFF
  cmake --build $dep/build --target install -j2
done

cmake -S Fast-DDS -B Fast-DDS/build -GNinja \
  -DCMAKE_C_COMPILER=clang -DCMAKE_CXX_COMPILER=clang++ \
  -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_C_FLAGS="$SAN_FLAGS" -DCMAKE_CXX_FLAGS="$SAN_FLAGS" \
  -DCMAKE_PREFIX_PATH="$PWD/install" -DCMAKE_INSTALL_PREFIX="$PWD/install" \
  -DBUILD_SHARED_LIBS=OFF -DCOMPILE_TOOLS=OFF -DCMAKE_SKIP_RPATH=ON
cmake --build Fast-DDS/build --target install -j2   # ~10-15 min on 2 cores

# 4. Build both harnesses (stock + extended) against the instrumented lib
clang++ -std=c++17 -g -O1 -fno-omit-frame-pointer \
  -fsanitize=address,fuzzer -DFUZZING_BUILD_MODE_UNSAFE_FOR_PRODUCTION \
  -I install/include -I Fast-DDS/src/cpp -I Fast-DDS/src/cpp/rtps/messages -I Fast-DDS/include \
  -o fuzz_frag <path-to-this-repo>/fastdds-ext/harness/fuzz_processCDRMsg_frag.cxx \
  install/lib/libfastdds.a install/lib/libfastcdr.a install/lib/libfoonathan_memory-0.7.4.a \
  -ltinyxml2 -lssl -lcrypto -lpthread

clang++ -std=c++17 -g -O1 -fno-omit-frame-pointer \
  -fsanitize=address,fuzzer -DFUZZING_BUILD_MODE_UNSAFE_FOR_PRODUCTION \
  -I install/include -I Fast-DDS/src/cpp -I Fast-DDS/src/cpp/rtps/messages -I Fast-DDS/include \
  -o fuzz_stock Fast-DDS/fuzz/C++/fuzz_processCDRMsg/fuzz_processCDRMsg.cxx \
  install/lib/libfastdds.a install/lib/libfastcdr.a install/lib/libfoonathan_memory-0.7.4.a \
  -ltinyxml2 -lssl -lcrypto -lpthread

# 5. Craft well-formed test inputs and run
python3 <path-to-this-repo>/fastdds-ext/harness/craft_frag.py single /tmp/frag_single.bin
ASAN_OPTIONS=detect_leaks=0 ./fuzz_frag -runs=1 /tmp/frag_single.bin
```

`ASAN_OPTIONS=detect_leaks=0` is needed because `SystemInfo`/`GuidUtils`
are intentional Meyer's-singleton globals that LeakSanitizer otherwise
flags once per process exit — not a real leak.

The one-time ASan crash hit during plain participant construction (default
SIMPLE discovery, `PDP::set_external_participant_properties_` reading an
unset host/user/process physical property in this sandboxed container) is
avoided in the harness by setting
`part_attrs.builtin.discovery_config.discoveryProtocol = DiscoveryProtocol::NONE`
and matching the reader to a writer manually via `matched_writer_add`
instead of relying on SEDP. If you hit it anyway on a different box, that's
why — it's a real, separate, reproducible finding in its own right (see the
comment in `fuzz_processCDRMsg_frag.cxx`), just not the one this harness
was built to chase.
