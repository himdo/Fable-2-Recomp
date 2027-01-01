// The Linux launcher's main window: the port of the WPF MainWindow.xaml.cs
// (launcher/Fable2.Launcher/MainWindow.xaml.cs) onto Avalonia, over the same
// shared logic files. The structure and every handler name follow the WPF
// version so the two stay diffable; the WPF-only idioms are replaced:
//
//   MessageBox.Show            -> MsgBox.Show (MsgBox.cs)
//   OpenFileDialog/OpenFolder  -> StorageProvider pickers (async)
//   Dispatcher.BeginInvoke     -> Dispatcher.UIThread.Post
//   PreviewKeyDown             -> tunneling KeyDown handler
//   Border.MouseDown + button  -> PointerPressed + PointerUpdateKind
//   OnClosing override         -> Closing event
//   Visibility.Collapsed       -> IsVisible = false
//   fable_2.exe / Fable2Launcher.exe -> UpgradePaths.Game / .Launcher
//
// One WPF feature has no Avalonia 11 equivalent and is dropped: the device
// dropdowns refreshed their labels on DropdownOpened (the event does not
// exist on Avalonia's ComboBox). It only mattered for the connected-pad
// labels, which Linux reports as "unknown" anyway (ConnectedGamepads).
using System.Diagnostics;
using System.Globalization;
using System.IO;
using Avalonia;
using Avalonia.Controls;
using Avalonia.Controls.Primitives;
using Avalonia.Layout;
using Avalonia.Input;
using Avalonia.Interactivity;
using Avalonia.Media;
using Avalonia.Styling;
using Avalonia.VisualTree;
using Avalonia.Platform.Storage;
using Avalonia.Threading;

namespace Fable2Launcher;

public partial class MainWindow : Window
{
    private readonly Dictionary<string, string> _values = new(StringComparer.OrdinalIgnoreCase);
    private string? _gameDirectory;
    private string? _executableDirectory;
    private bool _loading = true;

    // In-place upgrade state. _updating: an upgrade is running. _updateInstalling: it is
    // switching files and can no longer be stopped. _updated: it is done, and this old
    // launcher must only restart into the new one.
    private AvailableUpdate? _update;
    private string? _installedVersion;
    private string? _appVersion;
    private CancellationTokenSource? _updateCancel;
    private bool _updating;
    private bool _updateInstalling;
    private bool _updated;
    private bool _closeAfterUpdate;

    // Advanced Options page state.
    private Fable2ConfigValues _advanced = new();
    private readonly List<(string key, CheckBox check)> _patchChecks = new();
    // (name block, description block, name key, description key, unstable) for
    // re-rendering the patch rows without touching the checkbox state.
    private readonly List<(TextBlock nameBlock, TextBlock descriptionBlock, string nameKey, string descriptionKey, bool unstable)> _patchRowTexts = new();
    private Border? _activeKeyField;

    /// <summary>
    /// One editable "host key -> guest input" list: the panel the rows live in, plus the
    /// capture fields and button dropdowns of each row, index-aligned. There are two of
    /// them in co-op (player 1's keyboard_gamepad_map and player 2's
    /// keyboard_gamepad_map_p2), which is why the row-building code takes one of these
    /// instead of writing to fixed fields.
    /// </summary>
    private sealed class KeybindEditor
    {
        public KeybindEditor(StackPanel host) { Host = host; }
        public StackPanel Host { get; }
        public List<Border> KeyFields { get; } = new();
        public List<ComboBox> ButtonCombos { get; } = new();
    }

    private KeybindEditor? _binds1;
    private KeybindEditor? _binds2;
    // The pub game table keys (pubgame_key_map), laid over player 1's map at a table.
    private KeybindEditor? _pubgameKeys;

    // Co-op device assignment: "keyboard" or "gamepad1".."gamepad4" per player.
    private string _player1Device = "keyboard";
    private string _player2Device = "gamepad1";
    // Set once the pad add/remove events are wired (see LoadDeviceAssignment).
    private bool _gamepadEventsHooked;
    private static readonly IBrush MutedBrush = new SolidColorBrush(Color.FromRgb(0x8A, 0x99, 0x92));
    // Red accent for unstable/experimental patches.
    private static readonly IBrush UnstableBrush = new SolidColorBrush(Color.FromRgb(0xE0, 0x66, 0x66));

    // Keybind capture field: the press-to-set host key box.
    private sealed class KeyCaptureField
    {
        public Border Border = null!;
        public TextBlock Text = null!;
        public string Value = "";
    }

    private static readonly IBrush KeyIdleBackground = new SolidColorBrush(Color.FromRgb(0xF3, 0xEE, 0xE4));
    private static readonly IBrush KeyIdleBorder = new SolidColorBrush(Color.FromArgb(0x88, 0x7C, 0x6A, 0x48));
    private static readonly IBrush KeyListeningBackground = new SolidColorBrush(Color.FromRgb(0xE8, 0xF0, 0xF8));
    private static readonly IBrush KeyListeningBorder = new SolidColorBrush(Color.FromRgb(0x4A, 0x90, 0xD9));
    private static readonly IBrush KeyFieldText = new SolidColorBrush(Color.FromRgb(0x17, 0x20, 0x20));

    public MainWindow()
    {
        InitializeComponent();
        LoadPresetCatalog();
        // Tunnel so the keybind capture sees a press before the focused control.
        AddHandler(KeyDownEvent, MainWindow_PreviewKeyDown, RoutingStrategies.Tunnel);
        SetDefaults();
        // Before anything reads the folder: an upgrade that was cut short is undone here.
        UpgradeRecovery recovery = ReleaseUpgrader.Recover(AppContext.BaseDirectory);
        DetectGameDirectory();
        _loading = false;
        RefreshSummary();
        if (recovery == UpgradeRecovery.RolledBack)
            StatusText.Text = "An update was interrupted, so the previous version was put back. You can update again.";
        Loaded += async (_, _) =>
        {
            Task hardware = ProbeHardwareAsync();
            if (recovery == UpgradeRecovery.Failed)
                MsgBox.Show(this,
                    "An earlier update did not finish and could not be undone automatically.\n\n" +
                    $"Your previous files are in \"{UpgradePaths.WorkFolder}\\backup\" in the launcher's folder. " +
                    "Close the game and every other launcher window, then start the launcher again. " +
                    "If this message stays, copy those files back over the launcher's folder.",
                    "Update not finished");
            await ShowAvailableUpdateAsync();
            await hardware; // Runs alongside the update check; never throws.
            await AskFirstLaunchAsync();
        };
        _appVersion = UpdateChecker.ReadInstalledVersion(AppContext.BaseDirectory) ?? "???";
        InitLocalization();
        Closing += (_, e) =>
        {
            // Closing while files are being switched would leave the next start to undo
            // it, so the window waits: the switch takes about a second. Before that,
            // closing cancels.
            if (_updating)
            {
                e.Cancel = true;
                _closeAfterUpdate = true;
                if (!_updateInstalling) _updateCancel?.Cancel();
            }
        };
    }

    // ---- Localized strings (locales.txt) ----

    private void InitLocalization()
    {
        foreach (string code in Localization.AvailableLocales)
            LocaleSelector.Items.Add(new ComboBoxItem { Content = Localization.GetDisplayName(code), Tag = code });
        foreach (object item in LocaleSelector.Items)
            if (item is ComboBoxItem { Tag: string code } && string.Equals(code, Localization.CurrentLocale, StringComparison.OrdinalIgnoreCase))
                LocaleSelector.SelectedItem = item;
        RefreshLocalizedText();
    }

    private void LocaleSelectorChanged(object? sender, SelectionChangedEventArgs e)
    {
        if (_loading) return;
        if (e.AddedItems.Count == 0 || e.AddedItems[0] is not ComboBoxItem { Tag: string code }) return;
        if (string.Equals(code, Localization.CurrentLocale, StringComparison.OrdinalIgnoreCase)) return;
        if (!Localization.SetLocale(code)) return;
        RefreshLocalizedText();
    }

    private void RefreshLocalizedText()
    {
        Title = Localization.GetText("Launcher_Title");
        BrandSubtitle.Text = Localization.GetText("Launcher_Subtitle");
        VersionText.Text = Localization.GetText("Launcher_Version", null, _appVersion ?? "???");

        MergeLocalesMenuItem.Header = Localization.GetText("Launcher_MergeLocales");
        MergePortugueseItem.Header = Localization.GetText("Launcher_MergePortuguesePack");
        RemovePortugueseItem.Header = Localization.GetText("Launcher_RemovePortuguesePack");

        AdvancedOptionsButton.Content = Localization.GetText("Launcher_AdvancedOptions");
        PerformanceButton.Content = Localization.GetText("Launcher_Performance");
        LastSessionTitle.Text = Localization.GetText("Launcher_PerfLastSession");
        LastSessionButton.Content = Localization.GetText("Launcher_PerfOpenHistory");
        SaveButton.Content = Localization.GetText("Launcher_SaveSettings");
        LaunchButton.Content = Localization.GetText("Launcher_PlayFableII");
        BenchmarkButton.Content = Localization.GetText("Launcher_Benchmark");
        ToolTip.SetTip(BenchmarkButton, Localization.GetText("Launcher_TooltipBenchmark"));
        RendererLabel.Text = Localization.GetText("Launcher_Renderer");
        ToolTip.SetTip(RendererCombo, Localization.GetText("Launcher_TooltipRenderer"));
        SaveAdvancedButton.Content = Localization.GetText("Launcher_SaveAdvancedSettings");
        BackButton.Content = Localization.GetText("Launcher_BackToLauncher");
        ExtractButton.Content = Localization.GetText("Launcher_ExtractFromISO");
        ExtractionTitleText.Text = Localization.GetText("Launcher_ExtractingFromISO");
        StopButton.Content = Localization.GetText("Launcher_Stop");
        CancelButton.Content = Localization.GetText("Launcher_Cancel");
        ExtractAnywaysButton.Content = Localization.GetText("Launcher_ExtractAnyways");
        UpdateStartButton.Content = Localization.GetText("Launcher_UpdateNow");
        UpdatePageButton.Content = Localization.GetText("Launcher_ReleaseNotes");
        UpdateCloseButton.Content = Localization.GetText("Launcher_NotNow");

        GraphicsTitle.Text = Localization.GetText("Launcher_Graphics");
        RecommendedTitle.Text = Localization.GetText("Launcher_RecommendedSettings");
        RevertPresetButton.Content = Localization.GetText("Launcher_RevertPreset");
        GameLocationTitle.Text = Localization.GetText("Launcher_GameLocation");
        OriginalGameFilesLabel.Text = Localization.GetText("Launcher_OriginalGameFiles");
        EffectiveQualityTitle.Text = Localization.GetText("Launcher_EffectiveQuality");
        UpdateKeybindsSectionText();
        MouseTitle.Text = Localization.GetText("Launcher_Mouse");
        PatchesTitle.Text = Localization.GetText("Launcher_Patches");
        ExperimentalTitle.Text = Localization.GetText("Launcher_Experimental");
        ExperimentalTitle.Foreground = UnstableBrush;
        PerformanceTitle.Text = Localization.GetText("Launcher_Performance");
        MinimapTitle.Text = Localization.GetText("Launcher_Minimap");
        PhotoModeTitle.Text = Localization.GetText("Launcher_PhotoMode");

        // Static text panels: field labels, bold labels and descriptions.
        // Every one of these carries a Launcher_* key in locales.txt; a locale
        // missing one falls back to English.
        OutputResolutionLabel.Text = Localization.GetText("Launcher_FieldOutputResolution");
        InternalRenderScaleLabel.Text = Localization.GetText("Launcher_FieldInternalRenderScale");
        TextureFilteringLabel.Text = Localization.GetText("Launcher_FieldTextureFiltering");
        DisplayModeLabel.Text = Localization.GetText("Launcher_FieldDisplayMode");
        AntiAliasingLabel.Text = Localization.GetText("Launcher_FieldAntiAliasing");
        AntiAliasingDescription.Text = Localization.GetText("Launcher_DescriptionAntiAliasing");
        GuestFpsLimitLabel.Text = Localization.GetText("Launcher_FieldGuestFpsLimit");
        GuestFpsLimitDescription.Text = Localization.GetText("Launcher_DescriptionGuestFpsLimit");
        HostFpsLimitLabel.Text = Localization.GetText("Launcher_FieldHostFpsLimit");
        HostFpsLimitDescription.Text = Localization.GetText("Launcher_DescriptionHostFpsLimit");
        VerticalSyncLabel.Text = Localization.GetText("Launcher_LabelVerticalSync");
        VerticalSyncDescription.Text = Localization.GetText("Launcher_DescriptionVerticalSync");
        InternalScaleDescription.Text = Localization.GetText("Launcher_DescriptionInternalScale");
        HostKeyToGuestInputLabel.Text = Localization.GetText("Launcher_FieldHostKeyToGuestInput");
        AddBindingButton.Content = Localization.GetText("Launcher_ButtonAddBinding");
        ResetKeybindsButton.Content = Localization.GetText("Launcher_ButtonResetKeybinds");
        HostKeyHintDescription.Text = Localization.GetText("Launcher_DescriptionHostKeyHint");
        PubGamesTitle.Text = Localization.GetText("Launcher_PubGames");
        PubgameMouseCursorLabel.Text = Localization.GetText("Launcher_LabelPubgameMouseCursor");
        PubgameMouseCursorDescription.Text = Localization.GetText("Launcher_DescriptionPubgameMouseCursor");
        PubgameHostKeyToGuestInputLabel.Text = Localization.GetText("Launcher_FieldHostKeyToGuestInput");
        PubgameAddBindingButton.Content = Localization.GetText("Launcher_ButtonAddBinding");
        PubgameResetKeybindsButton.Content = Localization.GetText("Launcher_ButtonResetKeybinds");
        PubgameKeyHintDescription.Text = Localization.GetText("Launcher_DescriptionPubgameKeyHint");

        // The co-op panel and player 2's keybind panel.
        CoopTitle.Text = Localization.GetText("Launcher_Coop");
        CoopDescription.Text = Localization.GetText("Launcher_DescriptionCoop");
        EnableCoopCheck.Content = Localization.GetText("Launcher_LabelEnableCoop");
        Player1DeviceLabel.Text = Localization.GetText("Launcher_FieldPlayer1Device");
        Player2DeviceLabel.Text = Localization.GetText("Launcher_FieldPlayer2Device");
        CoopJoinInGameCheck.Content = Localization.GetText("Launcher_LabelCoopJoinInGame");
        CoopJoinInGameDescription.Text = Localization.GetText("Launcher_DescriptionCoopJoinInGame");
        Player2KeybindsTitle.Text = Localization.GetText("Launcher_KeybindsPlayer2Keyboard");
        Player2KeybindsDescription.Text = Localization.GetText("Launcher_DescriptionPlayer2Keybinds");
        HostKeyToGuestInputLabel2.Text = Localization.GetText("Launcher_FieldHostKeyToGuestInput");
        AddBinding2Button.Content = Localization.GetText("Launcher_ButtonAddBinding");
        ResetKeybinds2Button.Content = Localization.GetText("Launcher_ButtonResetKeybinds");
        ClearKeybinds2Button.Content = Localization.GetText("Launcher_ButtonClearBindings");
        ToolTip.SetTip(ClearKeybinds2Button, Localization.GetText("Launcher_TooltipClearPlayer2Bindings"));
        // The device dropdown items and the hint line under them are built in code.
        RefreshGamepadConnectionLabels();

        MouseLookLabel.Text = Localization.GetText("Launcher_LabelMouseLook");
        MouseLookDescription.Text = Localization.GetText("Launcher_DescriptionMouseLook");
        MouseSensitivityLabel.Text = Localization.GetText("Launcher_FieldMouseSensitivity");
        CameraModeLabel.Text = Localization.GetText("Launcher_FieldCameraMode");
        CameraModeDescription.Text = Localization.GetText("Launcher_DescriptionCameraMode");
        AimLabel.Text = Localization.GetText("Launcher_FieldAim");
        AimDescription.Text = Localization.GetText("Launcher_DescriptionAim");
        InvertCameraLabel.Text = Localization.GetText("Launcher_FieldInvertCamera");
        InvertAimLabel.Text = Localization.GetText("Launcher_FieldInvertAim");
        InvertDescription.Text = Localization.GetText("Launcher_DescriptionInvert");
        AimSensitivityLabel.Text = Localization.GetText("Launcher_FieldAimSensitivity");
        AimSensitivityDescription.Text = Localization.GetText("Launcher_DescriptionAimSensitivity");
        PatchesDescription.Text = Localization.GetText("Launcher_DescriptionPatches");
        HotFuncYieldDescription.Text = Localization.GetText("Launcher_DescriptionHotFuncYield");
        HotFuncYieldLabel.Text = Localization.GetText("Launcher_FieldHotFuncYieldEvery");
        PreloadGameDataLabel.Text = Localization.GetText("Launcher_LabelPreloadGameData");
        PreloadGameDataDescription.Text = Localization.GetText("Launcher_DescriptionPreloadGameData");
        PerformanceCoresLabel.Text = Localization.GetText("Launcher_LabelPerformanceCores");
        PerformanceCoresDescription.Text = Localization.GetText("Launcher_DescriptionPerformanceCores");
        AudioTitle.Text = Localization.GetText("Launcher_AudioTitle");
        AudioOutputLabel.Text = Localization.GetText("Launcher_FieldAudioOutput");
        AudioOutputDescription.Text = Localization.GetText("Launcher_DescriptionAudioOutput");
        ShowMinimapLabel.Text = Localization.GetText("Launcher_LabelShowMinimap");
        ShowMinimapDescription.Text = Localization.GetText("Launcher_DescriptionShowMinimap");
        MinimapArrowLabel.Text = Localization.GetText("Launcher_LabelMinimapArrow");
        MinimapArrowDescription.Text = Localization.GetText("Launcher_DescriptionMinimapArrow");
        MinimapTrailLabel.Text = Localization.GetText("Launcher_LabelMinimapTrail");
        MinimapTrailDescription.Text = Localization.GetText("Launcher_DescriptionMinimapTrail");
        MinimapMerchantsLabel.Text = Localization.GetText("Launcher_LabelMinimapMerchants");
        MinimapMerchantsDescription.Text = Localization.GetText("Launcher_DescriptionMinimapMerchants");
        MinimapVillagersLabel.Text = Localization.GetText("Launcher_LabelMinimapVillagers");
        MinimapVillagersDescription.Text = Localization.GetText("Launcher_DescriptionMinimapVillagers");
        MinimapEnemiesLabel.Text = Localization.GetText("Launcher_LabelMinimapEnemies");
        MinimapEnemiesDescription.Text = Localization.GetText("Launcher_DescriptionMinimapEnemies");
        EnablePhotoModeLabel.Text = Localization.GetText("Launcher_LabelEnablePhotoMode");
        EnablePhotoModeDescription.Text = Localization.GetText("Launcher_DescriptionEnablePhotoMode");
        ToggleKeyLabel.Text = Localization.GetText("Launcher_FieldToggleKey");
        ScreenshotKeyLabel.Text = Localization.GetText("Launcher_FieldScreenshotKey");
        ControllerShortcutLabel.Text = Localization.GetText("Launcher_FieldControllerShortcut");
        ControllerShortcutDescription.Text = Localization.GetText("Launcher_DescriptionControllerShortcut");
        PhotoModeMoveSpeedLabel.Text = Localization.GetText("Launcher_FieldPhotoModeMoveSpeed");
        PhotoModeMouseSensitivityLabel.Text = Localization.GetText("Launcher_FieldMouseSensitivity");
        PhotoModeMaxDistanceLabel.Text = Localization.GetText("Launcher_FieldPhotoModeMaxDistance");
        MaxDistanceDescription.Text = Localization.GetText("Launcher_DescriptionMaxDistance");
        ScreenshotFolderLabel.Text = Localization.GetText("Launcher_FieldScreenshotFolder");
        ScreenshotFolderDescription.Text = Localization.GetText("Launcher_DescriptionScreenshotFolder");
        ChooseGameFolderButton.Content = Localization.GetText("Launcher_ButtonChooseGameFolder");

        // Combo-box item texts (dropdown options, not the number/value ones).
        SetComboItemTexts(DisplayModeCombo, new Dictionary<string, string>
        {
            ["windowed"] = "Launcher_DisplayModeWindowed",
            ["borderless"] = "Launcher_DisplayModeBorderless",
            ["exclusive"] = "Launcher_DisplayModeExclusive",
        });
        SetComboItemTexts(MouseLookModeCombo, new Dictionary<string, string>
        {
            ["direct"] = "Launcher_CameraModeDirect",
            ["stick"] = "Launcher_CameraModeStick",
        });
        SetComboItemTexts(MouseAimModeCombo, new Dictionary<string, string>
        {
            ["both"] = "Launcher_AimModeBoth",
            ["rmb"] = "Launcher_AimModeRmb",
            ["detect"] = "Launcher_AimModeDetect",
            ["off"] = "Launcher_AimModeOff",
        });
        foreach (ComboBox combo in new[] { InvertCameraCombo, InvertAimCombo })
        {
            SetComboItemTexts(combo, new Dictionary<string, string>
            {
                ["game"] = "Launcher_InvertGame",
                ["off"] = "Launcher_InvertOff",
                ["vertical"] = "Launcher_InvertVertical",
                ["horizontal"] = "Launcher_InvertHorizontal",
                ["both"] = "Launcher_InvertBoth",
            });
        }
        SetComboItemTexts(AudioOutputCombo, new Dictionary<string, string>
        {
            ["auto"] = "Launcher_AudioOutputAuto",
            ["stereo"] = "Launcher_AudioOutputStereo",
            ["surround"] = "Launcher_AudioOutputSurround",
        });

        // Patch rows (built by BuildPatchRows): refresh the text in place so the
        // checkbox state and the two-part layout are preserved on locale change.
        RefreshPatchRows();
        RefreshLastSession();

        YourPcTitle.Text = Localization.GetText("Launcher_HwYourPc");
        YourPcCopyButton.Content = Localization.GetText("Launcher_HwCopyDetails");
        RenderHardware();
        RenderPresets();
    }

