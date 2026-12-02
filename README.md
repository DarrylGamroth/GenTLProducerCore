# GenTLProducerCore

[![CI](https://github.com/DarrylGamroth/GenTLProducerCore/actions/workflows/ci.yml/badge.svg)](https://github.com/DarrylGamroth/GenTLProducerCore/actions/workflows/ci.yml)
[![codecov](https://codecov.io/gh/DarrylGamroth/GenTLProducerCore/graph/badge.svg)](https://codecov.io/gh/DarrylGamroth/GenTLProducerCore)

GenTLProducerCore is a C++20 library for implementing Linux GenTL producers.
It provides register and XML port models, buffer metadata and error helpers,
and two static runtimes that supply the GenTL entry points for a producer CTI.
The producer supplies device discovery, camera control and frame acquisition.

## Build and test

Use CMake 3.20 or later and a C++20 compiler on Linux.

```sh
cmake -S . -B build -DBUILD_TESTING=ON
cmake --build build --parallel
ctest --test-dir build --output-on-failure
cmake --install build --prefix "$PWD/install"
```

CMake fetches the official EMVA GenTL 1.6 header by default and verifies the
archive and extracted header. For an offline build, pass
`-DGenTLHeaders_ROOT=/path/to/headers -DGenTLProducerCore_FETCH_GENTL_HEADERS=OFF`.
The tests use mock backends and require no vendor SDK or camera.
See the [Debian packaging guide](https://github.com/DarrylGamroth/GenTLProducerCore/blob/main/packaging/debian/README.md) to build a development package.

## Use in a producer

Pass the installation prefix in `CMAKE_PREFIX_PATH` when configuring the producer.

```cmake
find_package(GenTLProducerCore CONFIG REQUIRED)
target_link_libraries(my_producer PRIVATE GenTLProducerCore::queued_runtime)
```

| CMake target suffix | Use |
| --- | --- |
| `gentl_producer_core` | Use the register, XML, metadata and error helpers directly. |
| `copy_runtime` | Build a CTI with a `CopyBackend` that fills a runtime-selected destination. |
| `queued_runtime` | Build a CTI with a `QueuedBackend` that accepts and completes submitted buffers. |

Link one runtime per CTI and provide its `ProducerDefinition`. See the
[producer integration guide](docs/PRODUCER_GUIDE.md) for assembly, buffer
ownership and stream configuration.

## API reference

With Doxygen installed, run these commands from the repository root.

```sh
mkdir -p build/docs
doxygen Doxyfile
```

Open `build/docs/html/index.html` to view the reference. CI builds the reference
and treats Doxygen warnings about the public headers as errors.

Project code is [MIT licensed](https://github.com/DarrylGamroth/GenTLProducerCore/blob/main/LICENSE). The GenTL header is distributed
separately by EMVA. See the [dependency notes](docs/EMVA_DEPENDENCIES.md).
