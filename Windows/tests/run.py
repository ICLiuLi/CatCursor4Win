"""Run Windows regression and performance checks without using the real user profile."""
import argparse
import ctypes as c
from ctypes import wintypes as w
from datetime import datetime, timezone
import hashlib
import json
import os
from pathlib import Path
import subprocess
from tempfile import TemporaryDirectory
from time import monotonic, sleep
import zipfile

from performance_report import environment, load_history, select_version, write_reports


kernel = c.WinDLL("kernel32", use_last_error=True)
kernel.CreateEventW.argtypes = [w.LPVOID, w.BOOL, w.BOOL, w.LPCWSTR]
kernel.CreateEventW.restype = w.HANDLE
kernel.GetCurrentProcess.restype = w.HANDLE
kernel.DuplicateHandle.argtypes = [w.HANDLE, w.HANDLE, w.HANDLE, w.LPHANDLE, w.DWORD, w.BOOL, w.DWORD]
kernel.SetHandleInformation.argtypes = [w.HANDLE, w.DWORD, w.DWORD]
kernel.CloseHandle.argtypes = [w.HANDLE]
kernel.GetProcessTimes.argtypes = [w.HANDLE, c.POINTER(w.FILETIME), c.POINTER(w.FILETIME),
                                   c.POINTER(w.FILETIME), c.POINTER(w.FILETIME)]


class MemoryCounters(c.Structure):
    _fields_ = [("size", w.DWORD), ("faults", w.DWORD)] + [
        (field, c.c_size_t) for field in (
            "peak_working_set", "working_set", "peak_paged", "paged", "peak_nonpaged",
            "nonpaged", "pagefile", "peak_pagefile", "private_bytes",
        )
    ]


psapi = c.WinDLL("psapi", use_last_error=True)
psapi.GetProcessMemoryInfo.argtypes = [w.HANDLE, c.POINTER(MemoryCounters), w.DWORD]


def stage_fixture(path, executable, marker):
    path.write_bytes(executable.read_bytes() + marker)


def check_packages(binaries, scratch):
    for name, entry in (("legacy", "CatCursor.exe"), ("meowse", "Meowse.exe")):
        package = scratch / f"{name}.zip"
        with zipfile.ZipFile(package, "w", compression=zipfile.ZIP_DEFLATED) as archive:
            archive.writestr(entry, b"packaging-fixture")
            archive.writestr("README.md", b"Fixture")
        checksum = hashlib.sha256(package.read_bytes()).hexdigest()
        (scratch / f"{name}.sha256").write_text(f"sha256:{checksum}", encoding="ascii")
    subprocess.run([binaries / "verify-updates.exe", scratch], check=True, timeout=30)


