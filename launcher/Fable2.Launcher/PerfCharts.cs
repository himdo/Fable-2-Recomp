// PerfCharts.cs - the two charts of the performance window, drawn straight
// onto Avalonia's DrawingContext (no chart package: the launcher pins
// Avalonia 11.3.2, and these need little).
//
//   FrameTimeChart   every frame of a session over time. Each pixel column
//                    shows the shortest and longest frame in it, so a single
//                    hitch stays visible however long the session. Loading
//                    screens and menus are shaded; frames longer than the
//                    axis (loads) are cut at the top.
//   PercentileChart  how long the slowest frames took: from the slowest half
//                    down to the slowest 0.1%, on a log scale. One line per
//                    session, so two sessions can be laid over each other.
using System.Globalization;
using Avalonia;
using Avalonia.Controls;
using Avalonia.Media;

namespace Fable2Launcher;

internal static class ChartStyle
{
    public static readonly IBrush Background = new SolidColorBrush(Color.Parse("#66101819"));
    public static readonly IBrush Grid = new SolidColorBrush(Color.Parse("#335E706A"));
    public static readonly IBrush Label = new SolidColorBrush(Color.Parse("#FF9DA8A3"));
    public static readonly IBrush Loading = new SolidColorBrush(Color.Parse("#22FFFFFF"));
    public static readonly IBrush Menu = new SolidColorBrush(Color.Parse("#223FA0BF"));
    public static readonly IBrush SessionA = new SolidColorBrush(Color.Parse("#FFE0B55A"));
    public static readonly IBrush SessionB = new SolidColorBrush(Color.Parse("#FF6FC3E0"));
    public static readonly IPen GridPen = new Pen(Grid, 1);

    public static FormattedText Text(string text) =>
        new(text, CultureInfo.CurrentCulture, FlowDirection.LeftToRight, Typeface.Default, 11, Label);

    /// <summary>The top of a frame-time axis: a round number above the frames worth seeing.</summary>
    public static double AxisMax(double ms) => Math.Clamp(Math.Ceiling(ms / 10.0) * 10.0, 40.0, 250.0);

    /// <summary>Gridlines at the frame times of familiar frame rates, labelled with both.</summary>
    public static void FrameTimeGrid(DrawingContext context, Rect plot, double maxMs)
    {
        foreach (double fps in new[] { 60.0, 30.0, 20.0, 10.0, 5.0 })
        {
            double ms = 1000.0 / fps;
            if (ms > maxMs) continue;
            double y = plot.Bottom - ms / maxMs * plot.Height;
            context.DrawLine(GridPen, new Point(plot.Left, y), new Point(plot.Right, y));
            FormattedText label = Text(PerfHistory.Text("Launcher_PerfChartFps",
                fps.ToString("0", CultureInfo.InvariantCulture), ms.ToString("0", CultureInfo.InvariantCulture)));
            context.DrawText(label, new Point(plot.Left + 4, y - label.Height));
        }
    }
}

/// <summary>Every frame of one session over time.</summary>
public sealed class FrameTimeChart : Control
{
    private PerfFrames? _frames;

    public PerfFrames? Frames
    {
        get => _frames;
        set
        {
            _frames = value;
            InvalidateVisual();
        }
    }

