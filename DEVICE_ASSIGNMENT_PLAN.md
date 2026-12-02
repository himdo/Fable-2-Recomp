# Device Assignment Implementation Plan

## Overview
Fable 2 co-op mode allows 2 players to play together. Currently:
- Player 1: Always keyboard/mouse
- Player 2: Always first connected gamepad

This plan enables flexible device assignment:
- P1 can use: keyboard or any gamepad
- P2 can use: keyboard or any gamepad

## Current Status

### ✅ Completed
1. Config infrastructure (`device_assignment` field)
2. Launcher UI (device selection ComboBoxes)
3. Config file read/write
4. Parsing infrastructure (DeviceAssignment struct)

### 🔲 Remaining Work

## Phase 1: Keyboard Device Routing (Medium Complexity)

**Goal**: Support keyboard for both P1 and P2

**Changes needed**:
1. **keyboard_gamepad.h**: Modify `KeyboardGamepadDriver`
   - Create multiple synthetic device IDs (one per keyboard player)
   - `EnumerateDevices()`: Create devices based on `device_assignment`
   - `GetDeviceState()`: Use correct keyboard map (map_p1 or map_p2)
   
2. **Strategy**:
   ```cpp
   // Parse device_assignment: "P1:keyboard,P2:gamepad1"
   DeviceAssignment p1 = DeviceAssignment::Parse(device_assignment, 0);
   DeviceAssignment p2 = DeviceAssignment::Parse(device_assignment, 1);
   
   // If p1 uses keyboard: create device with ID1 (uses keyboard_gamepad_map)
   // If p2 uses keyboard: create device with ID2 (uses keyboard_gamepad_map_p2)
   // Each routed to its player
   ```

**Complexity**: Medium
- Requires refactoring bindings refresh logic
- Need to store per-player keybindings
- Device IDs must be predictable and unique

## Phase 2: Gamepad Device Routing (High Complexity)

**Goal**: Support flexible gamepad assignment (P1:gamepad2, P2:gamepad1, etc.)

**Challenge**: The ReXGlue SDK's XInput driver already handles gamepad enumeration
- Current behavior: SDL driver enumerates physical gamepads and assigns sequentially
- Need to remap which gamepad goes to which player

**Options**:
1. **Custom XInput wrapper** (too invasive)
2. **Device priority/filtering** (modify SDK behavior)
3. **Post-process routing** (remap device IDs after SDK assignment)

**Current blocker**: Unclear how to remap XInput devices without modifying SDK internals

## Phase 3: Input Merge (High Complexity)

**Current behavior**: 
- Synthetic keyboard device is auto-merged with physical gamepads
- Both contribute to same player

**New requirement**:
- P1 input = device_assignment[P1] only
- P2 input = device_assignment[P2] only
- No mixing between devices

**Changes**:
- Modify device merging logic in SDK input system
- Implement device filtering per-player

## Implementation Steps

### Step 1: Support Keyboard for P2 (Recommended First)
1. Modify `KeyboardGamepadDriver::EnumerateDevices()`
   - Parse `device_assignment`
   - Create device for each player using keyboard
   - Use unique device IDs

2. Modify `GetDeviceState()` 
   - Determine which player this device serves
   - Use correct keybind map (keyboard_gamepad_map or keyboard_gamepad_map_p2)

3. Update `RefreshBindings()`
   - Load both maps (bindings_ for P1, bindings_p2_ for P2)
   - Lazy-load based on device

4. Test with:
   - P1:keyboard, P2:keyboard (double keyboard support!)
   - P1:keyboard, P2:gamepad1 (original behavior)

### Step 2: Support Gamepad Remapping
*Deferred to future work - requires deeper SDK integration*

### Step 3: Input Filtering
*Deferred to future work - requires SDK changes*

## Current Test Cases

```
device_assignment = "P1:keyboard,P2:gamepad1"      # Original behavior
device_assignment = "P1:gamepad1,P2:keyboard"       # Swapped devices
device_assignment = "P1:keyboard,P2:keyboard"       # Both keyboards (fun!)
```

## Code Locations

- **Config**: `src/core/fable2_config.h/cpp`
- **CVars**: `src/main.cpp`
- **Driver**: `src/input/keyboard_gamepad.h`
- **Launcher**: `launcher/Fable2.Launcher/`

## Notes

The main blocker for full implementation is understanding how to safely remap
XInput gamepads without modifying the ReXGlue SDK. The keyboard routing is
straightforward and should be completed first.

Device assignment parsing is working. The launcher UI is functional. The config
system is ready. We just need to wire it into the input driver.