    // ---- Your PC (HardwareProbe.cs) ----

    private HardwareReport? _hardware;
    private bool _hardwareProbed;

    private static string HardwareText(string id, object[] args) => Localization.GetText(id, null, args);

    /// <summary>Looks at the PC off the UI thread (about 50 ms on Windows; nvidia-smi can take longer on Linux).</summary>
    private async Task ProbeHardwareAsync()
    {
        try
        {
            string executable = Path.Combine(_executableDirectory ?? AppContext.BaseDirectory, UpgradePaths.Game);
            string? gameRoot = _gameDirectory;
            _hardware = await Task.Run(() => HardwareProbe.Probe(executable, gameRoot));
        }
        catch
        {
            _hardware = null; // Probe catches its own failures; the panel then says it could not tell.
        }
        _hardwareProbed = true;
        RenderHardware();
        RecommendFromHardware();
    }

    private void RenderHardware()
    {
        YourPcRows.Children.Clear();
        YourPcWarnings.Children.Clear();
        HardwareReport? report = _hardware;
        YourPcStatus.Text = Localization.GetText(_hardwareProbed ? "Launcher_HwProbeFailed" : "Launcher_HwChecking");
        YourPcStatus.IsVisible = report is null;
        YourPcCopyButton.IsVisible = report is not null;
        YourPcWarnings.IsVisible = report is { WarningKeys.Count: > 0 };
        if (report is null) return;

        // The game's GPU first, then any other.
        GpuInfo? gameGpu = report.GameGpu;
        if (report.Gpus.Count == 0) AddHardwareRow("Launcher_HwGpu", "?");
        foreach (GpuInfo gpu in report.Gpus.OrderBy(gpu => ReferenceEquals(gpu, gameGpu) ? 0 : 1))
            AddHardwareRow(ReferenceEquals(gpu, gameGpu) ? "Launcher_HwGpu" : "Launcher_HwOtherGpu",
                HardwareProbe.DescribeGpu(gpu, HardwareText));
        AddHardwareRow("Launcher_HwCpu", HardwareProbe.DescribeCpu(report.Cpu, HardwareText));
        AddHardwareRow("Launcher_HwMemory", report.MemoryBytes is ulong memory ? HardwareProbe.FormatMemory(memory) : "?");
        AddHardwareRow("Launcher_HwDisplay", HardwareProbe.DescribeDisplay(report.Display, HardwareText));
        AddHardwareRow("Launcher_HwGameDrive", HardwareProbe.DescribeDrive(report.GameDrive, HardwareText));
        if (report.SteamDeck) AddHardwareRow("Launcher_HwDevice", "Steam Deck");

        foreach (string key in report.WarningKeys)
            YourPcWarnings.Children.Add(new TextBlock
            {
                Text = Localization.GetText(key),
                FontSize = 12,
                TextWrapping = TextWrapping.Wrap,
                Foreground = this.TryFindResource("AccentBrush", out object? accent) && accent is IBrush brush ? brush : Brushes.Goldenrod,
            });
    }

    private void AddHardwareRow(string labelKey, string value)
    {
        var label = new TextBlock
        {
            Text = Localization.GetText(labelKey).ToUpper(CultureInfo.CurrentCulture),
            Margin = new Thickness(0, 0, 0, 2),
        };
        label.Classes.Add("field-label");
        var row = new StackPanel();
        row.Children.Add(label);
        row.Children.Add(new TextBlock { Text = value, FontSize = 13, TextWrapping = TextWrapping.Wrap });
        YourPcRows.Children.Add(row);
    }

    private async void YourPcCopyClicked(object? sender, RoutedEventArgs e)
    {
        if (_hardware is null || TopLevel.GetTopLevel(this)?.Clipboard is not { } clipboard) return;
        try
        {
            await clipboard.SetTextAsync(HardwareProbe.ToText(_hardware, HardwareText));
            YourPcCopyButton.Content = Localization.GetText("Launcher_HwCopied");
        }
        catch
        {
            // An async void handler must not throw: a busy clipboard just leaves the label as it was.
        }
    }

    private static void SetComboItemTexts(ComboBox combo, Dictionary<string, string> idsByTag)
    {
        foreach (object item in combo.Items)
        {
            if (item is ComboBoxItem { Tag: string tag } cbi && idsByTag.TryGetValue(tag, out string? key))
                cbi.Content = Localization.GetText(key);
        }
    }

    // ---- Update check and in-place upgrade ----

    private async Task ShowAvailableUpdateAsync()
    {
        string? installed = UpdateChecker.ReadInstalledVersion(AppContext.BaseDirectory);
        if (installed is null) return;
        // RecompLauncher installs and updates the release itself (issue #244):
        // a second updater here would replace files under it and undo the
        // version tracking it keeps, so the update button stays hidden.
        if (Environment.GetEnvironmentVariable("RECOMPLAUNCHER") == "1") return;
        AvailableUpdate? update = await UpdateChecker.CheckAsync(installed);
        // The launcher that ran the last upgrade may still have been closing when this one
        // started, and it can't delete its own exe. By now it is gone.
        if (Directory.Exists(Path.Combine(AppContext.BaseDirectory, UpgradePaths.WorkFolder)))
            await Task.Run(() => ReleaseUpgrader.Recover(AppContext.BaseDirectory));
        if (update is null) return;
        _update = update;
        _installedVersion = installed;
        // Without a zip that can be checked, the button opens the release page as before.
        UpdateButton.Content = update.Package is null
            ? $"Update available: {update.Version}" : $"Update to {update.Version}";
        ToolTip.SetTip(UpdateButton, update.Package is null
            ? "Open the release page" : "Download this release and install it in this folder");
        UpdateButton.IsVisible = true;
    }

    private void OpenUpdatePage()
    {
        if (_update is not null)
            Process.Start(new ProcessStartInfo(_update.PageUrl) { UseShellExecute = true });
    }

    private void UpdateClicked(object? sender, RoutedEventArgs e)
    {
        if (_update is null || _extracting) return;
        if (_update.Package is null)
        {
            OpenUpdatePage();
            return;
        }
        UpdateTitleText.Text = $"Update to {_update.Version}";
        UpdatePhaseText.Text = $"Installed: {_installedVersion}";
        UpdateDetailText.Text =
            $"The launcher downloads the release from GitHub ({DiscExtraction.FormatSize(_update.Package.Size)}), " +
            "checks it, and replaces the program files in this folder.\n\n" +
            "Your saves, settings and extracted game files stay as they are.\n\n" +
            "Close Fable II first if it is running.";
        UpdateProgressPanel.IsVisible = false;
        ShowUpdateButtons("Update now", "Release notes", "Not now");
        SetOverlay(UpdateOverlay, true);
        UpdateStartButton.Focus();
    }

    // null hides a button.
    private void ShowUpdateButtons(string? start, string? page, string? close)
    {
        foreach ((Button button, string? label) in new[]
                 {
                     (UpdateStartButton, start), (UpdatePageButton, page), (UpdateCloseButton, close),
                 })
        {
            button.IsVisible = label is not null;
            button.IsEnabled = true;
            if (label is not null) button.Content = label;
        }
    }

    private void UpdatePageClicked(object? sender, RoutedEventArgs e) => OpenUpdatePage();

    private async void UpdateStartClicked(object? sender, RoutedEventArgs e)
    {
        if (_updated)
        {
            RestartLauncher();
            return;
        }
        if (_updating || _update is null) return;

        _updating = true;
        _updateInstalling = false;
        _updateCancel = new CancellationTokenSource();
        UpdatePhaseText.Text = "Connecting to GitHub…";
        UpdateDetailText.Text = "Nothing in this folder changes until the download has been checked.";
        UpdateProgressBar.IsIndeterminate = true;
        UpdatePercentText.Text = "";
        UpdateBytesText.Text = "";
        UpdateProgressPanel.IsVisible = true;
        ShowUpdateButtons(null, null, "Cancel");
        try
        {
            UpgradeResult result = await new ReleaseUpgrader(AppContext.BaseDirectory).RunAsync(
                _update, UpdateChecker.OpenDownloadAsync, new Progress<UpgradeProgress>(ShowUpdateProgress),
                _updateCancel.Token);
            _updated = true;
            ShowUpdateDone(result);
        }
        catch (OperationCanceledException)
        {
            SetOverlay(UpdateOverlay, false);
            StatusText.Text = "Update cancelled. Nothing was changed.";
        }
        catch (UpgradeException exception)
        {
            ShowUpdateFailed(exception.Message);
        }
        catch (Exception exception)
        {
            // An async void handler must not throw: that would take the launcher down.
            ShowUpdateFailed(exception.Message);
        }
        finally
        {
            _updating = false;
            _updateInstalling = false;
            _updateCancel.Dispose();
            _updateCancel = null;
            if (_closeAfterUpdate) Close();
        }
    }