def check_install(binaries, scratch, name, flags=(), *, collision=False, fails=False,
                  existing=True, matches_source=True, wrong_old=False):
    case = scratch / name
    case.mkdir()
    destination = case / "install"
    destination.mkdir()
    launch_dir = destination if matches_source else case / "download"
    launch_dir.mkdir(exist_ok=True)
    portable = launch_dir / ("CatCursor.exe" if matches_source else "Downloaded.exe")
    target = destination / ("CatCursor.exe" if existing else "Meowse.exe")
    renamed = destination / "Meowse.exe"
    legacy, modern = (binaries / f"{product}-fixture.exe" for product in ("legacy", "meowse"))
    stage_fixture(portable, legacy, b"launch source")
    if existing:
        if wrong_old:
            target.write_bytes(b"unrelated")
        elif target != portable:
            stage_fixture(target, legacy, b"prior installation")
    before = target.read_bytes() if existing else b""
    if collision:
        renamed.write_bytes(b"do not overwrite")
    stage = destination / (target.name + ".update-101-1.exe")
    stage_fixture(stage, modern, b"new executable")
    if fails and not wrong_old:
        (destination / "fail-ready.txt").write_text("Deliberately fail initialization", encoding="utf-8")

    parent = subprocess.Popen([portable, "--test-parent"], creationflags=subprocess.CREATE_NO_WINDOW)
    parent_handle = w.HANDLE()
    guard = None
    try:
        self_process = kernel.GetCurrentProcess()
        assert kernel.DuplicateHandle(self_process, int(parent._handle), self_process,
                                      c.byref(parent_handle), 0, True, 2)
        guard = kernel.CreateEventW(None, True, True, None)
        assert guard and kernel.SetHandleInformation(guard, 1, 1)
        startup = subprocess.STARTUPINFO(lpAttributeList={"handle_list": [parent_handle.value, guard]})
        result = subprocess.run(
            [binaries / "fixture-installer.exe", target, stage, str(parent_handle.value), str(guard), *flags],
            startupinfo=startup, close_fds=True, creationflags=subprocess.CREATE_NO_WINDOW, timeout=20,
        )
    finally:
        if parent_handle.value:
            kernel.CloseHandle(parent_handle)
        if guard:
            kernel.CloseHandle(guard)
        parent.wait(timeout=5)

    assert not stage.exists(), name
    assert not list(destination.glob("*.bak")), name
    if fails:
        assert result.returncode == 1, name
        if existing:
            assert target.read_bytes() == before, name
            assert not renamed.exists(), name
        else:
            assert not target.exists(), name
        restore_dir = launch_dir if "--create-target" in flags or wrong_old else destination
        timeout = monotonic() + 3
        while not (restore_dir / "rollback.txt").exists() and monotonic() < timeout:
            sleep(.025)
        assert (restore_dir / "rollback.txt").read_text() == "old restarted", name
    else:
        assert result.returncode == 0, name
        marker = (destination / "ready.txt").read_text().splitlines()
        if "--rename-meowse" in flags and not collision:
            assert renamed.read_bytes().endswith(b"new executable") and not target.exists(), name
            assert marker[:2] == ["renamed", "old exists"], name
        else:
            assert target.read_bytes().endswith(b"new executable") and marker[0] == "in-place", name
            if collision:
                assert renamed.read_bytes() == b"do not overwrite", name
        assert ("startup" in marker) == ("--enable-startup" in flags), name
        assert ("remember" in marker) == ("--remember-installation" in flags), name
    if portable != target:
        assert portable.read_bytes().endswith(b"launch source"), name
    print(f"{name} passed", flush=True)


def check_installer(binaries, scratch):
    check_install(binaries, scratch, "regular-update")
    check_install(binaries, scratch, "regular-update-rolls-back", fails=True)
    check_install(binaries, scratch, "repository-migration", ("--rename-meowse",))
    check_install(binaries, scratch, "renaming-collision", ("--rename-meowse",), collision=True)
    check_install(binaries, scratch, "renaming-rolls-back", ("--rename-meowse",), fails=True)
    check_install(binaries, scratch, "install-from-portable",
                  ("--local-target", "--create-target", "--enable-startup"), existing=False, matches_source=False)
    check_install(binaries, scratch, "install-rolls-back",
                  ("--local-target", "--create-target", "--enable-startup"),
                  existing=False, matches_source=False, fails=True)
    check_install(binaries, scratch, "save-portable",
                  ("--local-target", "--create-target"), existing=False, matches_source=False)
    check_install(binaries, scratch, "new-portable-file-does-not-overwrite",
                  ("--local-target", "--create-target"), matches_source=False, fails=True)
    check_install(binaries, scratch, "downloaded-package-replaces-legacy",
                  ("--local-target", "--rename-meowse", "--remember-installation"), matches_source=False)
    check_install(binaries, scratch, "downloaded-package-rejects-unrelated-exe",
                  ("--local-target",), matches_source=False, fails=True, wrong_old=True)


def check_release_archives(directory):
    for name in ("CatCursor", "Meowse"):
        for suffix in ("", "-Full"):
            path = directory / f"{name}-Windows-x64{suffix}.zip"
            with zipfile.ZipFile(path) as package, path.open("rb") as stream:
                assert package.namelist()[0] == f"{name}.exe", path
                first = package.infolist()[0]
                assert first.file_size > 0 and not first.flag_bits & 9, path
                assert first.compress_type in (zipfile.ZIP_STORED, zipfile.ZIP_DEFLATED), path
                assert stream.read(4) == b"PK\x03\x04", path
    print("Release ZIP entry order and streaming extraction compatibility passed", flush=True)


def process_cpu(process):
    created, exited, kernel_time, user_time = (w.FILETIME() for _ in range(4))
    if not kernel.GetProcessTimes(int(process._handle), c.byref(created), c.byref(exited),
                                  c.byref(kernel_time), c.byref(user_time)):
        raise c.WinError(c.get_last_error())
    return sum((time.dwHighDateTime << 32) + time.dwLowDateTime for time in (kernel_time, user_time)) / 10_000_000


