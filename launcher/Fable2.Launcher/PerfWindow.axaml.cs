// PerfWindow.axaml.cs - the performance history window: the sessions the game
// recorded (PerfHistory.cs), all of them side by side in the overview (the
// list's first item), one at a time with its charts, or against a second one
// with the settings that differ. Opened from the main window's Performance
// button and its last-session card.
//
// Reading a session's frames.csv can take a moment for a long session, so it
// runs off the UI thread; a load that finishes after another session was
// picked is dropped (_loadVersion).
using System.Globalization;
using System.IO;
using Avalonia;
using Avalonia.Controls;
using Avalonia.Input;
using Avalonia.Interactivity;
using Avalonia.Layout;
using Avalonia.Media;
using Avalonia.Platform.Storage;

namespace Fable2Launcher;

public partial class PerfWindow : Window
{
    private static readonly IBrush BetterBrush = new SolidColorBrush(Color.Parse("#FF7FE0A6"));
    private static readonly IBrush WorseBrush = new SolidColorBrush(Color.Parse("#FFE06666"));
    private static readonly IBrush MutedBrush = new SolidColorBrush(Color.Parse("#FF9DA8A3"));
    private static readonly IBrush TileBrush = new SolidColorBrush(Color.Parse("#222F4941"));

    private readonly string _sessionsFolder = "";
    private readonly string _logsFolder = "";
    private List<PerfSessionInfo> _sessions = new();
    private PerfSessionInfo? _current;
    private PerfSummary? _currentSummary;
    private PerfFrames? _currentFrames;
    private PerfSessionInfo? _other;
    // Frames already read, by session name; a few sessions' worth.
    private readonly Dictionary<string, PerfFrames?> _framesCache = new();
    private int _loadVersion;
    // The list item that stands for the overview.
    private static readonly object OverviewTag = new();
    // The overview's rows; null until worked out for the current list.
    private List<PerfOverviewRow>? _overviewRows;
    private int _compareVersion;
    private bool _filling;

    // For the XAML previewer.
    public PerfWindow() : this(AppContext.BaseDirectory, null)
    {
    }

    /// <param name="gameDirectory">The game's folder (its data folder holds perf/sessions).</param>
    /// <param name="select">The session to show first; null for the newest.</param>
    public PerfWindow(string gameDirectory, string? select)
    {
        InitializeComponent();
        _sessionsFolder = PerfHistory.SessionsFolder(gameDirectory);
        _logsFolder = PerfHistory.LogsFolder(gameDirectory);
        ApplyText();
        Opened += async (_, _) => await ReloadAsync(select);
    }

    private static string T(string id, params object[] args) => PerfHistory.Text(id, args);

    private void ApplyText()
    {
        Title = T("Launcher_PerfWindowTitle");
        SessionsTitle.Text = T("Launcher_PerfSessions");
        EmptyText.Text = T("Launcher_PerfNoSessionsShort");
        NoSessionText.Text = T("Launcher_PerfNoSessions");
        PinButton.Content = T("Launcher_PerfPin");
        DeleteButton.Content = T("Launcher_PerfDelete");
        OpenFolderButton.Content = T("Launcher_PerfOpenFolder");
        PinDescription.Text = T("Launcher_PerfPinDescription");
        CopySummaryButton.Content = T("Launcher_PerfCopySummary");
        ExportButton.Content = T("Launcher_PerfExport");
        ToolTip.SetTip(ExportButton, T("Launcher_PerfExportTip"));
        FrameTimesTitle.Text = T("Launcher_PerfFrameTimes");
        FrameTimesDescription.Text = T("Launcher_PerfFrameTimesDescription");
        FramesMissingText.Text = T("Launcher_PerfNoFrames");
        SlowestFramesTitle.Text = T("Launcher_PerfSlowestFrames");
        SlowestFramesDescription.Text = T("Launcher_PerfSlowestFramesDescription");
        CompareTitle.Text = T("Launcher_PerfCompare");
        CompareDescription.Text = T("Launcher_PerfCompareDescription");
        PcTitle.Text = T("Launcher_PerfPcAndSettings");
        OverviewTitle.Text = T("Launcher_PerfOverview");
        OverviewDescription.Text = T("Launcher_PerfOverviewDescription");
        OverviewLoadingText.Text = T("Launcher_PerfOverviewLoading");
        OverviewFootnote.Text = T("Launcher_PerfOverviewFromFrames");
        CopyTableButton.Content = T("Launcher_PerfOverviewCopy");
        ToolTip.SetTip(CopyTableButton, T("Launcher_PerfOverviewCopyTip"));
    }

