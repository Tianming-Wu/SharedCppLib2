# SharedCppLib2 tests

Tests are disabled by default. Configure a separate build directory to enable
them, then build and run CTest:

```sh
cmake -S . -B build/tests -DBUILD_TESTING=ON -DCMAKE_BUILD_TYPE=Release
cmake --build build/tests --config Release
ctest --test-dir build/tests -C Release --output-on-failure
```

Use `ctest --test-dir build/tests -C Release -R scl2.toml --output-on-failure`
to run one test. CMake Tools can discover the same tests from the configured
test build directory. Test executables link the source tree's library targets
and use separate working directories under the build tree. They require no
installed copy of SharedCppLib2 or SCF.
