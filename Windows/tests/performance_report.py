from collections import Counter
import json
from pathlib import Path
import platform
import re
from shutil import copytree
import winreg


ROOT = Path(__file__).resolve().parents[2]
HISTORY = Path(__file__).with_name("performance-history.json")
VERSION = r"v?([0-9]+)\.([0-9]+)\.([0-9]+)"
EDITION_NAMES = {"base": "精简版", "full": "扩展版"}
MIB = 1024 ** 2
# Each tolerance is the greater of the absolute and relative limits.
METRICS = (
    ("平均 FPS", .5, .01, 1),
    ("P95 帧间隔（ms）", .5, .05, -1),
    ("最长帧间隔（ms）", 2, .15, -1),
    ("CPU（%）", 1, .1, -1),
    ("私有内存（MiB）", 1, .05, -1),
    ("工作集（MiB）", 1, .05, -1),
    ("EXE（MiB）", 1, .0, -1),
)
COLORS = {2: ("improved-strong", "明显改善"), 1: ("improved", "改善"), 0: ("normal", "常规波动"),
          -1: ("regressed", "退步"), -2: ("regressed-strong", "明显退步")}


def version_key(value):
    match = re.fullmatch(VERSION, value)
    if not match:
        raise ValueError(f"Invalid performance version: {value}")
    return tuple(map(int, match.groups()))


def select_version(history, build_version, requested=None, release=False):
    build = version_key(build_version) if build_version else None
    if requested:
        version = version_key(requested)
    elif release:
        version = build
    else:
        published = [version_key(run["version"]) for run in history if not run.get("local")]
        if published:
            major, minor, patch = max(published)
            version = (major, minor, patch + 1)
        else:
            version = build
    if version is None:
        raise ValueError("Supply a build or performance version")
    if release and build and version != build:
        raise ValueError("Release performance version must match the executable file version")
    return "v" + ".".join(map(str, version))


def load_history():
    return json.loads(HISTORY.read_text(encoding="utf-8"))


def environment(toolchain):
    with winreg.OpenKey(winreg.HKEY_LOCAL_MACHINE,
                        r"HARDWARE\DESCRIPTION\System\CentralProcessor\0") as key:
        cpu, _ = winreg.QueryValueEx(key, "ProcessorNameString")
    return {"cpu": cpu.strip(), "windows": platform.version(), "toolchain": toolchain}


def metrics(row):
    if row is None:
        return (None,) * len(METRICS)
    return (row["fps"], row.get("active_p95_ms"), row.get("active_maximum_ms"),
            100 * row["cpu_seconds"] / row["seconds"], row["peak_private_bytes"] / MIB,
            row["peak_working_set_bytes"] / MIB, row["exe_bytes"] / MIB)


def grade(old, new, metric):
    _, absolute, relative, direction = metric
    tolerance = max(absolute, abs(old) * relative)
    change = (new - old) * direction
    if abs(change) <= tolerance:
        return 0
    strength = 2 if abs(change) > 2 * tolerance else 1
    return strength if change > 0 else -strength


def swatch(level, colors):
    filename, label = COLORS[level]
    return f"![{label}]({colors}/{filename}.svg)"


def number(value):
    return "—" if value is None else f"{value:.1f}"


def comparison_cell(old, new, metric, comparable, counts, colors):
    cell = f"{number(old)} → {number(new)}"
    if comparable and old is not None and new is not None:
        level = grade(old, new, metric)
        counts[level] += 1
        delta = round(new - old, 1)
        change = f"{delta:+.1f}" if delta else "0.0"
        cell += f"<br>{swatch(level, colors)} {change}"
    return cell


def rows_by_mode(run):
    return {(row["edition"], int(row["target_hz"])): row for row in run["results"]}


def version_label(run):
    return run["version"] + ("（本地）" if run.get("local") else "")