    // ---- The session list ----

    /// <param name="select">The session to show; null for the overview.</param>
    private async Task ReloadAsync(string? select)
    {
        _sessions = await Task.Run(() => PerfHistory.List(_sessionsFolder));
        _overviewRows = null;
        _filling = true;
        SessionList.Items.Clear();
        bool any = _sessions.Count > 0;
        // The overview first, then the sessions, newest first.
        if (any) SessionList.Items.Add(new ListBoxItem { Content = OverviewRow(), Tag = OverviewTag });
        foreach (PerfSessionInfo session in _sessions)
            SessionList.Items.Add(new ListBoxItem { Content = SessionRow(session), Tag = session });
        _filling = false;

        EmptyText.IsVisible = !any;
        NoSessionText.IsVisible = !any;
        OpenFolderButton.IsEnabled = Directory.Exists(_sessionsFolder);
        if (!any)
        {
            _current = null;
            DetailScroll.IsVisible = OverviewScroll.IsVisible = false;
            SessionButtons.IsVisible = true;
            PinButton.IsEnabled = DeleteButton.IsEnabled = false;
            return;
        }
        int index = select is null ? 0 : _sessions.FindIndex(s => s.Name == select) + 1;
        if (SessionList.SelectedIndex == index) await ShowItemAsync(SessionList.SelectedItem);
        else SessionList.SelectedIndex = index;
    }

    private static Control OverviewRow() => new StackPanel
    {
        Children =
        {
            new TextBlock { Text = T("Launcher_PerfOverview"), FontWeight = FontWeight.SemiBold },
            new TextBlock { Text = T("Launcher_PerfOverviewShort"), FontSize = 12, Foreground = MutedBrush, Margin = new Thickness(0, 2, 0, 0) },
        },
    };

    private static string When(PerfSessionInfo session) =>
        session.Start?.ToString("g", CultureInfo.CurrentCulture) ?? session.Name;

    private static Control SessionRow(PerfSessionInfo session)
    {
        string detail;
        if (session.Error is not null) detail = T("Launcher_PerfUnreadableShort");
        else if (session.Summary is PerfSummary summary)
        {
            PerfStats stats = PerfHistory.Headline(summary);
            detail = T("Launcher_PerfRowNumbers", PerfHistory.Number(stats.AvgFps), PerfHistory.Number(stats.Low1Fps),
                PerfHistory.Duration(summary.All.Seconds));
        }
        else detail = T("Launcher_PerfUnfinishedShort");
        if (session.Pinned) detail += " · " + T("Launcher_PerfPinned");
        return new StackPanel
        {
            Children =
            {
                new TextBlock { Text = When(session), FontWeight = FontWeight.SemiBold },
                new TextBlock { Text = detail, FontSize = 12, Foreground = MutedBrush, Margin = new Thickness(0, 2, 0, 0) },
            },
        };
    }

    private async void SessionSelected(object? sender, SelectionChangedEventArgs e)
    {
        if (_filling) return;
        await ShowItemAsync(SessionList.SelectedItem);
    }

    private async Task ShowItemAsync(object? item)
    {
        if (item is ListBoxItem { Tag: PerfSessionInfo session }) await ShowAsync(session);
        else if (item is ListBoxItem { Tag: var tag } && tag == OverviewTag) await ShowOverviewAsync();
    }

    private async Task<PerfFrames?> FramesAsync(PerfSessionInfo session)
    {
        if (_framesCache.TryGetValue(session.Name, out PerfFrames? cached)) return cached;
        PerfFrames? frames = await Task.Run(() => ReadFrames(session));
        if (_framesCache.Count >= 4) _framesCache.Clear();
        _framesCache[session.Name] = frames;
        return frames;
    }

