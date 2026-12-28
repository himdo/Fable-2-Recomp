# Protect hand-tuned overrides and reject ambiguous recomp patches

**Status** · Prepared for review against 9233b84.

A file saved by a Windows editor can start with an invisible UTF-8 marker. The generator used to miss the hand-tuned notice after that marker. It now leaves the file alone. It also checks every requested function name before generating any output.

The existing `LookStickProcess_83045778` implementation in `unsorted/` has a hand-written handler wrapper. Generating another definition under `camera/` would duplicate its symbol. Its role is still under review, so this change keeps its name, location and executable code intact.

[Implementation and tests](technical.md)