    public override void Render(DrawingContext context)
    {
        var bounds = new Rect(Bounds.Size);
        context.FillRectangle(ChartStyle.Background, bounds, 6);
        var plot = new Rect(bounds.Left + 8, bounds.Top + 8, Math.Max(1, bounds.Width - 16), Math.Max(1, bounds.Height - 30));
        PerfFrames? frames = _frames;
        if (frames is null || frames.Count == 0) return;

        double end = Math.Max(frames.TMs[^1], 1.0);
        double[] sorted = (double[])frames.FrameMs.Clone();
        Array.Sort(sorted);
        // Scaled to the slowest 1% of the frames: longer hitches (a load) run off the
        // top rather than squashing everything else into a line at the bottom.
        double maxMs = ChartStyle.AxisMax(PerfMetrics.PercentileSorted(sorted, 0.99) * 1.5);
        double X(double tMs) => plot.Left + tMs / end * plot.Width;

        // Shade the stretches that aren't gameplay: grey for the front end and
        // loading, blue for menus and photo mode.
        int runStart = 0;
        for (int i = 1; i <= frames.Count; ++i)
        {
            if (i < frames.Count && frames.State[i] == frames.State[runStart]) continue;
            char state = frames.State[runStart];
            if (state != 'G')
            {
                double from = runStart == 0 ? 0 : frames.TMs[runStart - 1];
                var band = new Rect(X(from), plot.Top, Math.Max(1, X(frames.TMs[i - 1]) - X(from)), plot.Height);
                context.FillRectangle(state == 'O' ? ChartStyle.Loading : ChartStyle.Menu, band);
            }
            runStart = i;
        }
        ChartStyle.FrameTimeGrid(context, plot, maxMs);

        // One vertical stroke per pixel column, from its shortest to its longest frame.
        var pen = new Pen(ChartStyle.SessionA, 1);
        int columns = Math.Max(1, (int)plot.Width);
        double[] low = new double[columns], high = new double[columns];
        Array.Fill(low, double.MaxValue);
        Array.Fill(high, -1);
        for (int i = 0; i < frames.Count; ++i)
        {
            int column = Math.Clamp((int)(frames.TMs[i] / end * (columns - 1)), 0, columns - 1);
            low[column] = Math.Min(low[column], frames.FrameMs[i]);
            high[column] = Math.Max(high[column], frames.FrameMs[i]);
        }
        double Y(double ms) => plot.Bottom - Math.Min(ms, maxMs) / maxMs * plot.Height;
        for (int column = 0; column < columns; ++column)
        {
            if (high[column] < 0) continue;
            double x = plot.Left + column + 0.5;
            double top = Y(high[column]), bottom = Y(low[column]);
            context.DrawLine(pen, new Point(x, Math.Min(top, bottom - 1)), new Point(x, bottom));
        }

        FormattedText startLabel = ChartStyle.Text(PerfHistory.Duration(0));
        FormattedText endLabel = ChartStyle.Text(PerfHistory.Duration(end / 1000.0));
        context.DrawText(startLabel, new Point(plot.Left, plot.Bottom + 4));
        context.DrawText(endLabel, new Point(plot.Right - endLabel.Width, plot.Bottom + 4));
    }
}

/// <summary>The slowest frames of one or two sessions.</summary>
public sealed class PercentileChart : Control
{
    private readonly List<(IReadOnlyList<(double share, double ms)> curve, IBrush brush)> _series = new();

    public void SetSeries(IReadOnlyList<(double share, double ms)>? a, IReadOnlyList<(double share, double ms)>? b)
    {
        _series.Clear();
        if (a is { Count: > 1 }) _series.Add((a, ChartStyle.SessionA));
        if (b is { Count: > 1 }) _series.Add((b, ChartStyle.SessionB));
        InvalidateVisual();
    }

    public override void Render(DrawingContext context)
    {
        var bounds = new Rect(Bounds.Size);
        context.FillRectangle(ChartStyle.Background, bounds, 6);
        var plot = new Rect(bounds.Left + 8, bounds.Top + 8, Math.Max(1, bounds.Width - 16), Math.Max(1, bounds.Height - 30));
        if (_series.Count == 0) return;

        double maxMs = ChartStyle.AxisMax(_series.Max(s => s.curve.Max(p => p.ms)) * 1.15);
        double from = Math.Log10(0.5), to = Math.Log10(0.001);
        double X(double share) => plot.Left + (Math.Log10(share) - from) / (to - from) * plot.Width;
        double Y(double ms) => plot.Bottom - Math.Min(ms, maxMs) / maxMs * plot.Height;

        ChartStyle.FrameTimeGrid(context, plot, maxMs);
        foreach (double share in new[] { 0.5, 0.1, 0.01, 0.001 })
        {
            double x = X(share);
            context.DrawLine(ChartStyle.GridPen, new Point(x, plot.Top), new Point(x, plot.Bottom));
            FormattedText label = ChartStyle.Text((share * 100).ToString("0.#", CultureInfo.InvariantCulture) + "%");
            double left = Math.Clamp(x - label.Width / 2, plot.Left, plot.Right - label.Width);
            context.DrawText(label, new Point(left, plot.Bottom + 4));
        }

        foreach ((IReadOnlyList<(double share, double ms)> curve, IBrush brush) in _series)
        {
            var geometry = new StreamGeometry();
            using (StreamGeometryContext g = geometry.Open())
            {
                g.BeginFigure(new Point(X(curve[0].share), Y(curve[0].ms)), false);
                for (int i = 1; i < curve.Count; ++i) g.LineTo(new Point(X(curve[i].share), Y(curve[i].ms)));
                g.EndFigure(false);
            }
            context.DrawGeometry(null, new Pen(brush, 2), geometry);
        }
    }
}
