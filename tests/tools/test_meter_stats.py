"""Check the fable2_meter.log summariser with made-up logs, without a running game."""
import importlib.util
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parents[2]
spec = importlib.util.spec_from_file_location("meter_stats", ROOT / "tools/meter_stats.py")
meter_stats = importlib.util.module_from_spec(spec)
spec.loader.exec_module(meter_stats)

SPEED = 0.09  # units per ms
FRAME_US = 16_667


def frame(t, shown, ideal, sm=1, mode="s", skip="-", speed=SPEED, new_steps=0, handle="000002D2", same=1):
    """An F line as src/gui/job_meter_host.h writes it."""
    return (f"F t={t} tid=1 sm={sm} mode={mode} skip={skip} i=0 new_steps={new_steps} shown={shown:.3f} "
            f"ideal={ideal:.3f} step_age_us=0 step_pos=0.000 speed={speed:.5f} handle={handle} "
            f"last_blend=1.000 prev_eq_cur={same}")


def even_frames(n, start=20.0, sm=1, t0=1_000_000):
    """n frames of a dot drawn exactly where it is, from `start` upwards."""
    lines = []
    for k in range(n):
        pos = start + SPEED * k * FRAME_US / 1000.0
        lines.append(frame(t0 + k * FRAME_US, pos, pos, sm=sm))
    return lines


def stepped_frames(n, start=20.0, sm=0, t0=1_000_000):
    """n frames of a dot that only moves every second frame (game updates at half the frame rate)."""
    lines = []
    for k in range(n):
        ideal = start + SPEED * k * FRAME_US / 1000.0
        shown = start + SPEED * (k - k % 2) * FRAME_US / 1000.0
        lines.append(frame(t0 + k * FRAME_US, shown, ideal, sm=sm, mode="g" if k % 2 == 0 else "h"))
    return lines


def analyse(lines):
    records = meter_stats.read_log(lines)
    records.sort(key=lambda r: r.t)
    return meter_stats.analyse(records)


def describe_parse_line():
    def test_should_read_the_kind_time_and_fields():
        r = meter_stats.parse_line("F t=42 sm=1 mode=s shown=3.500")

        assert (r.kind, r.t, r.fields["mode"], r.fields["shown"]) == ("F", 42, "s", "3.500")

    def test_should_keep_words_without_a_value_as_text():
        r = meter_stats.parse_line("N t=7 smooth on (F8)")

        assert r.text == "smooth on (F8)"

    def test_should_skip_blank_comment_and_timeless_lines():
        assert [meter_stats.parse_line(x) for x in ("", "# x", "F sm=1", "F t=abc")] == [None] * 4


def describe_motion():
    def test_should_score_an_even_dot_as_smooth():
        seg = analyse(even_frames(30))["segments"][0]

        assert seg["cv"] == pytest.approx(0.0, abs=1e-3)
        assert (seg["holds"], seg["back_steps"]) == (0, 0)
        assert seg["ratio_mean"] == pytest.approx(1.0, abs=1e-3)

    def test_should_count_holds_when_the_dot_moves_every_second_frame():
        seg = analyse(stepped_frames(30))["segments"][0]

        assert seg["holds"] == pytest.approx(seg["moving_frames"] / 2, abs=1)
        assert seg["cv"] > 0.9

    def test_should_count_a_backwards_frame():
        lines = even_frames(10)
        lines[5] = frame(1_000_000 + 5 * FRAME_US, 20.0, 20.0 + SPEED * 5 * FRAME_US / 1000.0)

        assert analyse(lines)["segments"][0]["back_steps"] == 1

    def test_should_skip_frames_next_to_an_end():
        lines = [frame(1_000_000 + k * FRAME_US, 99.5, 99.5) for k in range(5)]

        assert analyse(lines)["segments"][0]["moving_frames"] == 0

    def test_should_skip_frames_across_a_bounce():
        lines = [frame(1_000_000, 50.0, 50.0), frame(1_000_000 + FRAME_US, 51.5, 51.5, speed=-SPEED)]

        assert analyse(lines)["segments"][0]["moving_frames"] == 0

    def test_should_report_a_dot_drawn_behind_as_negative_lead():
        seg = analyse(stepped_frames(30))["segments"][0]

        assert seg["lead_mean"] < 0