    /// <summary>A session's frames.csv, or null when it is missing or can't be read. Any thread.</summary>
    private static PerfFrames? ReadFrames(PerfSessionInfo session)
    {
        string path = Path.Combine(session.Folder, "frames.csv");
        try
        {
            return File.Exists(path) ? PerfFrames.Load(path) : null;
        }
        catch (Exception exception) when (exception is IOException or UnauthorizedAccessException)
        {
            return null;
        }
    }

    // ---- One session ----

    private async Task ShowAsync(PerfSessionInfo session)
    {
        int version = ++_loadVersion;
        _current = session;
        OverviewScroll.IsVisible = false;
        DetailScroll.IsVisible = true;
        SessionButtons.IsVisible = PinButton.IsEnabled = DeleteButton.IsEnabled = true;
        PinButton.Content = T(session.Pinned ? "Launcher_PerfUnpin" : "Launcher_PerfPin");
        ActionText.IsVisible = false;
        SessionTitle.Text = session.Start?.ToString("f", CultureInfo.CurrentCulture) ?? session.Name;
        PerfFrames? frames = await FramesAsync(session);
        if (version != _loadVersion) return;
        _currentFrames = frames;
        _currentSummary = PerfHistory.Summary(session, frames);
        FillSummary(session, _currentSummary);
        FrameChart.Frames = frames;
        FrameChart.IsVisible = frames is { Count: > 0 };
        FramesMissingText.IsVisible = !FrameChart.IsVisible;
        LegendA.Text = T("Launcher_PerfThisSession", When(session));
        FillPc(session);
        FillCompareChoices();
        await RefreshComparisonAsync();
    }

    private void FillSummary(PerfSessionInfo session, PerfSummary? summary)
    {
        UnfinishedText.IsVisible = true;
        if (session.Error is not null) UnfinishedText.Text = T("Launcher_PerfUnreadable", session.Error);
        else if (summary is null) UnfinishedText.Text = T("Launcher_PerfNoData");
        else if (summary.FromFrames) UnfinishedText.Text = T("Launcher_PerfUnfinished");
        else UnfinishedText.IsVisible = false;
        if (summary is not null && summary.FramesDropped > 0)
        {
            UnfinishedText.Text = (UnfinishedText.IsVisible ? UnfinishedText.Text + " " : "")
                                  + T("Launcher_PerfFramesDropped", summary.FramesDropped);
            UnfinishedText.IsVisible = true;
        }

        StatTiles.Children.Clear();
        CopySummaryButton.IsEnabled = summary is not null;
        ExportButton.IsEnabled = session.Error is null;
        if (summary is null)
        {
            SessionSubtitle.Text = "";
            StatsNote.Text = "";
            LimitedByText.Text = T("Launcher_PerfLimitedByLine", "—");
            LimitedByAdvice.Text = "";
            return;
        }
        SessionSubtitle.Text = T("Launcher_PerfSessionLength", PerfHistory.Duration(summary.All.Seconds),
            PerfHistory.Duration(summary.Gameplay.Seconds));
        bool gameplay = summary.Gameplay.Frames > 0;
        PerfStats big = PerfHistory.Headline(summary);
        AddTile("Launcher_PerfAverageFps", "Launcher_PerfAverageFpsTip", PerfHistory.Number(big.AvgFps), PerfHistory.Number(summary.All.AvgFps));
        AddTile("Launcher_PerfLow1", "Launcher_PerfLow1Tip", PerfHistory.Number(big.Low1Fps), PerfHistory.Number(summary.All.Low1Fps));
        AddTile("Launcher_PerfLow01", "Launcher_PerfLow01Tip", PerfHistory.Number(big.Low01Fps), PerfHistory.Number(summary.All.Low01Fps));
        AddTile("Launcher_PerfStuttersPerMin", "Launcher_PerfStuttersTip", PerfHistory.Number(big.StuttersPerMin), PerfHistory.Number(summary.All.StuttersPerMin));
        AddTile("Launcher_PerfPacing", "Launcher_PerfPacingTip", PerfHistory.Percent(big.PacingShare), PerfHistory.Percent(summary.All.PacingShare));
        StatsNote.Text = T(gameplay ? "Launcher_PerfStatsNote" : "Launcher_PerfStatsNoGameplay");
        LimitedByText.Text = T("Launcher_PerfLimitedByLine", PerfHistory.LimitedByText(summary.LimitedBy));
        LimitedByAdvice.Text = PerfHistory.LimitedByAdvice(summary.LimitedBy);
    }

