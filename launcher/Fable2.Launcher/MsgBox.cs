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

    /// <summary>Asks a yes-or-no question; true when the user picks <paramref name="yes"/>.
    /// Closing the dialog any other way is no.</summary>
    public static async Task<bool> ConfirmAsync(Window owner, string message, string title, string yes, string no)
    {
        var text = new TextBlock
        {
            Text = message,
            TextWrapping = TextWrapping.Wrap,
            MaxWidth = 420,
            Margin = new Thickness(24, 20, 24, 16),
            Foreground = Brushes.White,
        };
        var yesButton = new Button { Content = yes, MinWidth = 96, Classes = { "primary" } };
        var noButton = new Button { Content = no, MinWidth = 96, Classes = { "secondary" }, Margin = new Thickness(10, 0, 0, 0) };
        var dialog = new Window
        {
            Title = title,
            Background = new SolidColorBrush(Color.Parse("#FF131D1C")),
            SizeToContent = SizeToContent.WidthAndHeight,
            CanResize = false,
            WindowStartupLocation = WindowStartupLocation.CenterOwner,
            Content = new StackPanel
            {
                Children =
                {
                    text,
                    new StackPanel
                    {
                        Orientation = Orientation.Horizontal,
                        HorizontalAlignment = HorizontalAlignment.Center,
                        Margin = new Thickness(0, 0, 0, 18),
                        Children = { yesButton, noButton },
                    },
                },
            },
        };
        bool answer = false;
        yesButton.Click += (_, _) =>
        {
            answer = true;
            dialog.Close();
        };
        noButton.Click += (_, _) => dialog.Close();
        await dialog.ShowDialog(owner);
        return answer;
    }
}