    private void ShowUpdateProgress(UpgradeProgress progress)
    {
        if (!_updating) return;   // a late report must not overwrite the result
        if (progress.Phase == UpgradePhase.Installing)
        {
            _updateInstalling = true;
            UpdateCloseButton.IsEnabled = false;
        }
        UpdatePhaseText.Text = progress.Phase switch
        {
            UpgradePhase.Downloading => "Downloading…",
            UpgradePhase.Verifying => "Checking the download…",
            UpgradePhase.Extracting => "Unpacking…",
            UpgradePhase.Checking => "Checking the installed files…",
            _ => "Installing…",
        };
        UpdateProgressBar.IsIndeterminate = progress.Total <= 0;
        if (progress.Total <= 0)
        {
            UpdatePercentText.Text = "";
            UpdateBytesText.Text = "";
            return;
        }
        double percent = 100.0 * progress.Done / progress.Total;
        UpdateProgressBar.Value = percent;
        UpdatePercentText.Text = $"{percent:0}%";
        UpdateBytesText.Text =
            $"{DiscExtraction.FormatSize(progress.Done)} / {DiscExtraction.FormatSize(progress.Total)}";
    }

    private void ShowUpdateDone(UpgradeResult result)
    {
        UpdateTitleText.Text = $"Updated to {result.Version}";
        UpdatePhaseText.Text = "Your saves, settings and game files were left as they were.";
        UpdateProgressPanel.IsVisible = false;
        int edited = result.Files.Count(file => file.Modified);
        UpdateDetailText.Text = result.KeptFolder is null
            ? "Restart the launcher to finish."
            : $"You had changed {edited} of the previous version's files. They were replaced; your copies are in\n" +
              $"{result.KeptFolder}\n\nRestart the launcher to finish.";
        ShowUpdateButtons("Restart launcher", null, null);
        UpdateStartButton.Focus();
    }

    private void ShowUpdateFailed(string reason)
    {
        UpdateTitleText.Text = "Update not installed";
        UpdatePhaseText.Text = "";
        UpdateProgressPanel.IsVisible = false;
        UpdateDetailText.Text = reason + "\n\nYou can try again, or download the release from its page and install it by hand.";
        ShowUpdateButtons("Try again", "Open release page", "Close");
    }

    private void UpdateCloseClicked(object? sender, RoutedEventArgs e)
    {
        if (!_updating)
        {
            SetOverlay(UpdateOverlay, false);
            return;
        }
        if (_updateInstalling) return;
        _updateCancel?.Cancel();
        UpdateCloseButton.IsEnabled = false;
        UpdatePhaseText.Text = "Stopping…";
    }

    // The new launcher takes over. This one is the previous version, already renamed aside.
    private void RestartLauncher()
    {
        string launcher = Path.Combine(AppContext.BaseDirectory, UpgradePaths.Launcher);
        try
        {
            Process.Start(new ProcessStartInfo(launcher)
            {
                WorkingDirectory = AppContext.BaseDirectory,
                UseShellExecute = false,
            });
        }
        catch (Exception exception) when (exception is System.ComponentModel.Win32Exception
                                              or InvalidOperationException or IOException)
        {
            MsgBox.Show(this, $"The update is installed, but the launcher could not restart itself ({exception.Message}).\n\n" +
                                  $"Start {UpgradePaths.Launcher} again yourself.",
                "Restart the launcher");
        }
        if (Application.Current?.ApplicationLifetime is
            Avalonia.Controls.ApplicationLifetimes.IClassicDesktopStyleApplicationLifetime lifetime)
            lifetime.Shutdown();
    }

    private void SetDefaults()
    {
        SelectByTag(ResolutionCombo, "1080p");
        SelectByTag(RenderScaleCombo, "2");
        SelectByTag(AnisotropicCombo, "5");
        SelectByTag(AntiAliasingCombo, "none");
        SelectByTag(DisplayModeCombo, "borderless");
        if (FrameLimitCombo.Items.Count == 0)
            foreach (var option in Constants.GraphicsOptions.FrameLimits)
                FrameLimitCombo.Items.Add(new ComboBoxItem { Tag = option.Value, Content = option.Label });
        SelectByTag(FrameLimitCombo, "0");
        if (HostFrameLimitCombo.Items.Count == 0)
            foreach (var option in Constants.GraphicsOptions.HostFrameLimits)
                HostFrameLimitCombo.Items.Add(new ComboBoxItem { Tag = option.Value, Content = option.Label });
        SelectByTag(HostFrameLimitCombo, "0");
        if (RendererCombo.Items.Count == 0)
            foreach (var option in Constants.GraphicsOptions.Renderers)
                RendererCombo.Items.Add(new ComboBoxItem { Tag = option.Value, Content = option.Label });
        SelectByTag(RendererCombo, Constants.GraphicsOptions.DefaultRenderer);
        VsyncCheck.IsChecked = true;
    }

    private void DetectGameDirectory()
    {
        string launcherDirectory = AppContext.BaseDirectory;
        string? configuredPath = LauncherState.LoadGameDirectory();
        if (!string.IsNullOrWhiteSpace(configuredPath) &&
            File.Exists(Path.Combine(configuredPath, "default.xex")) &&
            (File.Exists(Path.Combine(launcherDirectory, UpgradePaths.Game)) ||
             File.Exists(Path.Combine(configuredPath, UpgradePaths.Game))))
        {
            SetGameDirectory(configuredPath);
            return;
        }
        // No saved (or no longer valid) game folder: default the selected location
        // to the folder the launcher is running from, so it is never empty on first
        // launch. The status line then explains what is still missing (e.g. that
        // default.xex has not been extracted yet).
        SetGameDirectory(launcherDirectory);
    }

    private void SetGameDirectory(string directory)
    {
        _gameDirectory = Path.GetFullPath(directory);
        _executableDirectory = File.Exists(Path.Combine(AppContext.BaseDirectory, UpgradePaths.Game))
            ? AppContext.BaseDirectory : _gameDirectory;
        GamePathText.Text = _gameDirectory;
        RefreshLocaleMenu();
        RefreshLastSession();
        LauncherState.SaveGameDirectory(_gameDirectory);
        try
        {
            LoadConfiguration();
            GameCompatibility compatibility = GameCompatibilityInspector.Inspect(_gameDirectory);
            GameLaunchPlanner.Create(_executableDirectory, _gameDirectory, compatibility);
            StatusText.Text = compatibility.Message;
            ConfigStateText.Text = compatibility.Label;
        }
        catch (Exception exception)
        {
            StatusText.Text = exception.Message;
            ConfigStateText.Text = Localization.GetText("Launcher_NotReadyToLaunch");
        }
    }

    private void MergeLocalesOpened(object? sender, RoutedEventArgs e) => RefreshLocaleMenu();

    private void RefreshLocaleMenu()
    {
        bool installed = _gameDirectory != null && BrazilianPortuguesePack.IsInstalled(_gameDirectory);
        MergePortugueseItem.IsEnabled = !installed && _gameDirectory != null &&
            File.Exists(Path.Combine(_gameDirectory, "data", "language", "cultures.txt"));
        RemovePortugueseItem.IsVisible = installed;
    }

    private async void PortuguesePackClicked(object? sender, RoutedEventArgs e)
    {
        if (_extracting || _updating || _updated || _gameDirectory == null) return;
        try
        {
            string message;
            if (sender == RemovePortugueseItem)
            {
                BrazilianPortuguesePack.Remove(_gameDirectory);
                message = "Brazilian Portuguese removed. The original language files have been restored.";
            }
            else
            {
                var compatibility = GameCompatibilityInspector.Inspect(_gameDirectory);
                if (!compatibility.Supported) throw new InvalidOperationException(compatibility.Message);
                IReadOnlyList<IStorageFile> picked = await StorageProvider.OpenFilePickerAsync(
                    new FilePickerOpenOptions
                    {
                        Title = Localization.GetText("Launcher_ChoosePack"),
                        AllowMultiple = false,
                        FileTypeFilter =
                        [
                            new FilePickerFileType("Translation ZIP") { Patterns = ["*.zip"] },
                        ],
                    });
                if (picked.Count == 0) return;
                BrazilianPortuguesePack.Install(_gameDirectory, picked[0].Path.LocalPath);
                message = "Brazilian Portuguese merged. In the game, choose Language → Portuguese (Brazil).";
            }
            MsgBox.Show(this, message, "Merge Locales");
        }
        catch (Exception ex)
        {
            MsgBox.Show(this, ex.Message, "PT-BR language pack");
        }
        finally { RefreshLocaleMenu(); }
    }

    private void LoadConfiguration()
    {
        if (_gameDirectory is null) return;

        _loading = true;
        try
        {
            _values.Clear();
            SetDefaults();
            foreach ((string key, string value) in LauncherConfigFile.ReadLauncherValues(_executableDirectory!))
                _values[key] = value;

            string outputResolution = (GetValue("window_width", ""), GetValue("window_height", "")) switch
            {
                ("1280", "720") => "720p",
                ("1920", "1080") => "1080p",
                ("2560", "1440") => "1440p",
                ("3840", "2160") => "4k",
                _ => Unquote(GetValue("resolution", "1080p"))
            };
            SelectByTag(ResolutionCombo, outputResolution);
            SelectByTag(RenderScaleCombo, GetValue("resolution_scale", "2"));
            SelectByTag(AnisotropicCombo, GetValue("anisotropic_override", "5"));
            SelectByTag(AntiAliasingCombo, Unquote(GetValue("swap_post_effect", "none")));
            SelectByTag(FrameLimitCombo, GetValue("frame_limit", "0"));
            SelectByTag(HostFrameLimitCombo, GetValue("host_frame_limit", "0"));

            // The renderer (gpu_plugin). A value this system does not offer
            // (e.g. a Windows "xenos-vulkan" in a config shared with Linux)
            // falls back to the default instead of leaving the combo empty.
            string renderer = Unquote(GetValue("gpu_plugin", Constants.GraphicsOptions.DefaultRenderer));
            if (!Constants.GraphicsOptions.Renderers.Any(option =>
                    string.Equals(option.Value, renderer, StringComparison.OrdinalIgnoreCase)))
                renderer = Constants.GraphicsOptions.DefaultRenderer;
            SelectByTag(RendererCombo, renderer);

            bool fullscreen = ParseBool(GetValue("fullscreen", "true"), true);
            bool exclusive = ParseBool(GetValue("fullscreen_exclusive", "false"), false);
            SelectByTag(DisplayModeCombo, !fullscreen ? "windowed" : exclusive ? "exclusive" : "borderless");
            VsyncCheck.IsChecked = ParseBool(GetValue("vsync", "true"), true);

        }
        finally { _loading = false; }
        RefreshSummary();
        ConfigStateText.Text = Localization.GetText("Launcher_SettingsLoaded");
    }

    private string GetValue(string key, string fallback) =>
        _values.TryGetValue(key, out string? value) ? value : fallback;

    private static string Unquote(string value) => value.Trim().Trim('"', '\'');

    private static bool ParseBool(string value, bool fallback) =>
        bool.TryParse(Unquote(value), out bool parsed) ? parsed : fallback;

    private static string? SelectedTag(ComboBox combo) =>
        (combo.SelectedItem as ComboBoxItem)?.Tag?.ToString();

    private static void SelectByTag(ComboBox combo, string tag)
    {
        foreach (object item in combo.Items)
        {
            if (item is ComboBoxItem comboItem &&
                string.Equals(comboItem.Tag?.ToString(), tag, StringComparison.OrdinalIgnoreCase))
            {
                combo.SelectedItem = comboItem;
                return;
            }
        }
        // An unknown/missing value must not silently select the first (lowest)
        // resolution or render scale. Keep the explicit default/current choice.
    }

    private Dictionary<string, string> CollectSettings()
    {
        Dictionary<string, string> settings = GraphicsSettings.Create(SelectedTag(ResolutionCombo) ?? "1080p",
            SelectedTag(RenderScaleCombo) ?? "2", SelectedTag(AnisotropicCombo) ?? "5",
            SelectedTag(AntiAliasingCombo) ?? "none", SelectedTag(DisplayModeCombo) ?? "borderless",
            VsyncCheck.IsChecked == true, SelectedTag(FrameLimitCombo) ?? "0",
            SelectedTag(HostFrameLimitCombo) ?? "0");
        // The renderer is the gpu_plugin cvar: the combo's tag, quoted like the
        // other string cvals (toml++ rejects a bare word and the SDK would
        // discard the whole of fable_2.toml over it).
        settings["gpu_plugin"] = "\"" + (SelectedTag(RendererCombo) ?? Constants.GraphicsOptions.DefaultRenderer) + "\"";
        return settings;
    }

    private bool SaveConfiguration()
    {
        if (_gameDirectory is null || _executableDirectory is null || !File.Exists(Path.Combine(_executableDirectory, UpgradePaths.Game)))
        {
            MsgBox.Show(this, $"Choose the folder containing {UpgradePaths.Game} first.",
                "Game not found");
            return false;
        }

        string path = Path.Combine(_executableDirectory, "fable_2.toml");
        Dictionary<string, string> settings = CollectSettings();
        try
        {
            LauncherConfigFile.WriteValues(path, settings, GraphicsSettings.ManagedKeys);
            LauncherConfigFile.WriteValues(Path.Combine(_executableDirectory,
                "launcher-settings.toml"), settings, GraphicsSettings.ManagedKeys);
            _values.Clear();
            foreach ((string key, string value) in settings) _values[key] = value;
        }
        catch (Exception exception)
        {
            MsgBox.Show(this, exception.Message, "Could not save settings");
            return false;
        }

        StatusText.Text = Localization.GetText("Launcher_Saved", null, Path.GetFileName(path));
        ConfigStateText.Text = Localization.GetText("Launcher_SettingsSaved");
        return true;
    }

    private async void LaunchGame(bool benchmark = false)
    {
        // The update overlay covers the window, but Enter could still reach this button.
        if (_extracting || _updating || _updated || _preloading) return;
        if (_gameDirectory is null || _executableDirectory is null) return;

        try
        {
            var plan = GameLaunchPlanner.Create(_executableDirectory, _gameDirectory,
                GameCompatibilityInspector.Inspect(_gameDirectory)) with { Benchmark = benchmark };
            if (!SaveConfiguration()) return;
            if (Fable2ConfigFile.Read(AdvancedConfigPath()).PreloadGameData)
            {
                // [perf] preload_game_data: read the data into the OS file cache
                // first, so the game loads from RAM instead of the disk.
                _preloading = true;
                LaunchButton.IsEnabled = false;
                ExtractButton.IsEnabled = false;
                ConfigStateText.Text = Localization.GetText("Launcher_PreparingGame");
                IReadOnlyList<string> files = GameDataPreloader.Files(plan.GameRoot);
                await Task.Run(() => GameDataPreloader.Read(files, (done, total) =>
                    Dispatcher.UIThread.Post(() => StatusText.Text = Localization.GetText(
                        "Launcher_PreloadingGameData", (done / 1073741824.0).ToString("0.0"),
                        (total / 1073741824.0).ToString("0.0")))));
            }
            var startInfo = new ProcessStartInfo
            {
                FileName = plan.Executable,
                WorkingDirectory = plan.WorkingDirectory,
                UseShellExecute = false
            };
            foreach (string argument in plan.Arguments) startInfo.ArgumentList.Add(argument);
            Process.Start(startInfo);
            StatusText.Text = Localization.GetText("Launcher_GameLaunched");
            ConfigStateText.Text = Localization.GetText("Launcher_GameRunning");
            // The game is a separate process, so the launcher can close itself
            // now that it has started. Only close on a successful launch.
            Close();
        }
        catch (Exception exception)
        {
            MsgBox.Show(this, exception.Message, "Could not launch Fable II");
        }
        finally
        {
            if (_preloading && IsLoaded)
            {
                _preloading = false;
                LaunchButton.IsEnabled = true;
                ExtractButton.IsEnabled = true;
            }
        }
    }

