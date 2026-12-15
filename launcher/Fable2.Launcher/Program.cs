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
    [System.STAThread]
    public static void Main(string[] args)
    {
        if (PrepareStep.Wanted(args)) Environment.Exit(PrepareStep.Run(args));
        BuildAvaloniaApp().StartWithClassicDesktopLifetime(args);
    }

    public static AppBuilder BuildAvaloniaApp() =>
        AppBuilder.Configure<App>()
            .UsePlatformDetect()
            .LogToTrace();
}