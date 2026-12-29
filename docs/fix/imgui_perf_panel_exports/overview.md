# Export ImGui::GetIO, Text and TextUnformatted from rexruntime.dll

**Status:** merged · **Commits:** e6f81a1 (#350), SDK bd4654f (rexglue-sdk#95) · **Last checked against:** 58bcf8a

Release builds of the game were failing at link time: the F3 frame-metrics
overlay (added in #348's work) calls three Dear ImGui functions that the
runtime DLL never exported, so `fable_2.exe` could not finish linking.

The fix adds the three exports to the SDK's export list and updates the
submodule pin. Players see no difference — the overlay looked the same once
it built; it simply hadn't built.

[Implementation and tests](technical.md)