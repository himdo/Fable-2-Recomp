# Native entity visibility overview

**Status:** merged · **Commits:** 12047fa (#323) · **Last checked against:** c9b4832

In busy streets the game repeatedly decides whether each character is close enough to draw. The same decisions now run in native code. Character counts, view distance and update intervals stay the same.

No setting is required. Check that actors still appear at the usual distance when entering a town and when turning the camera. A frame rate improvement has not been measured in isolation.
