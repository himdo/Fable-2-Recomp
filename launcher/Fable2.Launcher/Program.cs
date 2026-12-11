using Avalonia;

namespace Fable2Launcher;

internal static class Program
{
    // Avalonia's desktop entry point: same shape as the WPF App's StartupUri,
    // opened in App.axaml's OnFrameworkInitializationCompleted.
    [System.STAThread]
    public static void Main(string[] args) =>
        BuildAvaloniaApp().StartWithClassicDesktopLifetime(args);

    public static AppBuilder BuildAvaloniaApp() =>
        AppBuilder.Configure<App>()
            .UsePlatformDetect()
            .LogToTrace();
}