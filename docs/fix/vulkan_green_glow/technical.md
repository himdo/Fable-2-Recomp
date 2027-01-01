# Vulkan green glow on glass and shiny surfaces: technical

**Status:** merged · **Commits:** 3cd2ad3 (#287), SDK 62d4f25 (rexglue-sdk#57) · **Last checked against:** a6ba107

The text describes SDK 0.10. In SDK 0.15 `REX_DUMP_SHADERS` is `REX_GPU_XENOS_DUMP_SHADERS`, `render_target_path_vulkan` is `gpu.vulkan.render_target_path`, and the shader translator is in `src/gpu/xenos/`.

## Symptom

Shiny and transparent objects — windows, bottles, glass — carried a green
hint on the Vulkan backend (Linux): a grid of green/cyan dots that bloom
turned into a glow. Direct3D 12 (the default backend on Windows) rendered the
same objects correctly, so the difference was in the Vulkan-only part of the
SDK: the SPIR-V shader translator.

## Root cause

Some Fable II pixel shaders contain a predicated forward jump over a block
whose execs are all predicated the opposite way, for example:

```
/*    2.0 */ (!p0) jmp L7
/*    2.1 */  (p0) exec
/*   17   */     (p0) tfetch1D r1.xyz_, r1.x, tf4     <- mist lookup
/*   18   */     (p0) tfetch1D r2.xyz_, r2.x, tf5
/*    3.0 */  (p0) exec
             ...
             label L7
```

(shader `014F8A02DB7B19CA`, dumped with `REX_DUMP_SHADERS`; the window glass
uses exactly this shape with its mist lookup textures).

The jump does nothing for a pixel: when the predicate would take the jump,
the `(p0) exec` blocks it skips are already skipped by predication. But
`SpirvShaderTranslator::ProcessJumpInstruction` emitted it as a real branch
anyway. That branch splits the 2x2 pixel quad — some pixels of a quad go to
the main loop's continue block while the others fall through and run the
skipped block — and the explicit-gradient texture fetches inside the block
then return garbage for some pixels of every quad. That garbage is the
green/cyan dot grid, and bloom turns it into the glow. D3D12's DXBC translator
emits the same jump, but the D3D12 backend rendered the quads correctly, which
is why the bug is Vulkan-only.

## The fix

- `ShaderTranslator::IsPredicatedJumpRedundant` (new, shared base class,
  `include/rex/graphics/pipeline/shader/translator.h` and
  `src/graphics/pipeline/shader/translator.cpp`): a forward predicated jump is
  redundant when everything in the range it would skip is a `cnop` or a
  non-ending exec predicated on the OPPOSITE condition, nothing jumps, calls
  or loops into the range (`Shader::label_addresses()`), and no ALU instruction
  in the range writes the predicate (`kAluOpChangedStatePredicate`). Backward
  jumps, empty ranges and targets past the control flow bound are rejected.
- `SpirvShaderTranslator::ProcessJumpInstruction`
  (`src/graphics/pipeline/shader/spirv_translator.cpp`) returns early for a
  redundant jump instead of emitting the branch, so the range translates as
  ordinary predicated execs and the quads stay together.

The helper lives in the shared `ShaderTranslator` base, but only the SPIR-V
(Vulkan) translator calls it. The DXBC (D3D12) translator is untouched — it
already rendered correctly.

## How it was found

- The user report: green glow on glass and shiny surfaces, Vulkan only; a
  quick test is `render_target_path_vulkan = fsi` or D3D12, which both make
  the glow go away.
- Dumping the ucode of every shader the running game used
  (`REX_DUMP_SHADERS`, 207 shaders in a Bowerstone Market session): 82
  predicated jumps, 50 of them matching the redundant pattern (all `(!p0)`
  jumps over `(p0) exec` blocks), including the window-glass mist-lookup
  shader above.

## Verified

- Linux Release build (clang, `./build.sh`), NVIDIA GeForce RTX 3070, driver
  620.73.04, Wayland. The game boots, travels to Bowerstone Market and
  renders; the glow is gone (user-tested: "this is working now").
- No new compiler warnings from the changed files.

## Not verified

- Other GPUs (RADV/Mali) and the `fsi` render-target path — the old code was
  correct there by accident of the quad behaviour, the new code removes the
  split entirely, so they should follow, but were not tested.
- D3D12/Windows — the changed code path is SPIR-V-only, so D3D12 is unchanged
  by construction; it was not re-run.
- No scenario checks it: the check is visual (the dot grid), and the console
  has no pixel-reading command (`expect` reads guest memory, `shot` saves a
  PNG but the scene is not pixel-deterministic across runs, the camera drifts).