def benchmark(executable, edition, hz, directory, allow_legacy=False):
    directory.mkdir()
    profile = directory / "profile"
    profile.mkdir()
    env = dict(os.environ, LOCALAPPDATA=str(profile))
    with subprocess.Popen([executable, "--benchmark", str(hz)],
                          cwd=directory, env=env, creationflags=subprocess.CREATE_NO_WINDOW) as process:
        peak_private = peak_working = 0
        timeout = monotonic() + 35
        while process.poll() is None:
            if monotonic() > timeout:
                process.kill()
                raise TimeoutError(f"{edition} at {hz} FPS")
            counters = MemoryCounters()
            counters.size = c.sizeof(counters)
            if psapi.GetProcessMemoryInfo(int(process._handle), c.byref(counters), counters.size):
                peak_private = max(peak_private, counters.private_bytes)
                peak_working = max(peak_working, counters.peak_working_set)
            sleep(.1)
        if process.returncode:
            raise subprocess.CalledProcessError(process.returncode, process.args)
        cpu_seconds = process_cpu(process)
    fields = (directory / "benchmark.txt").read_text(encoding="utf-8").split()
    result = dict(zip(fields[::2], map(float, fields[1::2])))
    assert result["target_hz"] == hz and result["fps"] >= hz * .6, result
    assert result["minimum_interval_ms"] >= 1000 / hz - .01, result
    if not allow_legacy or "active_samples" in result:
        assert result["active_samples"] > 0, result
        assert 0 < result["active_p95_ms"] <= result["active_maximum_ms"], result
    result.update(edition=edition, cpu_seconds=cpu_seconds, peak_private_bytes=peak_private,
                  peak_working_set_bytes=peak_working, exe_bytes=executable.stat().st_size)
    print(json.dumps(result), flush=True)
    return result


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--binaries", type=Path, required=True)
    parser.add_argument("--base", type=Path, required=True)
    parser.add_argument("--full", type=Path, required=True)
    parser.add_argument("--reports", type=Path, required=True)
    parser.add_argument("--release-dir", type=Path)
    parser.add_argument("--skip-benchmark", action="store_true")
    parser.add_argument("--benchmark-only", action="store_true")
    parser.add_argument("--record-performance", action="store_true")
    parser.add_argument("--performance-version")
    parser.add_argument("--build-version")
    parser.add_argument("--release-performance", action="store_true")
    parser.add_argument("--toolchain", default="未记录")
    arguments = parser.parse_args()
    if arguments.skip_benchmark and (arguments.benchmark_only or arguments.record_performance):
        parser.error("--skip-benchmark cannot be combined with performance recording or --benchmark-only")
    if arguments.release_performance and not arguments.record_performance:
        parser.error("--release-performance requires --record-performance")
    if not arguments.skip_benchmark:
        history = load_history()
        try:
            version = select_version(history, arguments.build_version, arguments.performance_version,
                                     arguments.release_performance)
        except ValueError as error:
            parser.error(str(error))
    binaries = arguments.binaries.resolve()
    reports = arguments.reports.resolve()
    reports.mkdir(parents=True, exist_ok=True)
    if arguments.release_dir:
        check_release_archives(arguments.release_dir)
    with TemporaryDirectory(prefix="windows-test-", dir=reports) as temporary:
        scratch = Path(temporary)
        if not arguments.benchmark_only:
            check_packages(binaries, scratch)
            check_installer(binaries, scratch)
        results = []
        for edition, directory in (("base", arguments.base.resolve()), ("full", arguments.full.resolve())):
            if not arguments.benchmark_only:
                env = dict(os.environ, MEOWSE_TEST_FIXTURES=str(binaries))
                subprocess.run([directory / "verify-runtime.exe"], cwd=directory, env=env, check=True, timeout=40)
            if not arguments.skip_benchmark:
                for hz in (60, 120):
                    results.append(benchmark(directory / "CatCursor.exe", edition, hz,
                                             scratch / f"{edition}-{hz}", allow_legacy=arguments.benchmark_only))
        if not arguments.skip_benchmark:
            (reports / "performance.json").write_text(json.dumps(results, indent=2) + "\n", encoding="utf-8")
            run = {"version": version, "local": not arguments.release_performance,
                   "build_version": arguments.build_version or version,
                   "date": datetime.now(timezone.utc).date().isoformat(),
                   "environment": environment(arguments.toolchain), "results": results}
            write_reports(reports, run, arguments.record_performance, history)


if __name__ == "__main__":
    main()