    private void RefreshSummary(bool markDirty = false)
    {
        int scale = int.TryParse(SelectedTag(RenderScaleCombo), NumberStyles.Integer,
            CultureInfo.InvariantCulture, out int parsedScale) ? parsedScale : 1;
        InternalResolutionText.Text = $"Internal: {1280 * scale:N0} × {720 * scale:N0}";

        string output = SelectedTag(ResolutionCombo) switch
        {
            "720p" => "1280 × 720",
            "1080p" => "1920 × 1080",
            "1440p" => "2560 × 1440",
            "4k" => "3840 × 2160",
            _ => "Automatic"
        };
        OutputResolutionText.Text = $"Output: {output}";

        if (!_loading && markDirty)
        {
            ConfigStateText.Text = Localization.GetText("Launcher_UnsavedChanges");
        }
        // Editing a preset-controlled setting turns the picker to Custom.
        if (!_loading) RenderPresets();
    }

    private void SettingChanged(object? sender, RoutedEventArgs e)
    {
        if (!_loading) RefreshSummary(markDirty: true);
    }

    private void SettingChanged(object? sender, SelectionChangedEventArgs e)
    {
        if (!_loading) RefreshSummary(markDirty: true);
    }

    // ---- Recommended settings (RecommendedSettings.cs, presets.json) ----

    private PresetCatalog? _catalog;
    private string? _catalogProblem;
    private Recommendation? _recommendation;
    private bool _presetBusy;

    /// <summary>Where the settings files live: next to fable_2.exe.</summary>
    private string SettingsDirectory => _executableDirectory ?? AppContext.BaseDirectory;

    private void LoadPresetCatalog()
    {
        try
        {
            _catalog = RecommendedSettings.Load(AppContext.BaseDirectory, out _catalogProblem);
        }
        catch (Exception exception)
        {
            _catalog = null;
            _catalogProblem = exception.Message;
        }
    }

    /// <summary>Picks the preset once the hardware probe has answered (or failed: then the GPU is unknown).</summary>
    private void RecommendFromHardware()
    {
        if (_catalog is null) return;
        HardwareReport report = _hardware ?? new HardwareReport("?", OperatingSystem.IsWindows(), [], GpuPreference.NotSet,
            new CpuInfo(null, null, null, null, null, false, false), null, null, DriveKind.Unknown, false);
        try { _recommendation = RecommendedSettings.Recommend(_catalog, report); }
        catch { _recommendation = null; }
        RenderPresets();
    }

    private string PresetName(string id) =>
        _catalog?.Find(id) is Preset preset ? Localization.GetText(preset.NameKey) : id;

    private ComboBox? PresetCombo(string key) => key switch
    {
        "output_resolution" => ResolutionCombo,
        "resolution_scale" => RenderScaleCombo,
        "anisotropic_override" => AnisotropicCombo,
        "swap_post_effect" => AntiAliasingCombo,
        "frame_limit" => FrameLimitCombo,
        _ => null,
    };

    /// <summary>The current value of every preset key: the main page's controls and the saved fable2_config.toml.</summary>
    private Dictionary<string, string> CurrentPresetValues()
    {
        var values = new Dictionary<string, string>(StringComparer.Ordinal);
        foreach (PresetKey key in RecommendedSettings.Keys)
            if (PresetCombo(key.Id) is ComboBox combo && SelectedTag(combo) is string tag)
                values[key.Id] = tag;
        try
        {
            Fable2ConfigValues config = Fable2ConfigFile.Read(AdvancedConfigPath());
            values["disable_msaa"] = config.DisableMsaa ? "true" : "false";
            values["prefer_performance_cores"] = config.PreferPerformanceCores ? "true" : "false";
            values["preload_game_data"] = config.PreloadGameData ? "true" : "false";
        }
        catch
        {
            // Unknown values only make the settings read as Custom.
        }
        return values;
    }

    private void RenderPresets()
    {
        PresetButtons.Children.Clear();
        RecommendedReasons.Children.Clear();
        PresetProblemText.IsVisible = _catalogProblem is not null;
        if (_catalogProblem is not null)
            PresetProblemText.Text = Localization.GetText("Launcher_PresetsFileProblem", null, _catalogProblem);
        Recommendation? recommendation = _recommendation;
        RecommendedText.IsVisible = recommendation is not null;
        RevertPresetButton.IsVisible = recommendation is not null && HasPresetSnapshot();
        if (recommendation is null)
        {
            PresetCurrentText.Text = Localization.GetText(_catalog is null ? "Launcher_PresetsUnavailable" : "Launcher_HwChecking");
            return;
        }

        string? current = RecommendedSettings.Match(recommendation, CurrentPresetValues());
        foreach (Preset preset in recommendation.Visible)
        {
            var button = new Button { Content = Localization.GetText(preset.NameKey), Tag = preset.Id };
            button.Classes.Add("preset");
            if (preset.Id == recommendation.PresetId) button.Classes.Add("recommended");
            if (preset.Id == current) button.Classes.Add("current");
            ToolTip.SetTip(button, Localization.GetText(preset.DescriptionKey));
            button.Click += PresetButtonClicked;
            PresetButtons.Children.Add(button);
        }
        RecommendedText.Text = Localization.GetText("Launcher_RecommendedFor", null, PresetName(recommendation.PresetId));
        foreach (Reason reason in recommendation.Reasons)
            RecommendedReasons.Children.Add(new TextBlock
            {
                Text = "• " + Localization.GetText(reason.Key, null, reason.Args),
                FontSize = 12,
                TextWrapping = TextWrapping.Wrap,
                Foreground = this.TryFindResource("MutedTextBrush", out object? muted) && muted is IBrush brush ? brush : Brushes.Gray,
            });
        PresetCurrentText.Text = current is null
            ? Localization.GetText("Launcher_PresetCurrentCustom")
            : Localization.GetText("Launcher_PresetCurrent", null, PresetName(current));
    }

    private bool HasPresetSnapshot()
    {
        try { return PresetState.HasSnapshot(SettingsDirectory); }
        catch { return false; }
    }

    private string PresetValueText(PresetKey key, string? value)
    {
        if (value is null) return "?";
        if (key.Target == PresetTarget.Config)
            return Localization.GetText(value == "true" ? "Launcher_SettingOn" : "Launcher_SettingOff");
        if (PresetCombo(key.Id) is ComboBox combo)
            foreach (object item in combo.Items)
                if (item is ComboBoxItem { Tag: string tag } comboItem && tag == value)
                    return comboItem.Content?.ToString() ?? value;
        return value;
    }

    private string DescribeChange(SettingChange change) =>
        "• " + Localization.GetText("Launcher_PresetChangeLine", null,
            Localization.GetText(change.Key.LabelKey), PresetValueText(change.Key, change.From),
            PresetValueText(change.Key, change.To), Localization.GetText(change.Key.ImpactKey));

    private async void PresetButtonClicked(object? sender, RoutedEventArgs e)
    {
        if ((sender as Button)?.Tag is string id) await ApplyPresetAsync(id, firstLaunch: false);
    }

    /// <summary>
    /// Shows exactly what <paramref name="id"/> changes and, if the player agrees,
    /// keeps a copy of their own settings (Revert) and saves both settings files.
    /// Never throws: it is awaited from async void handlers.
    /// </summary>
    private async Task ApplyPresetAsync(string id, bool firstLaunch)
    {
        if (_presetBusy || _recommendation is not Recommendation recommendation || _updating || _updated || _extracting) return;
        string directory = SettingsDirectory;
        if (!File.Exists(Path.Combine(directory, UpgradePaths.Game)) || !recommendation.Resolved.TryGetValue(id, out var target))
            return;
        _presetBusy = true;
        try
        {
            Dictionary<string, string> current = CurrentPresetValues();
            IReadOnlyList<SettingChange> changes = RecommendedSettings.Diff(current, target);
            string name = PresetName(id);
            if (changes.Count == 0)
            {
                StatusText.Text = Localization.GetText("Launcher_PresetAlreadyUsed", null, name);
                return;
            }

            var message = new System.Text.StringBuilder();
            if (firstLaunch)
            {
                message.AppendLine(Localization.GetText("Launcher_PresetFirstLaunchIntro", null, name));
                foreach (Reason reason in recommendation.Reasons)
                    message.AppendLine("• " + Localization.GetText(reason.Key, null, reason.Args));
                message.AppendLine();
            }
            message.AppendLine(Localization.GetText("Launcher_PresetConfirmIntro", null, name));
            foreach (SettingChange change in changes) message.AppendLine(DescribeChange(change));
            message.AppendLine();
            message.Append(Localization.GetText("Launcher_PresetConfirmRevert"));
            bool apply = await MsgBox.ConfirmAsync(this, message.ToString(), Localization.GetText("Launcher_RecommendedSettings"),
                Localization.GetText(firstLaunch ? "Launcher_PresetUseRecommended" : "Launcher_PresetApply"),
                Localization.GetText(firstLaunch ? "Launcher_PresetKeepMine" : "Launcher_Cancel"));
            if (!apply) return;

            // The player's own settings, kept for Revert: taken when they are not a
            // preset already, so trying Low and then High still reverts to their own.
            if (RecommendedSettings.Match(recommendation, current) is null || !PresetState.HasSnapshot(directory))
                PresetState.TakeSnapshot(directory);

            if (changes.Any(change => change.Key.Target == PresetTarget.Config))
            {
                Fable2ConfigValues config = Fable2ConfigFile.Read(AdvancedConfigPath());
                foreach (SettingChange change in changes.Where(change => change.Key.Target == PresetTarget.Config))
                {
                    bool on = change.To == "true";
                    switch (change.Key.Id)
                    {
                        case "disable_msaa": config.DisableMsaa = on; break;
                        case "prefer_performance_cores": config.PreferPerformanceCores = on; break;
                        case "preload_game_data": config.PreloadGameData = on; break;
                    }
                }
                Fable2ConfigFile.Write(AdvancedConfigPath(), config);
            }
            _loading = true;
            try
            {
                foreach (SettingChange change in changes)
                    if (PresetCombo(change.Key.Id) is ComboBox combo) SelectByTag(combo, change.To);
            }
            finally { _loading = false; }
            if (SaveConfiguration())
                StatusText.Text = Localization.GetText("Launcher_PresetApplied", null, name);
        }
        catch (Exception exception)
        {
            MsgBox.Show(this, exception.Message, Localization.GetText("Launcher_RecommendedSettings"));
        }
        finally
        {
            _presetBusy = false;
            RefreshSummary();
        }
    }

    private async void RevertPresetClicked(object? sender, RoutedEventArgs e)
    {
        if (_presetBusy || !HasPresetSnapshot()) return;
        _presetBusy = true;
        try
        {
            if (!await MsgBox.ConfirmAsync(this, Localization.GetText("Launcher_RevertPresetConfirm"),
                    Localization.GetText("Launcher_RecommendedSettings"), Localization.GetText("Launcher_RevertPresetYes"),
                    Localization.GetText("Launcher_Cancel")))
                return;
            PresetState.Revert(SettingsDirectory);
            LoadConfiguration();
            StatusText.Text = Localization.GetText("Launcher_PresetReverted");
        }
        catch (Exception exception)
        {
            MsgBox.Show(this, exception.Message, Localization.GetText("Launcher_RecommendedSettings"));
        }
        finally
        {
            _presetBusy = false;
            RenderPresets();
        }
    }

    /// <summary>
    /// Once per install: offers the recommended preset, listing what it would
    /// change. Never a silent overwrite; closing the question keeps the settings.
    /// </summary>
    private async Task AskFirstLaunchAsync()
    {
        if (_recommendation is null || _updating || _updated || _extracting || UpdateOverlay.IsVisible) return;
        string directory = SettingsDirectory;
        if (!File.Exists(Path.Combine(directory, UpgradePaths.Game))) return;
        try
        {
            if (PresetState.Read(directory).Prompted) return;
            // Before asking, so a closed dialog or a crash counts as answered.
            PresetState.MarkPrompted(directory);
        }
        catch
        {
            return; // A folder the launcher cannot write: never ask on every start.
        }
        if (RecommendedSettings.Match(_recommendation, CurrentPresetValues()) == _recommendation.PresetId) return;
        await ApplyPresetAsync(_recommendation.PresetId, firstLaunch: true);
    }

    private async void BrowseClicked(object? sender, RoutedEventArgs e)
    {
        IReadOnlyList<IStorageFolder> picked = await StorageProvider.OpenFolderPickerAsync(
            new FolderPickerOpenOptions
            {
                Title = "Choose original gamefiles (default.xex and data)",
                AllowMultiple = false,
            });
        if (picked.Count == 0) return;
        string folder = picked[0].Path.LocalPath;
        if (!File.Exists(Path.Combine(folder, "default.xex")))
        {
            MsgBox.Show(this, "This folder does not contain default.xex.", "Game not found");
            return;
        }
        SetGameDirectory(folder);
    }

    private bool _extracting;
    private bool _preloading;
    private volatile bool _stopRequested;
    // Non-null while the "unrecognized XEX" prompt is on screen; the worker
    // awaits its Task so the user can choose to extract anyways or stop.
    private TaskCompletionSource<bool>? _hashDecision;
    private readonly Dictionary<string, CheckBox> _rootChecks = new(StringComparer.OrdinalIgnoreCase);
    private long _lastUiPush;
    private double _lastPushedPercent = -1;
    private static readonly IBrush DoneBrush = new SolidColorBrush(Color.FromRgb(0x7F, 0xE0, 0xA6));
    private static readonly IBrush ItemBrush = new SolidColorBrush(Color.FromRgb(0xD0, 0xD8, 0xD2));

    // The overlays cover the window; the menu bar goes with them (the WPF
    // XAML did this with DataTriggers on the overlay visibilities).
    private void SetOverlay(Border overlay, bool visible)
    {
        overlay.IsVisible = visible;
        MenuBar.IsEnabled = !ExtractionOverlay.IsVisible && !UpdateOverlay.IsVisible;
    }