    private void AddTile(string labelKey, string tipKey, string value, string allFrames)
    {
        var tile = new Border
        {
            Background = TileBrush,
            CornerRadius = new CornerRadius(8),
            Padding = new Thickness(12, 10),
            Margin = new Thickness(0, 0, 8, 0),
            Child = new StackPanel
            {
                Children =
                {
                    new TextBlock { Text = T(labelKey), FontSize = 12, Foreground = MutedBrush, TextWrapping = TextWrapping.Wrap },
                    new TextBlock { Text = value, FontSize = 26, FontWeight = FontWeight.SemiBold, Margin = new Thickness(0, 2, 0, 0) },
                    new TextBlock { Text = T("Launcher_PerfAllFramesValue", allFrames), FontSize = 11, Foreground = MutedBrush },
                },
            },
        };
        ToolTip.SetTip(tile, T(tipKey));
        StatTiles.Children.Add(tile);
    }

    private void FillPc(PerfSessionInfo session)
    {
        PerfPc pc = session.Pc;
        PcText.Text = pc.Cpu.Length == 0
            ? "—"
            : T("Launcher_PerfPcDetails", pc.Cpu, pc.LogicalCores, pc.PerformanceCores, pc.EfficiencyCores,
                (pc.RamMb / 1024.0).ToString("0", CultureInfo.InvariantCulture), pc.Os);
        SettingsText.Text = PerfHistory.SettingsLine(session);
    }

    // ---- The overview ----

    private async Task ShowOverviewAsync()
    {
        int version = ++_loadVersion; // drops a session load still running
        _current = null;
        DetailScroll.IsVisible = false;
        OverviewScroll.IsVisible = true;
        SessionButtons.IsVisible = false;
        OverviewActionText.IsVisible = false;
        if (_overviewRows is null)
        {
            // Sessions the game didn't finish need their frames read; that can take a moment.
            OverviewTable.Children.Clear();
            OverviewFootnote.IsVisible = false;
            CopyTableButton.IsEnabled = false;
            OverviewLoadingText.IsVisible = true;
            List<PerfSessionInfo> sessions = _sessions;
            List<PerfOverviewRow> rows = await Task.Run(() => PerfHistory.Overview(sessions, ReadFrames));
            if (sessions != _sessions) return; // reloaded meanwhile; that reload shows its own
            _overviewRows = rows;
            if (version != _loadVersion) return;
        }
        OverviewLoadingText.IsVisible = false;
        FillOverview(_overviewRows);
    }

