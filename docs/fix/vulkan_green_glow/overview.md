# Vulkan green glow on glass and shiny surfaces: overview

**Status:** open (branch fix/vulkan-green-glow; SDK branch fix/vulkan-green-glow) · **Last checked against:** a6ba107

## What players saw

On the Vulkan graphics mode (the default on Linux and the Steam Deck),
shiny and transparent objects — windows, bottles, glass — had a green hint to
them: a fine grid of green dots that the glow effects smeared into a green
glow on the surface. The D3D12 mode (the default on Windows) did not show it.

## What caused it

The game's shaders sometimes contain a "jump if not p0" instruction in front
of a block that already only runs "when p0" — the jump never changes anything,
because the pixels it would skip are skipped by the block's own condition
anyway. The Vulkan backend's shader translator still turned that jump into a
real branch, and the branch split the GPU's 2x2 pixel groups down the middle:
the texture lookups inside the block (the window glass samples two mist
textures) then returned wrong values for some pixels of every group. Those
wrong pixels were the green dot grid, and bloom turned the grid into a glow.

## What's different now

The Vulkan shader translator now recognises those redundant jumps and drops
them, so the block translates as ordinary predicated code and the pixel groups
stay together. Glass and other shiny surfaces render without the green glow.
The D3D12 mode is unchanged — it never had the problem.

## What you need to do

Nothing. The fix is in the game's own code; it applies to every Vulkan session.
