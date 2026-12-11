#if WINDOWS_GAMING
using Windows.Gaming.Input;
#endif

namespace Fable2Launcher;

/// <summary>
/// How many XInput-class gamepads Windows currently reports connected, via
/// Windows.Gaming.Input. Used only to mark the "Gamepad N" dropdown entries
/// as connected/not connected -- a count, not an identity, so unlike a
/// per-slot name or brand label it can't tie the wrong physical pad to the
/// wrong slot even though Windows.Gaming.Input's enumeration order isn't
/// guaranteed to match the game's SDL-backed "gamepad1"-"gamepad4" order
/// (see docs/feature/enable-coop/technical.md). The one thing a count can
/// still get wrong is the total itself: a non-XInput pad the game's SDL/
/// HIDAPI backend sees (e.g. a DualSense over native Bluetooth) is invisible
/// to Windows.Gaming.Input.Gamepad, so it won't be counted here.
/// </summary>
public static class ConnectedGamepads
{
    /// <summary>
    /// The number of connected gamepads, or null when Windows.Gaming.Input can't be
    /// reached at all (older Windows, a restricted sandbox/VM). Null is distinct from
    /// 0 on purpose: callers show a plain "Gamepad N" with no claim either way rather
    /// than asserting "not connected" about pads they simply couldn't look for.
    /// </summary>
    public static int? GetConnectedCount()
    {
#if WINDOWS_GAMING
        try
        {
            return Gamepad.Gamepads.Count;
        }
        catch
        {
            return null;
        }
#else
        // No Linux equivalent wired up yet (the game counts pads through SDL,
        // which the launcher does not link). Null keeps the plain "Gamepad N"
        // labels rather than claiming "not connected" about pads nothing
        // looked for -- the same contract as an unreachable Windows.Gaming.Input.
        return null;
#endif
    }

    /// <summary>
    /// Calls <paramref name="onChanged"/> whenever a gamepad is plugged in or unplugged,
    /// so the dropdowns stay honest while the page is open instead of only refreshing
    /// when one is dropped down. The WinRT events arrive on a thread-pool thread, so the
    /// caller is responsible for marshalling to the UI thread. Does nothing (and reports
    /// false) where Windows.Gaming.Input is unavailable.
    /// </summary>
    public static bool TrySubscribe(Action onChanged)
    {
#if WINDOWS_GAMING

        try
        {
            Gamepad.GamepadAdded += (s, e) => onChanged();
            Gamepad.GamepadRemoved += (s, e) => onChanged();
            return true;
        }
        catch
        {
            return false;
        }
#else
        return false;
#endif
    }
}
