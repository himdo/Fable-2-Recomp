# Fortune's Tower: two table hints drawn on top of each other: overview

**Status:** open (branch `fix/fortunes-tower-hint-overlap`) · **Commits:** — · **Last checked against:** a6ba107

## What players saw

In Fortune's Tower, when you dealt soon after sitting down, the "Adjust Bet" hint (the W A / S D
keycap, or the left stick on a controller) sometimes stayed on screen after the first row was
dealt. "Take Offer" then appeared in the same spot, and the two words were drawn on top of each
other.

## What changes

When the cards are dealt, "Adjust Bet" now fades away as it should, and "Take Offer" shows on its
own.

## Why it happened

The game fades its hints in and out. When the table opens, "Adjust Bet" fades in slowly, and that
fade pauses while a menu is open. If you dealt before it finished, the quicker fade-out at the
deal ended first, and the slow fade-in then brought the hint back. This comes from the game's own
table code, not from the platform. The recomp's adjusted copy of the table now lets the newest
fade on a hint win.

## What you need to do

Nothing. The adjusted table is written when the game starts.