def render(latest, history, *, colors="Windows/tests/performance-colors",
           history_link="Windows/tests/performance-history.json"):
    previous = max((run for run in history if not run.get("local")
                    and version_key(run["version"]) < version_key(latest["version"])),
                   key=lambda run: version_key(run["version"]), default=None)
    comparable = previous is not None and all(latest["environment"][field] == previous["environment"][field]
                                              for field in ("cpu", "windows"))
    counts = Counter()
    columns = " | ".join(metric[0] for metric in METRICS)
    table = [f"| 包型 | 档位 | {columns} |", "| --- | ---:" + " | ---:" * len(METRICS) + " |"]
    current_rows = rows_by_mode(latest)
    old_rows = rows_by_mode(previous) if previous else {}
    for edition, hz in sorted(current_rows.keys() | old_rows.keys()):
        new = metrics(current_rows.get((edition, hz)))
        if previous:
            old = metrics(old_rows.get((edition, hz)))
            cells = [comparison_cell(before, after, metric, comparable, counts, colors)
                     for before, after, metric in zip(old, new, METRICS)]
        else:
            cells = list(map(number, new))
        table.append(f"| {EDITION_NAMES[edition]} | {hz} FPS | " + " | ".join(cells) + " |")

    lines = ["# Windows 性能报告", "", "## 总结", ""]
    label = version_label(latest)
    if previous is None:
        lines.append(f"**{label}** 已记录实测数据，首份报告暂无上一版基准。")
    elif not comparable:
        lines.append(f"**{label} 对比 {version_label(previous)}**。两次测试的 CPU 型号或 Windows 版本不同，表中仅列实测值。")
    else:
        improved = counts[1] + counts[2]
        regressed = counts[-1] + counts[-2]
        lines.append(f"**{label} 对比 {version_label(previous)}**。"
                     f"{improved} 项改善，{counts[0]} 项在常规波动范围内，{regressed} 项退步。")
        if latest["environment"]["toolchain"] != previous["environment"]["toolchain"]:
            lines.append("构建来源不同，差值包含构建工具可能带来的影响。")
    fps_results = []
    for hz in sorted({hz for _, hz in current_rows}):
        measured = sorted({round(row["fps"], 1) for (_, target), row in current_rows.items() if hz == target})
        value = number(measured[0]) if len(measured) == 1 else f"{number(measured[0])}–{number(measured[-1])}"
        fps_results.append(f"{hz} FPS 档实测 {value} FPS")
    lines += ["", "，".join(fps_results) + "。"]
    lines += ["", "## 指标对比", ""]
    if previous:
        lines += ["每格从左到右为上一版、本次和变化量。差值按原始精度计算，表中保留一位小数。"
                  "CPU 变化以百分点计。`—` 表示该次测试无此数据。", ""]
    if comparable:
        legend = [f'<img src="{colors}/{filename}.svg" width="10" height="10" alt="">&nbsp;{label}'
                  for filename, label in COLORS.values()]
        lines += ["<sub>" + "&emsp;&emsp;".join(legend) + "</sub>", ""]
    lines += table + ["", "## 测试口径", "",
                      "每档模拟约 10 秒的移动、拖动和翻滚。CPU 以一个逻辑核心为 100%，内存为峰值。"
                      "P95 表示 95% 的活跃帧间隔在此值以内，休息时的刷新行为由回归测试覆盖。", "",
                      "常规波动取绝对值和相对值中较宽的一档。FPS 为 0.5 帧或 1%，P95 为 0.5 ms 或 5%，"
                      "最长帧间隔为 2 ms 或 15%，CPU 为 1 个百分点或 10%，两项内存均为 1 MiB 或 5%，"
                      "EXE 体积为 1 MiB。超过两倍阈值使用深色。", "",
                      "| 版本 | 测试日期（UTC） | CPU | Windows | 构建来源 | EXE 版本 |",
                      "| --- | --- | --- | --- | --- | --- |"]
    for run in (latest, previous) if previous else (latest,):
        env = run["environment"]
        lines.append(f"| {version_label(run)} | {run['date']} | {env['cpu']} | {env['windows']} | "
                     f"{env['toolchain']} | {run.get('build_version', run['version'])} |")
    lines += ["", f"[各版本原始测试数据]({history_link})", ""]
    return "\n".join(lines)


def write_reports(reports, run, record, history):
    copytree(Path(__file__).with_name("performance-colors"), reports / "performance-colors", dirs_exist_ok=True)
    history_link = Path(HISTORY).relative_to(ROOT).as_posix()
    (reports / "performance.md").write_text(
        render(run, history, colors="performance-colors", history_link=f"../../{history_link}"),
        encoding="utf-8", newline="\n")
    if record:
        history = [old for old in history if (old["version"], bool(old.get("local"))) != (run["version"], run["local"])]
        history.append(run)
        history.sort(key=lambda entry: (version_key(entry["version"]), not entry.get("local")), reverse=True)
        HISTORY.write_text(json.dumps(history, ensure_ascii=False, indent=2) + "\n", encoding="utf-8", newline="\n")
        (ROOT / "PERFORMANCE.md").write_text(render(history[0], history), encoding="utf-8", newline="\n")
