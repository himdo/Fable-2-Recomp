using Windows.Gaming.Input;

namespace Fable2Launcher;

/// <summary>
/// Friendly names of the currently connected XInput-class gamepads, in the
/// order Windows.Gaming.Input.Gamepad.Gamepads reports them. In practice (one
/// controller, or several identical ones) that order matches the
/// connection-order ordinal the game's SDL input backend assigns to
/// "gamepad1"-"gamepad4" (src/input/device_routing.h in the main project),
/// but with several different-brand controllers connected the two orderings
/// aren't guaranteed to agree -- this is a best-effort label, not something
/// the game reads.
/// </summary>
public static class ConnectedGamepads
{
    /// <summary>Index 0 = gamepad1, ... index 3 = gamepad4. Null where nothing is
    /// connected at that index, or no display name could be read.</summary>
    public static string?[] GetNames()
    {
        var names = new string?[4];
        try
        {
            IReadOnlyList<Gamepad> pads = Gamepad.Gamepads;
            for (int i = 0; i < pads.Count && i < names.Length; i++)
            {
                names[i] = RawGameController.FromGameController(pads[i])?.DisplayName;
            }
        }
        catch
        {
            // Windows.Gaming.Input unavailable (older Windows, or a restricted
            // sandbox/VM) -- callers fall back to the plain "Gamepad N" label.
        }
        return names;
    }
}