    private void FillOverview(List<PerfOverviewRow> rows)
    {
        OverviewTable.Children.Clear();
        OverviewTable.RowDefinitions.Clear();
        var columns = new ColumnDefinitions();
        foreach (string _ in PerfHistory.OverviewColumns) columns.Add(new ColumnDefinition(GridLength.Auto));
        columns.Add(new ColumnDefinition(GridLength.Star)); // the rows' highlight runs to the edge
        OverviewTable.ColumnDefinitions = columns;
        int span = columns.Count;

        bool Numeric(int column) =>
            column >= PerfHistory.OverviewFirstNumberColumn && column < PerfHistory.OverviewEndNumberColumn;
        TextBlock Cell(int row, int column, string text, bool header)
        {
            var block = new TextBlock
            {
                Text = text,
                FontSize = header ? 12 : 13,
                Foreground = header ? MutedBrush : Brushes.White,
                FontWeight = header || column > 0 ? FontWeight.Normal : FontWeight.SemiBold,
                Margin = new Thickness(column == 0 ? 10 : 0, 7, 22, 7),
                VerticalAlignment = VerticalAlignment.Center,
                HorizontalAlignment = Numeric(column) ? HorizontalAlignment.Right : HorizontalAlignment.Left,
                IsHitTestVisible = false,
            };
            Grid.SetRow(block, row);
            Grid.SetColumn(block, column);
            OverviewTable.Children.Add(block);
            return block;
        }

        OverviewTable.RowDefinitions.Add(new RowDefinition(GridLength.Auto));
        for (int column = 0; column < PerfHistory.OverviewColumns.Count; ++column)
            Cell(0, column, T(PerfHistory.OverviewColumns[column]), header: true);
        var line = new Border { Height = 1, Background = TileBrush, VerticalAlignment = VerticalAlignment.Bottom };
        Grid.SetColumnSpan(line, span);
        OverviewTable.Children.Add(line);

        int index = 1;
        foreach (PerfOverviewRow row in rows)
        {
            OverviewTable.RowDefinitions.Add(new RowDefinition(GridLength.Auto));
            // The row's background: hover shows it, a click opens the session.
            var hit = new Border { CornerRadius = new CornerRadius(6), Cursor = new Cursor(StandardCursorType.Hand) };
            hit.Classes.Add("overview-row");
            ToolTip.SetTip(hit, T("Launcher_PerfOverviewOpen"));
            PerfSessionInfo session = row.Session;
            hit.PointerReleased += (_, _) => SelectSession(session);
            Grid.SetRow(hit, index);
            Grid.SetColumnSpan(hit, span);
            OverviewTable.Children.Add(hit);
            string[] cells = PerfHistory.OverviewCells(row, When(session));
            for (int column = 0; column < cells.Length; ++column)
            {
                TextBlock cell = Cell(index, column, cells[column], header: false);
                if (column == 1 && session.Version.Length == 0) cell.Foreground = MutedBrush;
            }
            ++index;
        }
        OverviewFootnote.IsVisible = rows.Any(row => row.FromFrames);
        CopyTableButton.IsEnabled = rows.Count > 0;
    }

    private void SelectSession(PerfSessionInfo session)
    {
        int index = _sessions.IndexOf(session);
        if (index >= 0) SessionList.SelectedIndex = index + 1; // after the overview
    }

    private async void CopyTableClicked(object? sender, RoutedEventArgs e)
    {
        if (_overviewRows is null || Clipboard is null) return;
        await Clipboard.SetTextAsync(PerfHistory.OverviewMarkdown(_overviewRows));
        OverviewActionText.Text = T("Launcher_PerfOverviewCopied");
        OverviewActionText.IsVisible = true;
    }

    // ---- Comparing ----

    private void FillCompareChoices()
    {
        string? keep = _other?.Name;
        _filling = true;
        CompareCombo.Items.Clear();
        CompareCombo.Items.Add(new ComboBoxItem { Content = T("Launcher_PerfCompareNone") });
        int selected = 0;
        foreach (PerfSessionInfo session in _sessions)
        {
            if (session == _current || session.Error is not null) continue;
            string label = session.Summary is PerfSummary summary
                ? T("Launcher_PerfCompareChoice", When(session), PerfHistory.Number(PerfHistory.Headline(summary).AvgFps))
                : When(session);
            CompareCombo.Items.Add(new ComboBoxItem { Content = label, Tag = session });
            if (session.Name == keep) selected = CompareCombo.Items.Count - 1;
        }
        CompareCombo.SelectedIndex = selected;
        _other = selected > 0 ? (PerfSessionInfo)((ComboBoxItem)CompareCombo.Items[selected]!).Tag! : null;
        _filling = false;
    }

    private async void CompareSelected(object? sender, SelectionChangedEventArgs e)
    {
        if (_filling) return;
        _other = CompareCombo.SelectedItem is ComboBoxItem { Tag: PerfSessionInfo session } ? session : null;
        await RefreshComparisonAsync();
    }