    private async void ExtractClicked(object? sender, RoutedEventArgs e)
    {
        if (_extracting || _updating || _updated) return;
        if (BrazilianPortuguesePack.IsInstalled(AppContext.BaseDirectory))
        {
            MsgBox.Show(this, "Remove the PT-BR pack before re-extracting into this folder.",
                "PT-BR language pack");
            return;
        }

        IReadOnlyList<IStorageFile> isoPick = await StorageProvider.OpenFilePickerAsync(
            new FilePickerOpenOptions
            {
                Title = "Choose an ISO",
                AllowMultiple = false,
                FileTypeFilter =
                [
                    new FilePickerFileType("ISO") { Patterns = ["*.iso"] },
                ],
            });
        if (isoPick.Count == 0) return;
        string isoPath = isoPick[0].Path.LocalPath;

        // No destination prompt: extract straight into the folder the launcher is
        // running from, so the game data lands beside the game executable and
        // becomes launchable in place.
        string outDir = AppContext.BaseDirectory;

        _extracting = true;
        _stopRequested = false;
        ExtractButton.IsEnabled = false;
        LaunchButton.IsEnabled = false;
        StopButton.IsEnabled = true;

        // Show the overlay immediately (indeterminate) so there is no perceptible
        // delay; the folder checklist and byte total fill in once the disc layout
        // has been read on the worker thread.
        SetOverlay(ExtractionOverlay, true);
        ExtractionProgressBar.IsIndeterminate = true;
        ExtractionPercentText.Text = "…";
        ExtractionBytesText.Text = "Scanning…";
        ExtractionPhaseText.Text = "Scanning disc…";
        ExtractionFileText.Text = "Scanning for the GDFX header…";
        ExtractionFolderList.Children.Clear();
        _rootChecks.Clear();
        HashPrompt.IsVisible = false;

        Task.Run(async () =>
        {
            string? error = null;
            int files = 0;
            long bytes = 0;
            bool cancelled = false;
            try
            {
                using DiscExtraction disc = DiscExtraction.Open(isoPath, _ => { });
                List<RootItem> plan = disc.Plan.ToList();

                var progress = new ExtractionProgress(plan, () => _stopRequested);
                progress.Changed += p => Dispatcher.UIThread.Post(() => PushExtractionUi(p));
                progress.RootCompleted += name =>
                    Dispatcher.UIThread.Post(() => MarkRootDone(name));

                // If Stop was pressed while the layout was being read, bail now.
                if (_stopRequested)
                    throw new ExtractionCancelledException();

                // The overlay is already on screen (indeterminate); now that the
                // layout is known, build the checklist and switch to the byte-
                // accurate determinate bar.
                Dispatcher.UIThread.Invoke(() =>
                {
                    BuildFolderChecklist(plan);
                    ResetExtractionUi(progress);
                });

                // Extract the XEX under a temporary name so that a failed hash
                // check (or a user declining to extract) never clobbers an
                // existing default.xex already in the launcher folder.
                const string xexNewName = "default_new.xex";
                string xexNew = Path.Combine(outDir, xexNewName);
                string hash = disc.ExtractXex(outDir, _ => { }, progress, xexNewName);
                progress.SetPhase("Checking default.xex SHA-256…");
                (bool ok, string message) = GameCompatibilityInspector.CheckHash(hash);
                if (!ok)
                {
                    // The XEX is not a supported version. Instead of bailing out
                    // with a message box, show the reason on the overlay and let
                    // the user choose to extract the disc anyways (keeping the
                    // XEX) or stop.
                    var decision = new TaskCompletionSource<bool>(
                        TaskCreationOptions.RunContinuationsAsynchronously);
                    _hashDecision = decision;
                    Dispatcher.UIThread.Invoke(() => ShowHashPrompt(message));
                    bool extractAnyways = await decision.Task;
                    if (ReferenceEquals(_hashDecision, decision))
                        _hashDecision = null;
                    if (!extractAnyways)
                    {
                        // Declined: remove the temporary XEX, leaving any existing
                        // default.xex in the launcher folder untouched.
                        try { File.Delete(xexNew); }
                        catch { /* best effort */ }
                        throw new ExtractionCancelledException();
                    }
                }

                // Promote the temporary XEX to default.xex (overwriting any
                // existing one) now that the extraction will continue.
                try
                {
                    File.Move(xexNew, Path.Combine(outDir, "default.xex"), overwrite: true);
                }
                catch (Exception moveEx)
                {
                    throw new InvalidDataException(
                        "Could not place default.xex: " + moveEx.Message);
                }

                (files, bytes) = disc.ExtractRemaining(outDir, _ => { }, progress);
                progress.SetPhase("Finalizing…");
            }
            catch (ExtractionCancelledException)
            {
                cancelled = true;
            }
            catch (Exception exception)
            {
                error = exception.Message;
            }

            Dispatcher.UIThread.Invoke(() =>
            {
                _extracting = false;
                _stopRequested = false;
                ExtractButton.IsEnabled = true;
                LaunchButton.IsEnabled = true;
                if (cancelled)
                {
                    SetOverlay(ExtractionOverlay, false);
                    ExtractionStatusText.IsVisible = true;
                    ExtractionStatusText.Text = "Extraction stopped.";
                    return;
                }
                if (error is not null)
                {
                    SetOverlay(ExtractionOverlay, false);
                    ExtractionStatusText.IsVisible = true;
                    ExtractionStatusText.Text = "Extraction failed.";
                    MsgBox.Show(this, error, "Could not extract ISO");
                    return;
                }
                ExtractionProgressBar.Value = 100;
                ExtractionPercentText.Text = "100%";
                ExtractionPhaseText.Text = "Done";
                ExtractionStatusText.IsVisible = true;
                ExtractionStatusText.Text =
                    $"Extracted {files:N0} files ({DiscExtraction.FormatSize(bytes)}) from {Path.GetFileName(isoPath)}.";
                // SetGameDirectory reports readiness (including whether the game
                // executable is staged) in the status line and configuration badge.
                SetGameDirectory(outDir);
                HideOverlayAfter(900);
            });
        });
    }

    private void StopClicked(object? sender, RoutedEventArgs e)
    {
        if (!_extracting) return;
        if (_hashDecision is not null)
        {
            DeclineHashDecision();
            return;
        }
        _stopRequested = true;
        StopButton.IsEnabled = false;
        ExtractionPhaseText.Text = "Stopping…";
    }

    // The large "Cancel" button on the "unrecognized XEX" prompt: declines the
    // extraction (same as the top Stop button while the prompt is showing).
    private void CancelClicked(object? sender, RoutedEventArgs e)
    {
        DeclineHashDecision();
    }

    // Decline the "unrecognized XEX" prompt: the worker deletes the XEX and
    // reports the extraction as stopped.
    private void DeclineHashDecision()
    {
        if (_hashDecision is null) return;
        _hashDecision.TrySetResult(false);
        StopButton.IsEnabled = false;
        HashPrompt.IsVisible = false;
        ExtractionPhaseText.Text = "Stopping…";
    }

    private void ExtractAnywaysClicked(object? sender, RoutedEventArgs e)
    {
        if (_hashDecision is null) return;
        _hashDecision.TrySetResult(true);
        HashPrompt.IsVisible = false;
        ExtractionPhaseText.Text = "Extracting…";
    }

    // Show the "unrecognized XEX" prompt on the overlay (called on the UI
    // thread via Dispatcher from the worker).
    private void ShowHashPrompt(string message)
    {
        HashPromptText.Text = message;
        ExtractionPhaseText.Text = "Unrecognized default.xex";
        StopButton.IsEnabled = true;   // the user can still abort
        HashPrompt.IsVisible = true;
    }

    private void BuildFolderChecklist(List<RootItem> plan)
    {
        ExtractionFolderList.Children.Clear();
        _rootChecks.Clear();
        foreach (RootItem item in plan)
        {
            var box = new CheckBox
            {
                Content = item.Name,
                IsChecked = false,
                IsHitTestVisible = false,   // display-only progress checkbox
                FontSize = 14,
                FontWeight = item.IsDirectory ? FontWeight.SemiBold : FontWeight.Normal,
                Foreground = ItemBrush,
                Margin = new Thickness(0, 3, 0, 3),
                VerticalContentAlignment = VerticalAlignment.Center
            };
            ExtractionFolderList.Children.Add(box);
            _rootChecks[item.Name] = box;
        }
    }

    private void ResetExtractionUi(ExtractionProgress progress)
    {
        _lastPushedPercent = -1;
        ExtractionProgressBar.IsIndeterminate = false;
        ExtractionProgressBar.Value = 0;
        ExtractionPercentText.Text = "0%";
        ExtractionBytesText.Text =
            $"{DiscExtraction.FormatSize(0)} / {DiscExtraction.FormatSize(progress.TotalBytes)}";
        ExtractionPhaseText.Text = "Reading disc…";
        ExtractionFileText.Text = "Reading disc…";
    }

    private void PushExtractionUi(ExtractionProgress progress)
    {
        long now = Environment.TickCount64;
        double pct = progress.Percent;
        bool force = pct >= 100.0 || now - _lastUiPush >= 80 || pct - _lastPushedPercent >= 0.25;
        if (!force) return;
        _lastUiPush = now;
        _lastPushedPercent = pct;

        ExtractionProgressBar.Value = pct;
        ExtractionPercentText.Text = $"{pct:0}%";
        ExtractionBytesText.Text =
            $"{DiscExtraction.FormatSize(progress.CompletedBytes + progress.CurrentFileWritten)}"
            + $" / {DiscExtraction.FormatSize(progress.TotalBytes)}";
        ExtractionPhaseText.Text = progress.Phase;
        ExtractionFileText.Text = progress.CurrentFile ?? "…";
    }

    private void MarkRootDone(string name)
    {
        if (!_rootChecks.TryGetValue(name, out CheckBox? box)) return;
        box.IsChecked = true;
        box.Foreground = DoneBrush;
    }

    private void HideOverlayAfter(int delayMs)
    {
        var timer = new DispatcherTimer { Interval = TimeSpan.FromMilliseconds(delayMs) };
        timer.Tick += (_, _) =>
        {
            timer.Stop();
            if (!_extracting)   // a new extraction may have started in the meantime
                SetOverlay(ExtractionOverlay, false);
        };
        timer.Start();
    }

    private void SaveClicked(object? sender, RoutedEventArgs e) => SaveConfiguration();
    private void LaunchClicked(object? sender, RoutedEventArgs e) => LaunchGame();

    private void BenchmarkClicked(object? sender, RoutedEventArgs e) => LaunchGame(benchmark: true);

    // ---- Performance history (PerfWindow, PerfHistory.cs) ----

    // The card on the main page: the newest session the game recorded.
    private void RefreshLastSession()
    {
        PerfSessionInfo? last = _executableDirectory is null
            ? null
            : PerfHistory.Newest(PerfHistory.SessionsFolder(_executableDirectory));
        LastSessionPanel.IsVisible = last is not null;
        if (last is null) return;
        LastSessionWhen.Text = last.Start?.ToString("f", CultureInfo.CurrentCulture) ?? last.Name;
        if (last.Summary is PerfSummary summary)
        {
            PerfStats stats = summary.Gameplay.Frames > 0 ? summary.Gameplay : summary.All;
            LastSessionNumbers.Text = PerfHistory.Text("Launcher_PerfLastSessionNumbers",
                PerfHistory.Number(stats.AvgFps), PerfHistory.Number(stats.Low1Fps), PerfHistory.Number(stats.StuttersPerMin));
            LastSessionLimit.Text = PerfHistory.Text("Launcher_PerfLimitedByLine", PerfHistory.LimitedByText(summary.LimitedBy));
            LastSessionLimit.IsVisible = true;
        }
        else
        {
            LastSessionNumbers.Text = PerfHistory.Text(last.Error is null
                ? "Launcher_PerfLastSessionUnfinished" : "Launcher_PerfUnreadableShort");
            LastSessionLimit.IsVisible = false;
        }
    }

    private async void PerformanceClicked(object? sender, RoutedEventArgs e)
    {
        if (_executableDirectory is null) return;
        await new PerfWindow(_executableDirectory, null).ShowDialog(this);
        // Sessions may have been deleted.
        RefreshLastSession();
    }

    // ---- Advanced Options page ----

    private string AdvancedConfigPath() =>
        Path.Combine(_executableDirectory ?? AppContext.BaseDirectory, "fable2_config.toml");

    private void SetPage(bool advanced)
    {
        MainContent.IsVisible = !advanced;
        AdvancedContent.IsVisible = advanced;
        MainFooter.IsVisible = !advanced;
        AdvancedFooter.IsVisible = advanced;
        AdvancedOptionsButton.IsVisible = !advanced;
    }

    private void AdvancedOptionsClicked(object? sender, RoutedEventArgs e)
    {
        LoadAdvanced();
        SetPage(true);
    }

    private void BackClicked(object? sender, RoutedEventArgs e) => SetPage(false);


    private void LoadAdvanced()
    {
        _advanced = Fable2ConfigFile.Read(AdvancedConfigPath());
        _loading = true;
        try
        {
            MouseLookCheck.IsChecked = _advanced.MouseLook;
            SelectByTag(MouseLookModeCombo, Fable2ConfigFile.NormalizeMouseLookMode(_advanced.MouseLookMode));
            MouseSensitivitySlider.Value = _advanced.MouseLookScale;
            MouseSensitivityBox.Text = _advanced.MouseLookScale.ToString(CultureInfo.InvariantCulture);
            SelectByTag(MouseAimModeCombo, Fable2ConfigFile.NormalizeMouseAimMode(_advanced.MouseAimMode));
            MouseAimSensBox.Text = Fable2ConfigFile.FormatDouble(_advanced.MouseAimSens);
            SelectByTag(InvertCameraCombo, Fable2ConfigFile.NormalizeInvertMode(_advanced.InvertCamera));
            SelectByTag(InvertAimCombo, Fable2ConfigFile.NormalizeInvertMode(_advanced.InvertAim));
            HotFuncYieldSlider.Value = Math.Clamp(_advanced.HotFuncYieldEvery, 0, 16);
            HotFuncYieldBox.Text = _advanced.HotFuncYieldEvery.ToString(CultureInfo.InvariantCulture);
            PreloadGameDataCheck.IsChecked = _advanced.PreloadGameData;
            PerformanceCoresCheck.IsChecked = _advanced.PreferPerformanceCores;
            SelectByTag(AudioOutputCombo, Fable2ConfigFile.NormalizeOutputChannels(_advanced.OutputChannels));
            ShowMinimapCheck.IsChecked = _advanced.ShowMinimap;
            MinimapArrowCheck.IsChecked = _advanced.MinimapArrow;
            MinimapTrailCheck.IsChecked = _advanced.MinimapTrail;
            MinimapMerchantsCheck.IsChecked = _advanced.MinimapMerchants;
            MinimapVillagersCheck.IsChecked = _advanced.MinimapVillagers;
            MinimapEnemiesCheck.IsChecked = _advanced.MinimapEnemies;
            UpdateMinimapElements();  // no change event when the box was already unticked
            LoadPhotoMode();
            LoadDeviceAssignment();
            _binds1 ??= new KeybindEditor(KeybindList);
            _binds2 ??= new KeybindEditor(KeybindList2);
            BuildKeybindRows(_binds1, Fable2ConfigFile.ParseKeybinds(_advanced.KeyboardGamepadMap));
            BuildKeybindRows(_binds2, Fable2ConfigFile.ParseKeybinds(_advanced.KeyboardGamepadMap2));
            _pubgameKeys ??= new KeybindEditor(PubgameKeybindList);
            BuildKeybindRows(_pubgameKeys, Fable2ConfigFile.ParseKeybinds(_advanced.PubgameKeyMap));
            PubgameMouseCursorCheck.IsChecked = _advanced.PubgameMouseCursor;
            PubgameMouseCursorChanged(PubgameMouseCursorCheck, new RoutedEventArgs());
            BuildPatchRows();
        }
        finally { _loading = false; }
        // Last, so it sees both keybind lists: the hint names the key player 2 joins with
        // and the warning lists any key the two maps share.
        UpdateCoopUi();
        AdvancedStatusText.Text = "Editing fable2_config.toml (unsaved)";
    }

