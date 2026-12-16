using Avalonia;

namespace Fable2Launcher;

internal static class Program
{
    // Avalonia's desktop entry point: same shape as the WPF App's StartupUri,
    // opened in App.axaml's OnFrameworkInitializationCompleted.
    //
    // "--prepare" is the one argument that skips the window: RecompLauncher runs
    // the setup step with no window at all (PrepareStep, recomplauncher.json),
    // so it takes the step's exit code and stops before Avalonia starts.
    // "--then-launch" is the exception for trying it by hand: run the step, then
    // open the launcher anyway, so its window and the folder it prepared can both
    // be looked at.
    [System.STAThread]
    public static void Main(string[] args)
    {
        if (PrepareStep.Wanted(args))
        {
            int exitCode = PrepareStep.Run(args);
            if (!PrepareStep.WantsWindow(args)) Environment.Exit(exitCode);
        }
        BuildAvaloniaApp().StartWithClassicDesktopLifetime(args);
    }

    public static AppBuilder BuildAvaloniaApp() =>
        AppBuilder.Configure<App>()
            .UsePlatformDetect()
            .LogToTrace();
}