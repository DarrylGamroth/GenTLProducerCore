# EMVA GenTL dependency

GenTLProducerCore uses the standalone GenTL 1.6 reference header. It builds
without a full GenICam installation or a vendor SDK.

By default, CMake downloads and extracts the official
[GenTL 1.6 header archive](https://www.emva.org/wp-content/uploads/GenTL_v1_6.zip)
into the build tree. It verifies the archive and `GenTL.h` against the SHA-256
hashes in `cmake/GenTLHeaders.cmake` and rejects mismatches. To build offline,
set `GenTLHeaders_ROOT` to a directory containing `GenTL.h` or
`GenTL/GenTL.h` and set `GenTLProducerCore_FETCH_GENTL_HEADERS=OFF`.
Use the same options when configuring a downstream build with
`find_package(GenTLProducerCore)`.

The repository and its installation packages omit the EMVA archive and
header. When distributing a producer or the header, consult the terms
referenced in `GenTL.h` and retain the applicable notices and disclaimers.
See the [EMVA GenICam license](https://www.emva.org/wp-content/uploads/GenICam_License_20231009.pdf).