    private void LoadDeviceAssignment()
    {
        if (EnableCoopCheck != null) EnableCoopCheck.IsChecked = _advanced.EnableCoop;
        if (CoopJoinInGameCheck != null) CoopJoinInGameCheck.IsChecked = _advanced.CoopJoinInGameOnly;
        if (DeviceAssignmentGrid != null) DeviceAssignmentGrid.IsEnabled = _advanced.EnableCoop;
        ParseDeviceAssignment(_advanced.DeviceAssignment);
        RefreshGamepadConnectionLabels();
        UpdateDeviceComboBoxes();

        // Controllers get plugged in while the page is open, so follow the
        // add/remove events instead of only relabelling when a dropdown opens.
        // They arrive on a thread-pool thread, hence the dispatch. Hooked once:
        // the static events outlive a page load, and the handler tolerates
        // being called when the Advanced page isn't showing. On Linux there is
        // no event source yet (TrySubscribe reports false), so this is the
        // Windows path only.
        if (!_gamepadEventsHooked)
        {
            _gamepadEventsHooked = ConnectedGamepads.TrySubscribe(() =>
                Dispatcher.UIThread.Post(RefreshGamepadConnectionLabels));
        }
    }

    // Marks each "Gamepad N" item as connected/not connected (ConnectedGamepads.cs).
    // A null count means the platform could not be reached at all, so the
    // items keep the plain "Gamepad N" label rather than claiming "not connected"
    // about pads nothing was able to look for.
    // The WPF launcher relabels the device dropdowns when they open, so the
    // connected/not-connected state is current (Windows: the only place the
    // count is known; elsewhere the labels are already plain).
    private void GamepadComboDropDownOpened(object? sender, EventArgs e) => RefreshGamepadConnectionLabels();

    // Picking a known controller shortcut fills the free-text box; the box
    // remains the value that is saved.
    private void PhotoModeGamepadComboChanged(object? sender, SelectionChangedEventArgs e)
    {
        if (PhotoModeGamepadCombo.SelectedItem is string value)
            PhotoModeGamepadText.Text = value;
    }

    private void RefreshGamepadConnectionLabels()
    {
        int? connectedCount = ConnectedGamepads.GetConnectedCount();
        LabelGamepadItems(Player1DeviceCombo, connectedCount);
        LabelGamepadItems(Player2DeviceCombo, connectedCount);
        UpdateCoopUi();
    }

    private static void LabelGamepadItems(ComboBox? combo, int? connectedCount)
    {
        if (combo == null) return;
        if (combo.Items.Count > 0 && combo.Items[0] is ComboBoxItem keyboardItem)
            keyboardItem.Content = Localization.GetText("Launcher_DeviceKeyboardMouse");
        for (int i = 1; i <= 4 && i < combo.Items.Count; i++)
        {
            if (combo.Items[i] is not ComboBoxItem item) continue;
            string key = connectedCount == null
                ? "Launcher_DeviceGamepad"
                : i <= connectedCount ? "Launcher_DeviceGamepadConnected"
                                      : "Launcher_DeviceGamepadNotConnected";
            item.Content = Localization.GetText(key, null, i.ToString());
        }
    }

    private void EnableCoopChanged(object? sender, RoutedEventArgs e)
    {
        if (DeviceAssignmentGrid != null)
            DeviceAssignmentGrid.IsEnabled = EnableCoopCheck?.IsChecked == true;
        UpdateCoopUi();
    }

    private void ParseDeviceAssignment(string assignment)
    {
        _player1Device = "keyboard";
        _player2Device = "gamepad1";

        if (string.IsNullOrWhiteSpace(assignment)) return;

        foreach (string part in assignment.Split(','))
        {
            string trimmed = part.Trim();
            int colon = trimmed.IndexOf(':');
            if (colon < 0) continue;

            string player = trimmed[..colon].Trim().ToLowerInvariant();
            string? device = NormalizeDevice(trimmed[(colon + 1)..]);
            if (device == null) continue;

            if (player == "p1") _player1Device = device;
            else if (player == "p2") _player2Device = device;
        }
    }

    // "keyboard" or "gamepad1".."gamepad4", or null for anything the game would not
    // understand either (src/input/device_routing.h), so a hand-edited typo keeps the
    // default instead of becoming a silently different device.
    private static string? NormalizeDevice(string token)
    {
        string device = token.Trim().ToLowerInvariant();
        if (device == "keyboard") return device;
        for (int n = 1; n <= 4; n++)
            if (device == $"gamepad{n}") return device;
        return null;
    }

    private void UpdateDeviceComboBoxes()
    {
        if (Player1DeviceCombo != null)
            Player1DeviceCombo.SelectedIndex = GetDeviceComboIndex(_player1Device);
        if (Player2DeviceCombo != null)
            Player2DeviceCombo.SelectedIndex = GetDeviceComboIndex(_player2Device);

        UpdateCoopUi();
    }

    private static int GetDeviceComboIndex(string device) => device switch
    {
        "gamepad1" => 1,
        "gamepad2" => 2,
        "gamepad3" => 3,
        "gamepad4" => 4,
        _ => 0,
    };

    private static string GetDeviceFromIndex(int index) => index switch
    {
        1 => "gamepad1",
        2 => "gamepad2",
        3 => "gamepad3",
        4 => "gamepad4",
        _ => "keyboard",
    };

    // What the dropdown shows for a device, so no internal token ("gamepad1") ever
    // reaches the UI.
    private static string DeviceLabel(string device) => device switch
    {
        "gamepad1" or "gamepad2" or "gamepad3" or "gamepad4" =>
            Localization.GetText("Launcher_DeviceGamepad", null, device[^1..]),
        _ => Localization.GetText("Launcher_DeviceKeyboardMouse"),
    };

    private void Player1DeviceChanged(object? sender, SelectionChangedEventArgs e)
    {
        if (_loading || Player1DeviceCombo == null) return;
        string picked = GetDeviceFromIndex(Player1DeviceCombo.SelectedIndex);
        // Two players cannot share one gamepad -- both would steer the same hero. Hand
        // player 1's old device to player 2 instead of refusing the click, which is what
        // the player meant by picking the pad player 2 was holding. Both on "keyboard" is
        // NOT a clash: they get separate maps (keyboard_gamepad_map / ..._p2).
        if (picked != "keyboard" && picked == _player2Device) _player2Device = _player1Device;
        _player1Device = picked;
        UpdateDeviceComboBoxes();
    }

    private void Player2DeviceChanged(object? sender, SelectionChangedEventArgs e)
    {
        if (_loading || Player2DeviceCombo == null) return;
        string picked = GetDeviceFromIndex(Player2DeviceCombo.SelectedIndex);
        if (picked != "keyboard" && picked == _player1Device) _player1Device = _player2Device;
        _player2Device = picked;
        UpdateDeviceComboBoxes();
    }

    // The player 1 keybind section's title and subtitle depend on the current assignment,
    // so both a locale change (RefreshLocalizedText) and every co-op UI update come here.
    private void UpdateKeybindsSectionText()
    {
        bool coop = EnableCoopCheck?.IsChecked == true;
        bool p1Keyboard = _player1Device == "keyboard";
        bool p2Keyboard = coop && _player2Device == "keyboard";

        // Only say "Player 1" when there is a player 2 panel under it to tell apart.
        if (KeybindsTitle != null)
            KeybindsTitle.Text = coop && p1Keyboard && p2Keyboard
                ? Localization.GetText("Launcher_KeybindsPlayer1KeyboardMouse")
                : Localization.GetText("Launcher_KeybindsKeyboardMouse");

        if (KeybindsSubtitle != null)
        {
            // Who, if anyone, these bindings drive. With player 1 on a pad they are
            // either player 2's keys (player 2 is the only keyboard player, so they
            // use this map) or nobody's: in co-op each player gets exactly one
            // device, so the keyboard pad isn't merged into player 1 any more.
            string? subtitle = null;
            if (coop && !p1Keyboard && p2Keyboard)
                subtitle = Localization.GetText("Launcher_DescriptionPlayer2UsesTheseBindings");
            else if (coop && !p1Keyboard)
                subtitle = Localization.GetText(
                    "Launcher_DescriptionPlayer1BindingsUnused", null, DeviceLabel(_player1Device));

            KeybindsSubtitle.Text = subtitle ?? "";
            KeybindsSubtitle.IsVisible = subtitle != null;
        }
    }

    // Everything in the co-op/keybind panels that depends on the current assignment:
    // which keyboard panel is relevant, whether player 1's map is even in use, what
    // player 2 has to press to join, and any key the two maps both claim.
    private void UpdateCoopUi()
    {
        bool coop = EnableCoopCheck?.IsChecked == true;
        bool p1Keyboard = _player1Device == "keyboard";
        bool p2Keyboard = coop && _player2Device == "keyboard";

        UpdateKeybindsSectionText();

        // Player 2 only has a map of their own when the two players share the one
        // keyboard. A player 2 who is the only keyboard player drives the ordinary
        // keyboard & mouse map above (src/input/keyboard_gamepad.h), so a second
        // editor there would be a list of keys nothing reads.
        if (Player2KeybindPanel != null)
            Player2KeybindPanel.IsVisible = coop && p1Keyboard && p2Keyboard;

        if (CoopHintText != null)
            CoopHintText.Text = CoopHint(coop, p1Keyboard, p2Keyboard);

        UpdateKeybindConflicts();
    }

    private string CoopHint(bool coop, bool p1Keyboard, bool p2Keyboard)
    {
        if (!coop) return Localization.GetText("Launcher_HintCoopOff");

        // "Start" is a controller button name, so it stays an English literal.
        // Player 2 presses it on their own map only when the keyboard is shared;
        // as the only keyboard player they use player 1's map.
        string joinKey = p2Keyboard
            ? StartKeyFor(p1Keyboard ? _binds2 : _binds1)
              ?? Localization.GetText("Launcher_HintCoopJoinKeyUnbound")
            : "Start";
        string hint = Localization.GetText("Launcher_HintCoopDevices", null,
            DeviceLabel(_player1Device), DeviceLabel(_player2Device), joinKey);
        if (p1Keyboard && p2Keyboard)
            hint += " " + Localization.GetText("Launcher_HintCoopSharedKeyboard");
        return hint;
    }

    // The host key player 2's map binds to Start, which is how they join the game.
    private static string? StartKeyFor(KeybindEditor? editor)
    {
        if (editor == null) return null;
        for (int i = 0; i < editor.KeyFields.Count; i++)
        {
            string button = (editor.ButtonCombos[i].SelectedItem as ComboBoxItem)?.Tag?.ToString() ?? "";
            if (!string.Equals(button, "Pause", StringComparison.OrdinalIgnoreCase)) continue;
            string key = ((KeyCaptureField)editor.KeyFields[i].Tag!).Value;
            if (!string.IsNullOrWhiteSpace(key)) return key;
        }
        return null;
    }

    // Two players sharing one keyboard need two maps with no key in common: both maps are
    // polled with GetAsyncKeyState, so a shared key moves both heroes at once. Only a
    // warning -- the game will happily run it, and a player may want it on purpose.
    private void UpdateKeybindConflicts()
    {
        if (KeybindConflictText == null) return;
        bool relevant = EnableCoopCheck?.IsChecked == true &&
                        _player1Device == "keyboard" && _player2Device == "keyboard";
        if (!relevant || _binds1 == null || _binds2 == null)
        {
            KeybindConflictText.IsVisible = false;
            return;
        }

        var p1Keys = new HashSet<string>(KeysOf(_binds1), StringComparer.OrdinalIgnoreCase);
        var shared = KeysOf(_binds2).Where(p1Keys.Contains)
                                    .Distinct(StringComparer.OrdinalIgnoreCase)
                                    .ToList();
        if (shared.Count == 0)
        {
            KeybindConflictText.IsVisible = false;
            return;
        }

        KeybindConflictText.Foreground = UnstableBrush;
        KeybindConflictText.Text = shared.Count == 1
            ? Localization.GetText("Launcher_WarningSharedKey", null, shared[0])
            : Localization.GetText("Launcher_WarningSharedKeys", null, string.Join(", ", shared));
        KeybindConflictText.IsVisible = true;
    }

    private static IEnumerable<string> KeysOf(KeybindEditor editor) =>
        editor.KeyFields.Select(field => ((KeyCaptureField)field.Tag!).Value)
                        .Where(key => !string.IsNullOrWhiteSpace(key));

    // Build one "press-to-capture host key -> guest input" row in `editor`'s list.
    private void AddKeybindRow(KeybindEditor editor, string key, string button)
    {
        var grid = new Grid { Margin = new Thickness(0, 0, 0, 6) };
        grid.ColumnDefinitions.Add(new ColumnDefinition { Width = new GridLength(1, GridUnitType.Star) });
        grid.ColumnDefinitions.Add(new ColumnDefinition { Width = new GridLength(12) });
        grid.ColumnDefinitions.Add(new ColumnDefinition { Width = new GridLength(1, GridUnitType.Star) });
        grid.ColumnDefinitions.Add(new ColumnDefinition { Width = GridLength.Auto });

        // Press-to-capture host key field: click it, then press the key or mouse
        // button you want to bind (Escape cancels the capture).
        var capture = new KeyCaptureField { Value = key };
        var keyField = new Border
        {
            Background = KeyIdleBackground,
            BorderBrush = KeyIdleBorder,
            BorderThickness = new Thickness(1),
            CornerRadius = new CornerRadius(4),
            MinHeight = 38,
            Padding = new Thickness(10, 4, 10, 4),
            Cursor = new Avalonia.Input.Cursor(Avalonia.Input.StandardCursorType.Hand),
            Tag = capture,
        };
        capture.Border = keyField;
        capture.Text = new TextBlock
        {
            Text = string.IsNullOrWhiteSpace(key) ? "press a key…" : key,
            Foreground = KeyFieldText,
            HorizontalAlignment = HorizontalAlignment.Center,
            VerticalAlignment = VerticalAlignment.Center,
            FontSize = 14,
        };
        keyField.Child = capture.Text;
        // One PointerPressed handler captures every mouse button via the
        // PointerUpdateKind (Avalonia, like WPF, does not route per-button
        // events on a plain Border). The first LMB press enters listening mode;
        // any press while listening sets that button as the key.
        keyField.PointerPressed += (s, e) =>
        {
            string? buttonName = e.GetCurrentPoint(keyField).Properties.PointerUpdateKind switch
            {
                PointerUpdateKind.LeftButtonPressed => "LMB",
                PointerUpdateKind.RightButtonPressed => "RMB",
                PointerUpdateKind.MiddleButtonPressed => "MMB",
                PointerUpdateKind.XButton1Pressed => "XMB1",
                PointerUpdateKind.XButton2Pressed => "XMB2",
                _ => null
            };
            if (buttonName == null) return;

            if (buttonName == "LMB" && !ReferenceEquals(_activeKeyField, keyField))
            {
                BeginKeyCapture(keyField);   // first LMB click enters listening mode
                return;
            }
            if (ReferenceEquals(_activeKeyField, keyField))
                SetKeyCaptureValue(keyField, buttonName);
        };


        var buttonCombo = BuildKeyCombo(Fable2ConfigFile.ButtonNames, button);

        var removeButton = new Button
        {
            Content = "✕",
            MinWidth = 30,
        };
        ToolTip.SetTip(removeButton, "Remove this binding");
        removeButton.Classes.Add("secondary");

        removeButton.Click += (s, e) =>
        {
            editor.Host.Children.Remove(grid);
            editor.KeyFields.Remove(keyField);
            editor.ButtonCombos.Remove(buttonCombo);
            if (ReferenceEquals(_activeKeyField, keyField)) _activeKeyField = null;
            UpdateCoopUi();
        };

        // The co-op panel reports the key player 2 joins with and any key both maps
        // claim, so it has to follow edits to either list.
        buttonCombo.SelectionChanged += (s, e) => UpdateCoopUi();

        Grid.SetColumn(keyField, 0);
        Grid.SetColumn(buttonCombo, 2);
        Grid.SetColumn(removeButton, 3);
        grid.Children.Add(keyField);
        grid.Children.Add(buttonCombo);
        grid.Children.Add(removeButton);

        editor.Host.Children.Add(grid);
        editor.KeyFields.Add(keyField);
        editor.ButtonCombos.Add(buttonCombo);
    }

