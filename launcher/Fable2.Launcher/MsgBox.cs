// A small modal message box: Avalonia ships no built-in MessageBox, and the
// WPF launcher used MessageBox.Show throughout. Same contract: block the
// caller until the user closes it, themed like the launcher.
using Avalonia;
using Avalonia.Controls;
using Avalonia.Layout;
using Avalonia.Media;

namespace Fable2Launcher;

internal static class MsgBox
{
    public static void Show(Window? owner, string message, string title)
    {
        var text = new TextBlock
        {
            Text = message,
            TextWrapping = TextWrapping.Wrap,
            MaxWidth = 420,
            Margin = new Thickness(24, 20, 24, 16),
            Foreground = Brushes.White,
        };
        var ok = new Button
        {
            Content = "OK",
            MinWidth = 96,
            HorizontalAlignment = HorizontalAlignment.Center,
            Classes = { "primary" },
        };
        // The .primary class style lives in App.axaml and applies on its own.
        var dialog = new Window
        {
            Title = title,
            Background = new SolidColorBrush(Color.Parse("#FF131D1C")),
            SizeToContent = SizeToContent.WidthAndHeight,
            CanResize = false,
            WindowStartupLocation = owner is null
                ? WindowStartupLocation.CenterScreen
                : WindowStartupLocation.CenterOwner,
            Content = new StackPanel { Children = { text, ok } },
        };
        ok.Click += (_, _) => dialog.Close();
        // ShowDialog only has the owner overload; a null owner is fine (the
        // dialog centres on screen, set above).
        dialog.ShowDialog(owner!);
    }
}