def describe_render_object():
    def test_should_count_frames_whose_object_holds_two_transforms():
        lines = [frame(1_000_000 + k * FRAME_US, 20.0 + k, 20.0 + k, same=k % 2) for k in range(10)]

        seg = analyse(lines)["segments"][0]

        assert (seg["prev_ne_cur"], seg["prev_known"]) == (5, 10)

    def test_should_count_frames_drawn_as_a_mix():
        lines = [frame(1_000_000 + k * FRAME_US, 20.0 + k, 20.0 + k).replace("last_blend=1.000", f"last_blend={b}")
                 for k, b in enumerate(["1.000", "0.400", "0.000", "-1.000"])]

        seg = analyse(lines)["segments"][0]

        assert (seg["mixed"], seg["blend_known"]) == (1, 3)

    def test_should_not_count_frames_without_the_field():
        lines = [line.replace(" last_blend=1.000 prev_eq_cur=1", "") for line in even_frames(5)]

        assert analyse(lines)["segments"][0]["prev_known"] == 0


def describe_segments():
    def test_should_split_where_the_smooth_dot_is_switched():
        lines = even_frames(10, sm=1) + even_frames(10, sm=0, t0=2_000_000)

        segs = analyse(lines)["segments"]

        assert [s["smooth"] for s in segs] == [True, False]


def judge(t, shown):
    """A J line from the job judge."""
    return (f"J t={t} tid=1 caller=824F1B28(job) edge=press reason=used hit=1 stored=40.000 "
            f"judged=41.000 last_shown={shown:.3f} samples_live=1")


def describe_hit_strips():
    def test_should_flag_a_dot_that_moves_after_the_judgement():
        lines = even_frames(10, start=40.0)
        t_judge = 1_000_000 + 9 * FRAME_US + 1000
        lines.append(judge(t_judge, 41.0))
        lines.append(frame(t_judge + FRAME_US, 39.0, -1.0, mode="g", new_steps=1))
        lines.append(f"H t={t_judge + 45_000} tid=1 em=1 dot_handle=000002D2->FFFFFFFF")

        hit = analyse(lines)["hits"][0]

        assert hit["moved_after_judge"] > 1.0
        assert hit["removed_after_ms"] == pytest.approx(45.0)

    def test_should_not_flag_a_dot_that_holds_after_the_judgement():
        lines = even_frames(10, start=40.0)
        last = 40.0 + SPEED * 9 * FRAME_US / 1000.0
        t_judge = 1_000_000 + 9 * FRAME_US + 1000
        lines.append(judge(t_judge, last))
        lines.append(frame(t_judge + FRAME_US, last, -1.0, mode="h", skip="g"))

        assert analyse(lines)["hits"][0]["moved_after_judge"] == pytest.approx(0.0, abs=1e-3)

    def test_should_ignore_expression_judgements():
        lines = even_frames(5) + ["J t=1100000 tid=1 caller=824F1A14(expression) hit=1"]

        assert analyse(lines)["hits"] == []


def describe_main():
    def test_should_explain_a_log_without_frame_records(tmp_path, capsys):
        log = tmp_path / "fable2_meter.log"
        log.write_text("S t=1 tid=1 pos=0.000->2.000 speed=0.07250\n")

        assert meter_stats.main([str(log)]) == 0
        assert "no per-frame data" in capsys.readouterr().out

    def test_should_fail_on_a_missing_file(tmp_path, capsys):
        assert meter_stats.main([str(tmp_path / "missing.log")]) == 1