    // Enter listening mode on the host key field: the next key or mouse button
    // press sets the binding. Only one field listens at a time.
    private void BeginKeyCapture(Border field)
    {
        if (_activeKeyField != null && _activeKeyField != field) SetKeyCaptureIdle(_activeKeyField);
        _activeKeyField = field;
        field.Background = KeyListeningBackground;
        field.BorderBrush = KeyListeningBorder;
        var capture = (KeyCaptureField)field.Tag!;
        capture.Text.Text = "listening…";
        capture.Text.Foreground = KeyFieldText;
    }

    private void SetKeyCaptureValue(Border field, string name)
    {
        var capture = (KeyCaptureField)field.Tag!;
        capture.Value = name;
        capture.Text.Text = name;
        capture.Text.Foreground = KeyFieldText;
        field.Background = KeyIdleBackground;
        field.BorderBrush = KeyIdleBorder;
        _activeKeyField = null;
        UpdateCoopUi();  // the shared-key warning and the join-key hint follow the maps
    }

    private static void SetKeyCaptureIdle(Border field)
    {
        var capture = (KeyCaptureField)field.Tag!;
        capture.Text.Text = string.IsNullOrWhiteSpace(capture.Value) ? "press a key…" : capture.Value;
        capture.Text.Foreground = KeyFieldText;
        field.Background = KeyIdleBackground;
        field.BorderBrush = KeyIdleBorder;
    }

    // Map an Avalonia Key to the host-key name rex::ui::ParseVirtualKey expects
    // (see Fable2ConfigFile.KeyNames). Returns null for keys that cannot be bound.
    // Avalonia's Key enum carries the same Win32-style names as WPF's.
    private static string? KeyToName(Key key)
    {
        if (key >= Key.A && key <= Key.Z) return ((char)('A' + (key - Key.A))).ToString();
        if (key >= Key.D0 && key <= Key.D9) return ((char)('0' + (key - Key.D0))).ToString();
        if (key >= Key.F1 && key <= Key.F24) return "F" + (int)(key - Key.F1 + 1);
        if (key >= Key.NumPad0 && key <= Key.NumPad9) return "Numpad" + (int)(key - Key.NumPad0);
        return key switch
        {
            Key.Add => "NumpadPlus",
            Key.Subtract => "NumpadMinus",
            Key.Multiply => "NumpadStar",
            Key.Divide => "NumpadSlash",
            Key.Left => "Left",
            Key.Right => "Right",
            Key.Up => "Up",
            Key.Down => "Down",
            Key.Home => "Home",
            Key.End => "End",
            Key.PageUp => "PageUp",
            Key.PageDown => "PageDown",
            Key.Delete => "Delete",
            Key.Insert => "Insert",
            Key.Back => "Backspace",
            Key.Return => "Return",
            Key.Space => "Space",
            Key.Tab => "Tab",
            Key.LeftShift => "Shift",
            Key.RightShift => "Shift",
            Key.LeftCtrl => "Control",
            Key.RightCtrl => "Control",
            Key.LeftAlt => "Alt",
            Key.RightAlt => "Alt",
            Key.PrintScreen => "PrintScreen",
            Key.Pause => "Pause",
            Key.CapsLock => "CapsLock",
            Key.NumLock => "NumLock",
            Key.Scroll => "ScrollLock",
            Key.OemTilde => "Backtick",
            Key.OemMinus => "Minus",
            Key.OemPlus => "Plus",
            Key.OemComma => "Comma",
            Key.OemPeriod => "Period",
            Key.OemSemicolon => "Semicolon",
            Key.OemQuestion => "Slash",
            Key.OemBackslash => "Backslash",
            Key.OemOpenBrackets => "LBracket",
            Key.OemCloseBrackets => "RBracket",
            Key.OemQuotes => "Quote",
            _ => null,
        };
    }

    private void MainWindow_PreviewKeyDown(object? sender, KeyEventArgs e)
    {
        if (_activeKeyField == null) return;
        if (e.Key == Key.Escape)
        {
            SetKeyCaptureIdle(_activeKeyField);
            _activeKeyField = null;
            e.Handled = true;
            return;
        }
        string? name = KeyToName(e.Key);
        if (name != null)
        {
            SetKeyCaptureValue(_activeKeyField, name);
            e.Handled = true;
        }
    }

    private static ComboBox BuildKeyCombo(string[] names, string selected)
    {
        var combo = new ComboBox();
        foreach (string name in names)
            combo.Items.Add(new ComboBoxItem { Content = name, Tag = name });
        combo.SelectedItem = FindTag(combo, selected) ?? combo.Items[0] as ComboBoxItem;
        return combo;
    }

    private static ComboBoxItem? FindTag(ComboBox combo, string tag)
    {
        foreach (object item in combo.Items)
            if (item is ComboBoxItem comboItem &&
                string.Equals(comboItem.Tag?.ToString(), tag, StringComparison.OrdinalIgnoreCase))
                return comboItem;
        return null;
    }

    private void BuildKeybindRows(KeybindEditor editor, List<KeybindEntry> entries)
    {
        editor.Host.Children.Clear();
        editor.KeyFields.Clear();
        editor.ButtonCombos.Clear();
        _activeKeyField = null;
        foreach (KeybindEntry entry in entries)
            AddKeybindRow(editor, entry.Key, entry.Button);
        UpdateCoopUi();
    }

    private void AddKeybindClicked(object? sender, RoutedEventArgs e)
    {
        if (_binds1 != null) AddKeybindRow(_binds1, "", Fable2ConfigFile.ButtonNames[0]);
    }

    // Restore the built-in default keyboard -> gamepad map (rebuilds the rows from the
    // C++ default). The user still has to press Save to persist it.
    private void ResetKeybindsClicked(object? sender, RoutedEventArgs e)
    {
        if (_binds1 != null)
            BuildKeybindRows(_binds1, Fable2ConfigFile.ParseKeybinds(Fable2ConfigValues.DefaultKeyboardGamepadMap));
    }

    private void AddKeybind2Clicked(object? sender, RoutedEventArgs e)
    {
        if (_binds2 != null) AddKeybindRow(_binds2, "", Fable2ConfigFile.ButtonNames[0]);
    }

    private void ResetKeybinds2Clicked(object? sender, RoutedEventArgs e)
    {
        if (_binds2 != null)
            BuildKeybindRows(_binds2, Fable2ConfigFile.ParseKeybinds(Fable2ConfigValues.DefaultKeyboardGamepadMap2));
    }

    // An empty player 2 map is how "no keyboard for player 2" is spelled in the config
    // (src/input/keyboard_gamepad.h only enumerates the second synthetic pad once that
    // map has a binding), so it needs to be reachable from here.
    private void ClearKeybinds2Clicked(object? sender, RoutedEventArgs e)
    {
        if (_binds2 != null) BuildKeybindRows(_binds2, new List<KeybindEntry>());
    }

    private void AddPubgameKeybindClicked(object? sender, RoutedEventArgs e)
    {
        if (_pubgameKeys != null) AddKeybindRow(_pubgameKeys, "", Fable2ConfigFile.ButtonNames[0]);
    }

    // Restore the built-in pub game table keys. Saved with the Save button.
    private void ResetPubgameKeybindsClicked(object? sender, RoutedEventArgs e)
    {
        if (_pubgameKeys != null)
            BuildKeybindRows(_pubgameKeys, Fable2ConfigFile.ParseKeybinds(Fable2ConfigValues.DefaultPubgameKeyMap));
    }

    // The table keys only apply with the pub game cursor on: grey them out when it is off.
    private void PubgameMouseCursorChanged(object? sender, RoutedEventArgs e)
    {
        if (PubgameKeysPanel == null) return;  // raised while the XAML is still loading
        bool on = PubgameMouseCursorCheck.IsChecked == true;
        if (!on && _activeKeyField != null && _pubgameKeys?.KeyFields.Contains(_activeKeyField) == true)
        {
            SetKeyCaptureIdle(_activeKeyField);
            _activeKeyField = null;
        }
        PubgameKeysPanel.IsEnabled = on;
        PubgameKeysPanel.Opacity = on ? 1.0 : 0.5;
    }

    private void ShowMinimapChanged(object? sender, RoutedEventArgs e) => UpdateMinimapElements();

    // What the minimap shows only matters with the minimap on: grey those options out when it is off.
    // They keep their values.
    private void UpdateMinimapElements()
    {
        if (MinimapElementsPanel == null) return;  // raised while the XAML is still loading
        bool on = ShowMinimapCheck.IsChecked == true;
        MinimapElementsPanel.IsEnabled = on;
        MinimapElementsPanel.Opacity = on ? 1.0 : 0.5;
    }

    private static string CollectKeybinds(KeybindEditor? editor)
    {
        if (editor == null) return "";
        var entries = new List<KeybindEntry>();
        for (int i = 0; i < editor.KeyFields.Count; i++)
        {
            string key = ((KeyCaptureField)editor.KeyFields[i].Tag!).Value;
            string button = (editor.ButtonCombos[i].SelectedItem as ComboBoxItem)?.Tag?.ToString() ?? "";
            if (!string.IsNullOrWhiteSpace(key) || !string.IsNullOrWhiteSpace(button))
                entries.Add(new KeybindEntry { Key = key, Button = button });
        }
        return Fable2ConfigFile.BuildKeybinds(entries);
    }

    // Build one "checkbox + label + description" row in the PatchList.
    private void AddPatchRow(string nameKey, string key, string descriptionKey, bool value,
        bool unstable = false, Action? onChecked = null, Action? onUnchecked = null,
        bool experimental = false)
    {
        var grid = new Grid();
        grid.ColumnDefinitions.Add(new ColumnDefinition { Width = new GridLength(1, GridUnitType.Star) });
        grid.ColumnDefinitions.Add(new ColumnDefinition { Width = GridLength.Auto });

        var labelStack = new StackPanel();
        var nameBlock = new TextBlock
        {
            Text = PatchRowName(nameKey, unstable),
            FontWeight = FontWeight.SemiBold,
        };
        if (unstable || experimental) nameBlock.Foreground = UnstableBrush;
        labelStack.Children.Add(nameBlock);
        var descriptionBlock = new TextBlock
        {
            Text = Localization.GetText(descriptionKey),
            FontSize = 12,
            Foreground = MutedBrush,
            TextWrapping = TextWrapping.Wrap,
            Margin = new Thickness(0, 2, 0, 0),
        };
        labelStack.Children.Add(descriptionBlock);
        _patchRowTexts.Add((nameBlock, descriptionBlock, nameKey, descriptionKey, unstable));

        var check = new CheckBox
        {
            IsChecked = value,
            VerticalAlignment = VerticalAlignment.Top,
            Margin = new Thickness(10, 0, 0, 0),
        };
        if (onChecked != null) check.Checked += (s, e) => onChecked();
        if (onUnchecked != null) check.Unchecked += (s, e) => onUnchecked();

        Grid.SetColumn(labelStack, 0);
        Grid.SetColumn(check, 1);
        grid.Children.Add(labelStack);
        grid.Children.Add(check);

        var border = new Border
        {
            // Highlight unstable and experimental patches in red.
            Background = unstable || experimental
                ? new SolidColorBrush(Color.FromArgb(0x26, 0x4A, 0x2C, 0x2C))
                : new SolidColorBrush(Color.FromArgb(0x22, 0x2F, 0x49, 0x41)),
            CornerRadius = new CornerRadius(8),
            Padding = new Thickness(14, 10, 14, 10),
            Margin = new Thickness(0, 0, 0, 10),
            Child = grid,
        };
        (experimental ? ExperimentalList : PatchList).Children.Add(border);
        _patchChecks.Add((key, check));
    }

    private static string PatchRowName(string nameKey, bool unstable) =>
        unstable
            ? Localization.GetText(nameKey) + "  " + Localization.GetText("Launcher_PatchUnstable")
            : Localization.GetText(nameKey);

    private void RefreshPatchRows()
    {
        foreach (var (nameBlock, descriptionBlock, nameKey, descriptionKey, unstable) in _patchRowTexts)
        {
            nameBlock.Text = PatchRowName(nameKey, unstable);
            descriptionBlock.Text = Localization.GetText(descriptionKey);
        }
    }

    // Set a patch checkbox by key (used to satisfy the higher_hf_tick_rate ->
    // high_tick_rate requirement).
    private void SetPatchChecked(string key, bool isChecked)
    {
        foreach (var (k, check) in _patchChecks)
            if (k == key) { check.IsChecked = isChecked; return; }
    }