    private async Task RefreshComparisonAsync()
    {
        int version = ++_compareVersion;
        IReadOnlyList<(double, double)>? curveA = _currentFrames is { Count: > 0 }
            ? PerfMetrics.PercentileCurve(PerfMetrics.GameplayOrAllFrameTimes(_currentFrames))
            : null;
        PerfSessionInfo? other = _other;
        if (other is null || _current is null || _currentSummary is null)
        {
            CurveChart.SetSeries(curveA, null);
            LegendBPanel.IsVisible = false;
            ComparePanel.IsVisible = false;
            return;
        }
        PerfFrames? otherFrames = await FramesAsync(other);
        if (version != _compareVersion) return;
        PerfSummary? otherSummary = PerfHistory.Summary(other, otherFrames);
        CurveChart.SetSeries(curveA, otherFrames is { Count: > 0 }
            ? PerfMetrics.PercentileCurve(PerfMetrics.GameplayOrAllFrameTimes(otherFrames))
            : null);
        LegendB.Text = T("Launcher_PerfOtherSession", When(other));
        LegendBPanel.IsVisible = otherFrames is { Count: > 0 };
        ComparePanel.IsVisible = true;
        CompareWarnings.Children.Clear();
        CompareTable.Children.Clear();
        SettingsDiffList.Children.Clear();
        if (otherSummary is null)
        {
            VerdictText.Text = T("Launcher_PerfVerdictUnknown");
            SettingsDiffTitle.Text = "";
            return;
        }
        // How this session did against the other one.
        PerfComparison comparison = PerfHistory.Compare(other, otherSummary, _current, _currentSummary);
        FillVerdict(comparison, other);
        FillCompareTable(comparison, other);
        FillDifferences(comparison);
    }

    private void FillVerdict(PerfComparison comparison, PerfSessionInfo other)
    {
        PerfMetricDelta fps = comparison.Metrics.First(m => m.Id == "avg_fps");
        PerfMetricDelta low1 = comparison.Metrics.First(m => m.Id == "low1_fps");
        string percent = fps.DeltaShare is double d ? Math.Abs(d * 100).ToString("0", CultureInfo.InvariantCulture) : "?";
        string lowPercent = low1.DeltaShare is double l ? Math.Abs(l * 100).ToString("0", CultureInfo.InvariantCulture) : "?";
        (VerdictText.Text, VerdictText.Foreground) = comparison.Overall switch
        {
            PerfChange.Better when fps.Change == PerfChange.Better => (T("Launcher_PerfVerdictFaster", percent, When(other)), BetterBrush),
            PerfChange.Worse when fps.Change == PerfChange.Worse => (T("Launcher_PerfVerdictSlower", percent, When(other)), WorseBrush),
            PerfChange.Better => (T("Launcher_PerfVerdictSmoother", lowPercent, When(other)), BetterBrush),
            PerfChange.Worse => (T("Launcher_PerfVerdictRougher", lowPercent, When(other)), WorseBrush),
            PerfChange.Same => (T("Launcher_PerfVerdictSame", (PerfHistory.NoiseShare * 100).ToString("0", CultureInfo.InvariantCulture)), (IBrush)Brushes.White),
            _ => (T("Launcher_PerfVerdictUnknown"), MutedBrush),
        };
        void Warn(string text) => CompareWarnings.Children.Add(new TextBlock
        {
            Text = "• " + text, FontSize = 12, Foreground = MutedBrush, TextWrapping = TextWrapping.Wrap,
        });
        if (comparison.DifferentRenderer)
            Warn(T("Launcher_PerfWarnDifferentRenderer", other.Renderer, _current!.Renderer));
        // The default renderer setting is D3D12 on Windows and Vulkan on Linux, so the
        // settings can match when the renderers don't.
        else if (comparison.SameSettings) Warn(T("Launcher_PerfWarnSameSettings"));
        if (comparison.DifferentPc) Warn(T("Launcher_PerfWarnDifferentPc"));
        if (comparison.DifferentVersion)
            Warn(T("Launcher_PerfWarnDifferentVersion", Or(other.Version), Or(_current!.Version)));
        if (!comparison.UsesGameplay) Warn(T("Launcher_PerfWarnAllFrames"));
        else if (comparison.Short) Warn(T("Launcher_PerfWarnShort"));
    }

