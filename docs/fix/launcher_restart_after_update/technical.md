# Launcher not restarting after an update: technical notes

**Status:** open PR #369 · **Commits:** b163937 (#369) · **Last checked against:** 7a07bdb

## Symptom

Update a packaged release from the launcher and press **Restart launcher**. The old launcher ends with an unhandled exception and the new one doesn't start. Seen with the 1.7.0 launcher on Windows (`docs/feature/engine_0_15/technical.md`).

## Root cause

- **Verified** (`launcher/build-launcher.cmd`, `launcher/build-launcher.sh`): the launcher is published as a self-contained single file, so the .NET libraries are inside its exe.
- **Verified** (`Apply` in `launcher/Fable2.Launcher/ReleaseUpgrade.cs`): the upgrade renames the running exe away and puts the new one under the same name.
- **Verified** (test program, see Verification): .NET loads a library from the exe the first time it is used, and after the switch that fails with `FileNotFoundException`. It is not only `System.Diagnostics.Process`: every library not used yet is lost. If the two exes have the same layout it works, which hides the fault.
- **Verified** (read in the code): `RestartLauncher` in `MainWindow.axaml.cs` has a `catch` for a failed start, and the exception was still unhandled. (Inference) The library is needed to compile the method, before its `try` begins.

## What changed

`launcher/Fable2.Launcher/ReleaseUpgrade.cs`: `Apply` calls the new `LoadAllAssemblies` before it touches any file. It follows the references from the launcher's own assembly and loads each one. A reference that isn't shipped is skipped. No function was named.

## Verification

On Windows 11:

- A small console program with the launcher's `ReleaseUpgrade.cs` and `UpdateChecker.cs`, published like the launcher, upgrades itself to a second exe of another size, then starts it and uses two more libraries. Before: all three fail with `FileNotFoundException`. After: all three work and the new exe runs. The upgrade took 647 ms before and 636 ms after, with 23 and 67 assemblies loaded.
- `dotnet run --project tests/Fable2.Launcher.ConfigTests -c Release` passes. The new test, `LoadsTheLauncherBeforeTheSwitch`, fails without the change and names `System.Diagnostics.Process`.
- In the real window, with a Debug launcher and a local zip as in `tests/README.md`. Before: after **Restart launcher** the old one ends with an error code and nothing opens. After: it ends with status 0 and the new one opens, the files are the new release's and the saves and settings are as before.

## Not tested

- An update on Linux. The release there is a `.tar.gz` and the launcher only installs a zip by itself, so it opens the release page instead (`PackageName` in `UpdateChecker.cs`). The launcher tests pass there.
- Libraries loaded by name only, without a reference. None is known in the launcher.
