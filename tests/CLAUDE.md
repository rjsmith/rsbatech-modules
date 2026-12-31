# Unit tests

Run from the repository root with `RACK_DIR=... make test`, or from here with `make -C tests RACK_DIR=...`.

Where tests go:
- Shared logic (`src/mapping/`): `test_mapping_module.cpp`, against `FakeModule` (`fake_module.hpp`), a `MappingModule` with no transport whose `FakeLink` records every call to the controller. The larger groups are in `persistence_cases.hpp`, `memory_cases.hpp`, `library_cases.hpp` and `label_cases.hpp`, which it registers.
- A transport's link and decoder: `test_e1_protocol.cpp` (Orestes-One) and `test_osc_protocol.cpp` (Pylades). The decoders feed a `FakeModule`.
- A real module: `test_orestes_module.cpp` and `test_pylades_module.cpp`, for what only it has: its saved keys and leftover-memory check (`module_cases.hpp`), its transport fields, and under `tsan` the stress tests.

- Run a subset with `make -C tests RACK_DIR=... run FILTER=Osc` (matches on test name). A filter with an apostrophe breaks the shell.
- `make -C tests RACK_DIR=... tsan` also builds the `stress_*.cpp` threading tests with ThreadSanitizer (into `tests/build/tsan`). With it, the two module test files also include `stress_module_cases.hpp`, which runs each module in an `Engine` on its own thread while the test learns, clears and saves on the UI thread. They reproduce races that have been fixed (T4, T5, T8 in `docs/review/phase1-threading.md`), so ThreadSanitizer should report nothing. `make test` leaves them out.
- `make -C tests RACK_DIR=... asan` runs the tests under AddressSanitizer (into `tests/build/asan`); `make -C tests RACK_DIR=... leaks` (macOS) runs them under the system `leaks` tool. ASan should print no reports. `leaks` reports the test names the harness keeps for the whole run, so it exits non-zero; any other leak is new. Under `leaks` the forked crash checks don't run (`docs/review/phase5-memory.md`).
- `test::runsWithoutCrash()` (in `module_fixture.hpp`) runs code in a forked child, so a test can show a crash without ending the run.
- Include the plugin header as `"../src/plugin.hpp"`, because Rack's own `plugin.hpp` comes first on the include path. `OscReceiver.hpp` needs `OscSender.hpp` included before it.
- `APP` is per thread in Rack 2: a test thread that uses it must call `rack::contextSet()` first.