    private static string Or(string value) => value.Length > 0 ? value : "?";

    private void FillCompareTable(PerfComparison comparison, PerfSessionInfo other)
    {
        CompareTable.ColumnDefinitions = new ColumnDefinitions("2*,*,*,*");
        CompareTable.RowDefinitions.Clear();
        void Cell(int row, int column, string text, IBrush? brush = null, bool header = false)
        {
            var block = new TextBlock
            {
                Text = text,
                FontSize = header ? 12 : 13,
                Foreground = brush ?? (header ? MutedBrush : Brushes.White),
                FontWeight = header ? FontWeight.Normal : FontWeight.SemiBold,
                Margin = new Thickness(0, 3, 8, 3),
                TextWrapping = TextWrapping.Wrap,
                HorizontalAlignment = column == 0 ? HorizontalAlignment.Left : HorizontalAlignment.Right,
            };
            if (column == 0 && !header) block.FontWeight = FontWeight.Normal;
            Grid.SetRow(block, row);
            Grid.SetColumn(block, column);
            CompareTable.Children.Add(block);
        }
        CompareTable.RowDefinitions.Add(new RowDefinition(GridLength.Auto));
        Cell(0, 0, T(comparison.UsesGameplay ? "Launcher_PerfGameplay" : "Launcher_PerfAllFrames"), header: true);
        Cell(0, 1, T("Launcher_PerfThisSessionShort"), header: true);
        Cell(0, 2, When(other), header: true);
        Cell(0, 3, T("Launcher_PerfChange"), header: true);
        int row = 1;
        foreach (PerfMetricDelta metric in comparison.Metrics)
        {
            CompareTable.RowDefinitions.Add(new RowDefinition(GridLength.Auto));
            bool share = metric.Id == "pacing_share";
            string Value(double? v) => share ? PerfHistory.Percent(v) : PerfHistory.Number(v);
            string change = metric.Change == PerfChange.Unknown ? "—"
                : metric.Change == PerfChange.Same ? T("Launcher_PerfChangeSame")
                : metric.Id is "stutters_per_min" or "pacing_share"
                    ? Signed(metric.B - metric.A, share)
                    : Signed(metric.DeltaShare, percent: true);
            IBrush brush = metric.Change switch
            {
                PerfChange.Better => BetterBrush,
                PerfChange.Worse => WorseBrush,
                _ => MutedBrush,
            };
            Cell(row, 0, T(MetricLabel(metric.Id)));
            Cell(row, 1, Value(metric.B));
            Cell(row, 2, Value(metric.A));
            Cell(row, 3, change, brush);
            ++row;
        }
    }

    private static string MetricLabel(string id) => id switch
    {
        "avg_fps" => "Launcher_PerfAverageFps",
        "low1_fps" => "Launcher_PerfLow1",
        "low01_fps" => "Launcher_PerfLow01",
        "stutters_per_min" => "Launcher_PerfStuttersPerMin",
        _ => "Launcher_PerfPacing",
    };

    private static string Signed(double? value, bool percent)
    {
        if (value is not double v) return "—";
        string sign = v > 0 ? "+" : v < 0 ? "−" : "";
        return percent
            ? sign + Math.Abs(v * 100).ToString("0", CultureInfo.InvariantCulture) + "%"
            : sign + Math.Abs(v).ToString("0.0", CultureInfo.InvariantCulture);
    }

    private void FillDifferences(PerfComparison comparison)
    {
        SettingsDiffTitle.Text = comparison.SameSettings
            ? T("Launcher_PerfNoSettingsDiffer")
            : T("Launcher_PerfSettingsDiffer", comparison.Differences.Count);
        const int shown = 40;
        foreach (SettingDifference difference in comparison.Differences.Take(shown))
        {
            SettingsDiffList.Children.Add(new TextBlock
            {
                Text = T("Launcher_PerfSettingChange", difference.Key, NotSet(difference.A), NotSet(difference.B)),
                FontSize = 12,
                FontFamily = new FontFamily("Consolas,Menlo,DejaVu Sans Mono,monospace"),
                TextWrapping = TextWrapping.Wrap,
            });
        }
        if (comparison.Differences.Count > shown)
            SettingsDiffList.Children.Add(new TextBlock
            {
                Text = T("Launcher_PerfMoreSettings", comparison.Differences.Count - shown),
                FontSize = 12, Foreground = MutedBrush,
            });
    }

