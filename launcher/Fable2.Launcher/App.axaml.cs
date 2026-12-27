using Avalonia;
using Avalonia.Controls.ApplicationLifetimes;
using Avalonia.Markup.Xaml;

namespace Fable2Launcher;

public partial class App : Application
{
    public override void Initialize() => AvaloniaXamlLoader.Load(this);

    public App()
    {
        // The WPF launcher had no system theme: one fixed palette. On a dark
        // system the dark variant painted the ComboBox's hover/pressed/selected
        // states black, hiding the dark text. Pin the light variant so the
        // selector boxes (and every themed control) keep the palette the
        // styles in App.axaml are written for, whatever the system theme is.
        RequestedThemeVariant = Avalonia.Styling.ThemeVariant.Light;
    }

    public override void OnFrameworkInitializationCompleted()
    {
        if (ApplicationLifetime is IClassicDesktopStyleApplicationLifetime desktop)
            desktop.MainWindow = new MainWindow();
        base.OnFrameworkInitializationCompleted();
    }
}