    private void BuildPatchRows()
    {
        PatchList.Children.Clear();
        ExperimentalList.Children.Clear();
        _patchChecks.Clear();
        _patchRowTexts.Clear();
        AddPatchRow("Launcher_PatchUnlockWebsite", "unlock_website",
            "Launcher_DescriptionPatchUnlockWebsite", _advanced.UnlockWebsite);
        AddPatchRow("Launcher_PatchUnlockCe", "unlock_ce",
            "Launcher_DescriptionPatchUnlockCe", _advanced.UnlockCe);
        AddPatchRow("Launcher_PatchNativeStringDispatch", "native_string_dispatch",
            "Launcher_DescriptionPatchNativeStringDispatch", _advanced.NativeStringDispatch, experimental: true);
        AddPatchRow("Launcher_PatchSkipIntroVideos", "skip_intro_videos",
            "Launcher_DescriptionPatchSkipIntroVideos", _advanced.SkipIntroVideos);
        AddPatchRow("Launcher_PatchMenuLayoutCache", "menu_layout_cache",
            "Launcher_DescriptionPatchMenuLayoutCache", _advanced.MenuLayoutCache, experimental: true);
        AddPatchRow("Launcher_PatchHighTickRate", "high_tick_rate",
            "Launcher_DescriptionPatchHighTickRate",
            _advanced.HighTickRate, unstable: true,
            onUnchecked: () => SetPatchChecked("higher_hf_tick_rate", false));
        AddPatchRow("Launcher_PatchHigherHfTickRate", "higher_hf_tick_rate",
            "Launcher_DescriptionPatchHigherHfTickRate",
            _advanced.HigherHfTickRate, unstable: true,
            onChecked: () => SetPatchChecked("high_tick_rate", true));
        AddPatchRow("Launcher_PatchNativeRefcount", "native_refcount",
            "Launcher_DescriptionPatchNativeRefcount", _advanced.NativeRefcount, experimental: true);
        AddPatchRow("Launcher_PatchNativeOverlappingCopy", "native_overlapping_copy",
            "Launcher_DescriptionPatchNativeOverlappingCopy", _advanced.NativeOverlappingCopy, experimental: true);
        AddPatchRow("Launcher_PatchFasterLoading", "faster_loading",
            "Launcher_DescriptionPatchFasterLoading", _advanced.FasterLoading, experimental: true);
        AddPatchRow("Launcher_PatchGuiEveryHfTick", "gui_every_hf_tick",
            "Launcher_DescriptionPatchGuiEveryHfTick",
            _advanced.GuiEveryHfTick);
        AddPatchRow("Launcher_PatchNativePosePack", "native_pose_pack",
            "Launcher_DescriptionPatchNativePosePack", _advanced.NativePosePack, experimental: true);
        AddPatchRow("Launcher_PatchInterpolation", "interpolation",
            "Launcher_DescriptionPatchInterpolation",
            _advanced.Interpolation);
        AddPatchRow("Launcher_PatchSmoothLightFlicker", "smooth_light_flicker",
            "Launcher_DescriptionPatchSmoothLightFlicker", _advanced.SmoothLightFlicker, experimental: true);
        AddPatchRow("Launcher_PatchDisableMotionBlur", "disable_motion_blur",
            "Launcher_DescriptionPatchDisableMotionBlur", _advanced.DisableMotionBlur);
        AddPatchRow("Launcher_PatchNativeConstantPackets", "native_constant_packets",
            "Launcher_DescriptionPatchNativeConstantPackets", _advanced.NativeConstantPackets, experimental: true);
        AddPatchRow("Launcher_PatchDisableMsaa", "disable_msaa",
            "Launcher_DescriptionPatchDisableMsaa",
            _advanced.DisableMsaa);
        AddPatchRow("Launcher_PatchNativeMatrix", "native_matrix",
            "Launcher_DescriptionPatchNativeMatrix", _advanced.NativeMatrix, experimental: true);
        AddPatchRow("Launcher_PatchRealtimeTextureMorphing", "realtime_texture_morphing",
            "Launcher_DescriptionPatchRealtimeTextureMorphing",
            _advanced.RealtimeTextureMorphing);
        AddPatchRow("Launcher_PatchHeroDogTextureReadback", "hero_dog_texture_readback",
            "Launcher_DescriptionPatchHeroDogTextureReadback",
            _advanced.HeroDogTextureReadback);
        AddPatchRow("Launcher_PatchHardcoreSaving", "hardcore_saving",
            "Launcher_DescriptionPatchHardcoreSaving", _advanced.HardcoreSaving);
    }

    private void CollectPatches()
    {
        foreach (var (key, check) in _patchChecks)
        {
            bool value = check.IsChecked == true;
            switch (key)
            {
                case "unlock_website": _advanced.UnlockWebsite = value; break;
                case "unlock_ce": _advanced.UnlockCe = value; break;
                case "native_string_dispatch": _advanced.NativeStringDispatch = value; break;
                case "skip_intro_videos": _advanced.SkipIntroVideos = value; break;
                case "menu_layout_cache": _advanced.MenuLayoutCache = value; break;
                case "high_tick_rate": _advanced.HighTickRate = value; break;
                case "higher_hf_tick_rate": _advanced.HigherHfTickRate = value; break;
                case "native_refcount": _advanced.NativeRefcount = value; break;
                case "native_overlapping_copy": _advanced.NativeOverlappingCopy = value; break;
                case "faster_loading": _advanced.FasterLoading = value; break;
                case "gui_every_hf_tick": _advanced.GuiEveryHfTick = value; break;
                case "native_pose_pack": _advanced.NativePosePack = value; break;
                case "interpolation": _advanced.Interpolation = value; break;
                case "smooth_light_flicker": _advanced.SmoothLightFlicker = value; break;
                case "disable_motion_blur": _advanced.DisableMotionBlur = value; break;
                case "native_constant_packets": _advanced.NativeConstantPackets = value; break;
                case "disable_msaa": _advanced.DisableMsaa = value; break;
                case "native_matrix": _advanced.NativeMatrix = value; break;
                case "realtime_texture_morphing": _advanced.RealtimeTextureMorphing = value; break;
                case "hero_dog_texture_readback": _advanced.HeroDogTextureReadback = value; break;
                case "hardcore_saving": _advanced.HardcoreSaving = value; break;
            }
        }
    }

    private void MouseSensitivitySliderChanged(object? sender, RangeBaseValueChangedEventArgs e)
    {
        if (MouseSensitivityBox is not null)
            MouseSensitivityBox.Text = ((int)e.NewValue).ToString(CultureInfo.InvariantCulture);
    }

    private void MouseSensitivityBoxLostFocus(object? sender, RoutedEventArgs e)
    {
        if (int.TryParse(MouseSensitivityBox.Text, NumberStyles.Integer, CultureInfo.InvariantCulture,
            out int value))
        {
            value = Math.Clamp(value, 1, 4096);
            MouseSensitivitySlider.Value = value;
            MouseSensitivityBox.Text = value.ToString(CultureInfo.InvariantCulture);
        }
        else
        {
            MouseSensitivityBox.Text = ((int)MouseSensitivitySlider.Value).ToString(CultureInfo.InvariantCulture);
        }
    }

    private void HotFuncYieldSliderChanged(object? sender, RangeBaseValueChangedEventArgs e)
    {
        if (HotFuncYieldBox is not null)
            HotFuncYieldBox.Text = ((int)e.NewValue).ToString(CultureInfo.InvariantCulture);
    }

    private void HotFuncYieldBoxLostFocus(object? sender, RoutedEventArgs e)
    {
        if (int.TryParse(HotFuncYieldBox.Text, NumberStyles.Integer, CultureInfo.InvariantCulture,
            out int value))
        {
            value = Math.Clamp(value, 0, 4096);
            HotFuncYieldSlider.Value = Math.Clamp(value, 0, 16);
            HotFuncYieldBox.Text = value.ToString(CultureInfo.InvariantCulture);
        }
        else
        {
            HotFuncYieldBox.Text = ((int)HotFuncYieldSlider.Value).ToString(CultureInfo.InvariantCulture);
        }
    }

    // ---- Photo mode ([photo_mode] in fable2_config.toml) ----

    private static void FillKeyCombo(ComboBox combo, string value)
    {
        if (combo.Items.Count == 0)
            foreach (string name in Fable2ConfigFile.KeyNames)
                if (!name.EndsWith("MB", StringComparison.Ordinal) && !name.StartsWith("XMB", StringComparison.Ordinal))
                    combo.Items.Add(name);
        // Keep a key the list does not have (hand-edited file) selectable.
        if (!string.IsNullOrWhiteSpace(value) && !combo.Items.Contains(value)) combo.Items.Add(value);
        combo.SelectedItem = value;
    }

    private void LoadPhotoMode()
    {
        PhotoModeEnabledCheck.IsChecked = _advanced.PhotoModeEnabled;
        FillKeyCombo(PhotoModeToggleKeyCombo, _advanced.PhotoModeToggleKey);
        FillKeyCombo(PhotoModeScreenshotKeyCombo, _advanced.PhotoModeScreenshotKey);
        if (PhotoModeGamepadCombo.Items.Count == 0)
            foreach (string combo in Fable2ConfigFile.PhotoModeGamepadToggles) PhotoModeGamepadCombo.Items.Add(combo);
        PhotoModeGamepadText.Text = _advanced.PhotoModeGamepadToggle;
        // A hand-edited value that is not one of the known shortcuts still
        // shows up in the picker, like the WPF editable combo kept it.
        if (PhotoModeGamepadCombo.Items.Contains(_advanced.PhotoModeGamepadToggle))
            PhotoModeGamepadCombo.SelectedItem = _advanced.PhotoModeGamepadToggle;
        PhotoModeMoveSpeedBox.Text = Fable2ConfigFile.FormatDouble(_advanced.PhotoModeMoveSpeed);
        PhotoModeMouseSensitivityBox.Text = Fable2ConfigFile.FormatDouble(_advanced.PhotoModeMouseSensitivity);
        PhotoModeMaxDistanceBox.Text = Fable2ConfigFile.FormatDouble(_advanced.PhotoModeMaxDistance);
        PhotoModeScreenshotFolderBox.Text = _advanced.PhotoModeScreenshotFolder;
    }

    private static double ReadDoubleBox(TextBox box, double fallback, double min, double max)
    {
        return double.TryParse(box.Text.Trim(), NumberStyles.Float, CultureInfo.InvariantCulture, out double value)
               && double.IsFinite(value)
            ? Math.Clamp(value, min, max)
            : fallback;
    }

    private void CollectPhotoMode()
    {
        _advanced.PhotoModeEnabled = PhotoModeEnabledCheck.IsChecked == true;
        if (PhotoModeToggleKeyCombo.SelectedItem is string toggleKey) _advanced.PhotoModeToggleKey = toggleKey;
        if (PhotoModeScreenshotKeyCombo.SelectedItem is string shotKey) _advanced.PhotoModeScreenshotKey = shotKey;
        string pad = PhotoModeGamepadText.Text.Trim();
        _advanced.PhotoModeGamepadToggle = pad.Length == 0 ? "Off" : pad;
        _advanced.PhotoModeMoveSpeed = ReadDoubleBox(PhotoModeMoveSpeedBox, _advanced.PhotoModeMoveSpeed, 0.1, 1000.0);
        _advanced.PhotoModeMouseSensitivity =
            ReadDoubleBox(PhotoModeMouseSensitivityBox, _advanced.PhotoModeMouseSensitivity, 0.0001, 0.1);
        _advanced.PhotoModeMaxDistance =
            ReadDoubleBox(PhotoModeMaxDistanceBox, _advanced.PhotoModeMaxDistance, 0.0, 100000.0);
        string folder = PhotoModeScreenshotFolderBox.Text.Trim();
        _advanced.PhotoModeScreenshotFolder = folder.Length == 0 ? "screenshots" : folder;
    }

    private void SaveAdvancedClicked(object? sender, RoutedEventArgs e)
    {
        if (_executableDirectory is null)
        {
            MsgBox.Show(this, "Choose the game folder first.", "Game not found");
            return;
        }

        _advanced.MouseLook = MouseLookCheck.IsChecked == true;
        _advanced.MouseLookMode = Fable2ConfigFile.NormalizeMouseLookMode(SelectedTag(MouseLookModeCombo));
        _advanced.MouseLookScale = (int)MouseSensitivitySlider.Value;
        _advanced.MouseAimMode = Fable2ConfigFile.NormalizeMouseAimMode(SelectedTag(MouseAimModeCombo));
        _advanced.InvertCamera = Fable2ConfigFile.NormalizeInvertMode(SelectedTag(InvertCameraCombo));
        _advanced.InvertAim = Fable2ConfigFile.NormalizeInvertMode(SelectedTag(InvertAimCombo));
        _advanced.MouseAimSens = ReadDoubleBox(MouseAimSensBox, _advanced.MouseAimSens,
            Fable2ConfigFile.MouseAimSensMin, Fable2ConfigFile.MouseAimSensMax);
        _advanced.HotFuncYieldEvery = int.TryParse(HotFuncYieldBox.Text, NumberStyles.Integer,
            CultureInfo.InvariantCulture, out int yieldEvery)
            ? Math.Clamp(yieldEvery, 0, 4096) : (int)HotFuncYieldSlider.Value;
        // Only overwrite a map whose editor actually exists, so a hand-edited value in the
        // file can never be replaced by an empty string from a list that was never built.
        if (_binds1 != null) _advanced.KeyboardGamepadMap = CollectKeybinds(_binds1);
        if (_binds2 != null) _advanced.KeyboardGamepadMap2 = CollectKeybinds(_binds2);
        if (_pubgameKeys != null) _advanced.PubgameKeyMap = CollectKeybinds(_pubgameKeys);
        _advanced.PubgameMouseCursor = PubgameMouseCursorCheck.IsChecked == true;
        _advanced.EnableCoop = EnableCoopCheck.IsChecked == true;
        _advanced.CoopJoinInGameOnly = CoopJoinInGameCheck.IsChecked == true;
        _advanced.DeviceAssignment = $"P1:{_player1Device},P2:{_player2Device}";
        _advanced.PreloadGameData = PreloadGameDataCheck.IsChecked == true;
        _advanced.PreferPerformanceCores = PerformanceCoresCheck.IsChecked == true;
        _advanced.OutputChannels = Fable2ConfigFile.NormalizeOutputChannels(SelectedTag(AudioOutputCombo));
        CollectPatches();
        _advanced.ShowMinimap = ShowMinimapCheck.IsChecked == true;
        _advanced.MinimapArrow = MinimapArrowCheck.IsChecked == true;
        _advanced.MinimapTrail = MinimapTrailCheck.IsChecked == true;
        _advanced.MinimapMerchants = MinimapMerchantsCheck.IsChecked == true;
        _advanced.MinimapVillagers = MinimapVillagersCheck.IsChecked == true;
        _advanced.MinimapEnemies = MinimapEnemiesCheck.IsChecked == true;
        CollectPhotoMode();

        string path = AdvancedConfigPath();
        try
        {
            Fable2ConfigFile.Write(path, _advanced);
            // A key here may have been pinned into fable_2.toml by an earlier run
            // (see Fable2ConfigFile.SeededCvarKeys); clear it so this save wins.
            LauncherConfigFile.RemoveKeys(Path.Combine(_executableDirectory ?? AppContext.BaseDirectory,
                "fable_2.toml"), Fable2ConfigFile.SeededCvarKeys);
            AdvancedStatusText.Text = $"Saved {Path.GetFileName(path)}.";
            RenderPresets(); // Disable MSAA and the [perf] options decide whether a preset still matches.
        }
        catch (Exception exception)
        {
            MsgBox.Show(this, exception.Message, "Could not save advanced settings");
        }
    }
}

internal static class LauncherState
{
    private static readonly string LocalStatePath = Path.Combine(AppContext.BaseDirectory,
        "launcher-game-path.txt");

    public static string? LoadGameDirectory()
    {
        try
        {
            if (File.Exists(LocalStatePath)) return File.ReadAllText(LocalStatePath).Trim();
            return null;
        }
        catch { return null; }
    }

    public static void SaveGameDirectory(string directory)
    {
        try
        {
            File.WriteAllText(LocalStatePath, directory);
            return;
        }
        catch
        {
            // Graphics saving reports write failures separately. No global
            // fallback: different installations must not inherit other paths.
        }
    }
}