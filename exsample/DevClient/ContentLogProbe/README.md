# Creator Content Log probe

From the repository root, cross-build the SDK-only test DLL:

```sh
cmake -S exsample/DevClient/ContentLogProbe -B build-linux-DevClient-ContentLogProbe \
  -G Ninja --toolchain "$PWD/linux-xwin-toolchain.cmake" -DCMAKE_BUILD_TYPE=Release
cmake --build build-linux-DevClient-ContentLogProbe --target ContentLogProbe
```

Enable the game's Creator Content Log, then load `CheckSig.dll`,
`BedrockHookRuntime.dll`, and `ContentLogProbe.dll` in that order before
entering a local world. The probe calls `ContentLog::write` once per enable,
on the first valid local player spawn; there is no chat command. `ContentLogProbe.log` alongside the
DLL records `ContentLog::available()` and the unique `CPP_CONTENT_LOG_PROBE_…`
marker. Match that marker in the game's Content Log History or in the
game-generated `ContentLog*.txt` after quitting normally. The probe's own log
does not prove delivery.

## Offline lifecycle test

This checks callback-to-worker signaling, timeout, cancellation, late waits
and isolation between two enables. It does not require the game or Windows.
Run from this sample directory:

```sh
c++ -std=c++20 -pthread tests/write_receipt_test.cpp -o /tmp/write_receipt_test
/tmp/write_receipt_test
```