    private static string NotSet(string? value) => value ?? T("Launcher_PerfNotSet");

    // ---- Actions ----

    private void PinClicked(object? sender, RoutedEventArgs e)
    {
        if (_current is null) return;
        try
        {
            PerfHistory.SetPinned(_current, !_current.Pinned);
        }
        catch (Exception exception) when (exception is IOException or UnauthorizedAccessException)
        {
            MsgBox.Show(this, exception.Message, T("Launcher_PerfWindowTitle"));
            return;
        }
        PinButton.Content = T(_current.Pinned ? "Launcher_PerfUnpin" : "Launcher_PerfPin");
        if (SessionList.SelectedItem is ListBoxItem item) item.Content = SessionRow(_current);
    }

    private async void DeleteClicked(object? sender, RoutedEventArgs e)
    {
        if (_current is null) return;
        PerfSessionInfo session = _current;
        bool sure = await MsgBox.ConfirmAsync(this, T("Launcher_PerfDeleteConfirm", When(session)),
            T("Launcher_PerfDelete"), T("Launcher_PerfDelete"), T("Launcher_Cancel"));
        if (!sure) return;
        int index = _sessions.IndexOf(session);
        try
        {
            PerfHistory.Delete(_sessionsFolder, session);
        }
        catch (Exception exception) when (exception is IOException or UnauthorizedAccessException
                                              or InvalidOperationException)
        {
            MsgBox.Show(this, exception.Message, T("Launcher_PerfDelete"));
            return;
        }
        _framesCache.Remove(session.Name);
        if (_other == session) _other = null;
        string? next = index + 1 < _sessions.Count ? _sessions[index + 1].Name
            : index > 0 ? _sessions[index - 1].Name : null;
        await ReloadAsync(next);
    }

    private async void OpenFolderClicked(object? sender, RoutedEventArgs e)
    {
        string folder = _current is not null && Directory.Exists(_current.Folder) ? _current.Folder : _sessionsFolder;
        if (!Directory.Exists(folder)) return;
        await Launcher.LaunchDirectoryInfoAsync(new DirectoryInfo(folder));
    }

    private async void CopySummaryClicked(object? sender, RoutedEventArgs e)
    {
        if (_current is null || _currentSummary is null || Clipboard is null) return;
        await Clipboard.SetTextAsync(PerfHistory.SummaryMarkdown(_current, _currentSummary));
        ActionText.Text = T("Launcher_PerfCopied");
        ActionText.IsVisible = true;
    }

    private async void ExportClicked(object? sender, RoutedEventArgs e)
    {
        if (_current is null) return;
        PerfSessionInfo session = _current;
        IStorageFile? file = await StorageProvider.SaveFilePickerAsync(new FilePickerSaveOptions
        {
            Title = T("Launcher_PerfExport"),
            SuggestedFileName = "fable2-performance-" + session.Name + ".zip",
            DefaultExtension = "zip",
            FileTypeChoices = [new FilePickerFileType(T("Launcher_PerfZipFiles")) { Patterns = ["*.zip"] }],
        });
        string? path = file?.TryGetLocalPath();
        if (path is null) return;
        try
        {
            string? log = PerfHistory.FindLog(_logsFolder, session);
            await Task.Run(() => PerfHistory.Export(session, log, path, PerfHistory.LocalNames()));
            ActionText.Text = T(log is null ? "Launcher_PerfExportedNoLog" : "Launcher_PerfExported", Path.GetFileName(path));
            ActionText.IsVisible = true;
        }
        catch (Exception exception) when (exception is IOException or UnauthorizedAccessException)
        {
            MsgBox.Show(this, exception.Message, T("Launcher_PerfExport"));
        }
    }
}
