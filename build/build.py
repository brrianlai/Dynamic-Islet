"""Stitches mod/ and src/ into the single .wh.cpp file Windhawk loads.

    python build/build.py            write dist/dynamic-islet.wh.cpp
    python build/build.py --testing  also write dist/dynamic-islet-testing.wh.cpp, with a menu that sets off each alert
    python build/build.py --check    also build it with Windhawk's own clang, for x86, x64 and ARM64
    python build/build.py --install  also install it in Windhawk, over the one there. Built without optimization, so it is quick to
                                     compile and slower to run: to judge an animation, compile dist/ in Windhawk instead.
                                     With --testing it installs the test build
    python build/build.py --verify   fail if the committed dist file is out of date
    python build/build.py --test     build and run the unit tests in tests/ (--quick: only those that need no screen,
                                     --x86: as 32-bit programs). Names after it (--test clicks loop) run only those
    python build/build.py --shots    draw the pictures in tests/shots, which stay on this PC, before the first change. After that:
                                     list the ones that look different, with before and after, and keep none of them.
                                     Names after it (--shots alert_comes_1 "volume_*") keep those as they were last drawn
    python build/build.py --wakes    count how often the island's loop wakes and draws while nothing happens
    python build/build.py --readmes  draw the readmes' pictures in docs/images again (the moving ones need ffmpeg).
                                     Names after it (--readmes tabs weather-pages) draw only those
    python build/build.py --fuzz 60  feed the lyrics and weather parsers made-up input, for 60 seconds each

Windhawk needs one source file, so the sources are plain text pieces that are
joined in the order build/manifest.txt lists them, much like SQLite's
amalgamation. A "// @source" line marks where each piece starts. What sits between
"// @testing" and "// @end testing" is only in the test build, never in the published mod.
"""
import argparse
from collections import Counter
from pathlib import Path
import concurrent.futures
import ctypes
import fnmatch
import glob
import hashlib
import os
import re
import shlex
import shutil
import subprocess
import sys
import tempfile
import time
import uuid

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import settings

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT = os.path.join(ROOT, "dist", "dynamic-islet.wh.cpp")
# Not in git, though commits up to 60d3a62 have some there: going to one of those and back takes these away. Draw them again with --shots.
SHOTS = os.path.join(ROOT, "tests", "shots")
# Where the tests put the pictures that look different, with one of before and after for each.
CHANGED = os.path.join(tempfile.gettempdir(), "island-shots")
TESTING_OUT = OUT.replace(".wh.cpp", "-testing.wh.cpp")
# Every kind of processor Windhawk builds a mod for.
TARGETS = ("i686", "x86_64", "aarch64")
WINDHAWK_DIR = os.environ.get("WINDHAWK_PATH", r"C:\Program Files\Windhawk")
CLANG_DIR = os.path.join(WINDHAWK_DIR, "Compiler")
# What --install gives Windhawk, with the headers it compiled ahead.
INSTALL_DIR = os.path.join(tempfile.gettempdir(), "island-install")


def read(rel):
    if rel == "generated/setting_values.cpp":
        return settings.generate(read("mod/settings.yaml"))[0]
    if rel == "generated/read_settings.cpp":
        return settings.generate(read("mod/settings.yaml"))[1]
    with open(os.path.join(ROOT, rel), encoding="utf-8") as f:
        return f.read()


def header():
    meta = "".join(f"// {line}\n" for line in read("mod/metadata.txt").splitlines())
    return (
        "// ==WindhawkMod==\n" + meta + "// ==/WindhawkMod==\n\n"
        "// ==WindhawkModReadme==\n/*\n" + read("mod/readme.md") + "*/\n// ==/WindhawkModReadme==\n\n"
        "// ==WindhawkModSettings==\n/*\n" + settings.without_notes(read("mod/settings.yaml")) + "*/\n// ==/WindhawkModSettings==\n"
    )


def manifest():
    entries = []
    for line in read("build/manifest.txt").splitlines():
        line = line.strip()
        if line and not line.startswith("#"):
            entries.append(line)
    return entries


# Feature folders that are modules, with the namespace that is their own.
MODULES = {"alerts": "Alerts", "clock": "Clock", "devices": "Devices", "lyrics": "Lyrics", "media": "Media", "system": "System", "tools": "Tools", "weather": "Weather"}
# What a module may use of another directly. One way only, and as little as possible.
USES = {"media": {"lyrics"}}    # the lyrics are drawn in the player
# Everything that isn't a feature: it is there for the modules, or puts them together.
SHARED = {"activities", "app", "audio", "core", "input", "island", "menus", "net", "platform", "prelude", "render", "ui", "util", "windhawk", "window"}


def check_modules(sources):
    """A feature uses another module only through the state. Lists where one says a module's namespace; `sources`: {path: text}."""
    found = []
    for path, text in sources.items():
        folder = path.split("/")[1]
        if folder in SHARED:
            continue
        for number, line in enumerate(text.splitlines(), 1):
            code = line.split("//")[0]
            found += [f"{path}:{number}: uses {name}:: of the {module} module; read AppState instead"
                      for module, name in MODULES.items() if module != folder and module not in USES.get(folder, ()) and re.search(rf"(?<![\w:]){name}::", code)]
    return found


def check_drawing(sources):
    """The views take their colors and springs from the kit (src/ui). Lists where one makes its own; `sources`: {path: text}."""
    return [f"{path}:{number}: {name} in a view; use IslandUI, SystemColor or a named spring instead"
            for path, text in sources.items() if path.split("/")[1] not in SHARED
            for number, line in enumerate(text.splitlines(), 1)
            for name in ("D2D1::ColorF(", "StepSpring(") if name in line.split("//")[0]]


def check_manifest(entries, files):
    """The compiler checks dependency order. Also catch a source silently missing from the build."""
    expected = set(files) | {"generated/setting_values.cpp", "generated/read_settings.cpp"}
    counts = Counter(entries)
    return ([f"{path}: missing from build/manifest.txt" for path in sorted(expected - counts.keys())]
            + [f"{path}: unknown manifest entry" for path in sorted(counts.keys() - expected)]
            + [f"{path}: duplicate manifest entry" for path, n in counts.items() if n > 1])


# Keep line numbers when ignoring comments and quoted examples, including multiline C++ raw strings.
_NON_CODE = re.compile(r'//[^\n]*|/\*.*?\*/|R"([^\s()\\]{0,16})\(.*?\)\1"|"(?:\\.|[^"\\\n])*"|\'(?:\\.|[^\'\\\n])*\'', re.S)


def check_state(sources):
    """Keep direct mutable state access in the store and work dispatch outside reducers."""
    found = []
    for path, text in sources.items():
        code = _NON_CODE.sub(lambda m: " " + "\n" * m[0].count("\n"), text)
        if path != "src/core/state_store.cpp":
            for match in re.finditer(r"\bStateStore\s*::\s*app\b", code):
                line = code.count("\n", 0, match.start()) + 1
                found.append(f"{path}:{line}: use CurrentState() or StateStore::OnWindowThread() for reads, events for changes")
        if path == "src/core/reducer.cpp" or path.endswith("/events.cpp"):
            for match in re.finditer(r"\b(PostEvent|Send|RunEffect|Tasks\s*::\s*Run|Wh_Set\w+|g_\w+Work\s*\.\s*Post)\s*\(", code):
                line = code.count("\n", 0, match.start()) + 1
                found.append(f"{path}:{line}: {match[1]} in a reducer; return an effect instead")
    return found


def keeps_rules():
    """Report source, module, state and drawing violations together."""
    entries = manifest()
    root = Path(ROOT)
    files = {path.relative_to(root).as_posix() for path in (root / "src").rglob("*.cpp")}
    sources = {rel: read(rel) for rel in entries if rel in files}
    found = check_manifest(entries, files) + check_modules(sources) + check_state(sources) + check_drawing(sources)
    print("\n".join(found), end="\n" if found else "")
    return not found


def pick(text, testing):
    """Leaves out the parts for the test build, or keeps them without the lines that mark them."""
    if not testing:
        text = re.sub(r"^[ \t]*// @testing\n.*?^[ \t]*// @end testing\n", "", text, flags=re.M | re.S)
    return re.sub(r"^[ \t]*// @(end )?testing\n", "", text, flags=re.M)


def stitch(testing=False):
    return header() + joined(manifest(), testing)


def joined(sources, testing=False):
    """The sources one after the other, without the mod's header."""
    parts = []
    for rel in sources:
        text = pick(read(rel), testing)
        if not text.strip():
            continue
        parts.append(f"// @source {rel}\n{text}")
    return "".join(parts)


def with_tabs(text):
    """Indents the code with tabs, one for every 4 spaces. The settings before it are YAML, which can't have tabs."""
    end = "// ==/WindhawkModSettings==\n"
    head, code = text.split(end, 1)

    def indent(line):
        body = line.lstrip(" ")
        tabs, spaces = divmod(len(line) - len(body), 4)
        return "\t" * tabs + " " * spaces + body

    return head + end + "\n".join(map(indent, code.split("\n")))


def compiles(paths):
    """Builds and links the files for every kind of processor Windhawk builds a mod for, whichever one it then loads."""
    tools = toolchain()
    if not tools:
        return False
    clang, flags, libs = tools

    def build(job):
        path, target = job
        with tempfile.TemporaryDirectory(prefix="island-check-", ignore_cleanup_errors=True) as work:
            result = subprocess.run([clang, *(flag for flag in flags if flag != "-w"), f"--target={target}-w64-mingw32", "-shared", path,
                                     "-o", os.path.join(work, "mod.dll"), *libs],
                                    capture_output=True, text=True, encoding="utf-8", errors="replace")
        print(f"{os.path.basename(path)}, {target}: " + ("ok" if result.returncode == 0 else "FAILED") + "\n" + result.stderr, end="")
        return result.returncode == 0

    with concurrent.futures.ThreadPoolExecutor() as pool:
        return all(list(pool.map(build, [(path, target) for path in paths for target in TARGETS])))


def windows_headers():
    """The start of the mod up to its last #include. That is slow to read and seldom changes, so it is compiled ahead."""
    text = read("src/prelude/implementation_notes.cpp") + read("src/prelude/includes.cpp")
    return text[: text.index("\n", text.rindex("#include"))] + "\n"


def unoptimized(text):
    """The mod with -O0 after the other compiler options, on the same line, so an error's line number is the one in dist/."""
    return re.sub(r"^(// @compilerOptions .*)$", r"\1 -O0", text, count=1, flags=re.M)


def as_administrator(command):
    """Runs it with administrator rights, which Windows asks for, and prints what it said. Whether it went well."""
    if ctypes.windll.shell32.IsUserAnAdmin():
        return subprocess.run(command).returncode == 0
    said = os.path.join(INSTALL_DIR, "said.txt")   # what runs with other rights can't write to this terminal
    with open(said, "w"):
        pass
    start = "$p = Start-Process cmd.exe -ArgumentList $env:ISLAND_COMMAND -Verb RunAs -WindowStyle Hidden -Wait -PassThru -ErrorAction Stop; exit $p.ExitCode"
    line = f'/d /s /c "{subprocess.list2cmdline(command)} > "{said}" 2>&1"'
    result = subprocess.run(["powershell", "-NoProfile", "-Command", start], env={**os.environ, "ISLAND_COMMAND": line})
    with open(said, encoding="utf-8", errors="replace") as f:
        print(f.read(), end="")
    return result.returncode == 0


def install(text):
    """Has Windhawk compile and install the mod, for each kind of processor it needs here, over the version that is installed."""
    cli = os.path.join(WINDHAWK_DIR, "windhawk-cli.exe")
    if not os.path.exists(cli):
        print("windhawk-cli.exe isn't there; --install needs Windhawk 2.")
        return False
    headers = windows_headers()
    compiler = os.stat(os.path.join(CLANG_DIR, "bin", "clang++.exe"))
    # Headers compiled ahead only fit the same options, version and compiler. Anything else gets a folder of its own.
    setup = repr((headers, read("mod/metadata.txt"), compiler.st_size, compiler.st_mtime_ns))
    ahead = os.path.join(INSTALL_DIR, hashlib.sha256(setup.encode()).hexdigest()[:20])
    if not os.path.isdir(ahead):
        shutil.rmtree(INSTALL_DIR, ignore_errors=True)   # 200 MB each, and only the last is of use
        os.makedirs(ahead)
        with open(os.path.join(ahead, "windhawk_pch.h"), "w", encoding="utf-8", newline="\n") as f:
            f.write(headers)
    mod = os.path.join(INSTALL_DIR, os.path.basename(OUT))
    with open(mod, "w", encoding="utf-8", newline="\n") as f:
        f.write(unoptimized(text))
    print("Windhawk compiles and installs it, which takes about half a minute...", flush=True)
    return as_administrator([cli, "mod", "install", "--file", mod, "--pch-folder", ahead, "--yes"])


# Each test file and the last source it needs: the manifest up to there goes in front of it.
TESTS = {
    "tests/text_motion_test.cpp": "src/weather/module.cpp",
    "tests/tasks_test.cpp": "src/core/tasks.cpp",
    "tests/http_test.cpp": "src/core/settings_load.cpp",
    "tests/settings_test.cpp": "src/core/settings_load.cpp",
    "tests/part_test.cpp": "src/core/part.cpp",
    "tests/readings_test.cpp": "src/platform/power.cpp",
    "tests/reducer_test.cpp": "src/core/playback_position.cpp",
    "tests/devices_test.cpp": "src/audio/output_device.cpp",
    "tests/state_store_test.cpp": "src/core/state_store.cpp",
    "tests/source_picker_test.cpp": "src/media/source_picker.cpp",
    "tests/players_test.cpp": "src/media/commands.cpp",
    "tests/window_choice_test.cpp": "src/media/window_choice.cpp",
    "tests/covers_test.cpp": "src/media/covers.cpp",
    "tests/cover_stack_test.cpp": "src/render/cover_stack.cpp",
    "tests/text_field_test.cpp": "src/core/reducer.cpp",
    "tests/tools_state_test.cpp": "src/tools/events.cpp",
    "tests/daylight_test.cpp": "src/tools/reminder_editor.cpp",
    "tests/tools_test.cpp": "src/weather/module.cpp",
    "tests/activities_test.cpp": "src/weather/module.cpp",
    "tests/island_test.cpp": "src/weather/module.cpp",
    "tests/shortcuts_test.cpp": "src/window/hide_show.cpp",
    "tests/loop_test.cpp": "src/island/loop.cpp",
    "tests/waits_test.cpp": "src/lyrics/task.cpp",
    "tests/exit_test.cpp": "src/app/lifecycle.cpp",
    "tests/parsers_test.cpp": "src/lyrics/karaoke_timing.cpp",
    "tests/lyrics_cache_test.cpp": "src/lyrics/cache.cpp",
    "tests/menu_test.cpp": "src/menus/menu.cpp",
    "tests/weather_test.cpp": "src/weather/wttr.cpp",
    "tests/images_test.cpp": "src/platform/images.cpp",
    "tests/hardware_names_test.cpp": "src/system/stats.cpp",
    "tests/random_test.cpp": "src/island/loop.cpp",
    "tests/clicks_test.cpp": "src/window/window_proc.cpp",
    "tests/shots_test.cpp": "src/weather/module.cpp",
    "tests/motion_test.cpp": "src/weather/module.cpp",
}
# The slow ones, and how many parts they can run in at the same time. They draw, on a desktop of their own.
PARTS = {"tests/text_motion_test.cpp": 1, "tests/shots_test.cpp": 8, "tests/motion_test.cpp": 20, "tests/loop_test.cpp": 90, "tests/clicks_test.cpp": 10, "tests/random_test.cpp": 4}
# These count frames and wait for animations, so they run once the others are done: next to them, a frame can take a second.
TIMED = {"tests/loop_test.cpp"}
# Up to here the sources are compiled ahead, each on top of the one before, and every test starts from the last it can use.
STAGES = ("src/weather/events.cpp", "src/lyrics/task.cpp", "src/weather/module.cpp")
# Those that look at what is drawn, which has the time on it: tests/fixed_clock.cpp stops the clock under the sources.
FIXED_CLOCK = {"tests/shots_test.cpp", "tests/motion_test.cpp", "tests/clicks_test.cpp"}
# Those about daylight saving: tests/pacific_zone.cpp puts the PC in a zone that has it, at a time of their own.
PACIFIC = {"tests/daylight_test.cpp"}
# Those that pick from the menu and read it back: tests/fake_storage.cpp keeps it, where Windhawk would.
STORAGE = {"tests/clicks_test.cpp", "tests/settings_test.cpp"}
# What goes in front of the tests that draw the same made-up things.
SCENE = {"tests/shots_test.cpp", "tests/motion_test.cpp"}
# Tests in several files, which are compiled as one with the file they are listed under, in front of it.
TOGETHER = {"tests/clicks_test.cpp": [f"tests/clicks/{name}.cpp" for name in
                                      ("common", "pointer", "keyboard", "alerts", "closed_island", "tabs", "tools", "media",
                                       "weather_system", "menus", "window")]}
# Seconds until a test that is still running counts as stuck. The longest takes about a minute.
PATIENCE = 180
# Bad indexes and arithmetic stop these at once.
CHECKED = {"tests/random_test.cpp"}
# What is compiled ahead has neither those clocks nor those checks.
WHOLE = FIXED_CLOCK | PACIFIC | STORAGE | CHECKED
CHECKS = ["-fsanitize=undefined", "-fno-sanitize=vptr,function,alignment", "-fsanitize-trap=undefined",
          "-D_LIBCPP_HARDENING_MODE=_LIBCPP_HARDENING_MODE_DEBUG"]

def quick_tests():
    """Those that need no desktop, no graphics device and none of this PC's fonts."""
    return [test for test in TESTS if test not in PARTS]


FUZZ = {
    "tests/fuzz/lyrics_fuzz.cpp": "src/lyrics/task.cpp",
    "tests/fuzz/weather_fuzz.cpp": "src/weather/wttr.cpp",
}


def toolchain():
    """(clang, its flags with those from the mod's header, the libraries that asks for and no others), or None without Windhawk's compiler."""
    clang = os.path.join(CLANG_DIR, "bin", "clang++.exe")
    if not os.path.exists(clang):
        print("Windhawk's compiler isn't installed here; can't build with it.")
        return None
    options = next(line.split(None, 1)[1] for line in read("mod/metadata.txt").splitlines() if "@compilerOptions" in line)
    libs = [flag for flag in shlex.split(options) if flag.startswith("-l")]
    asked = [flag for flag in shlex.split(options) if not flag.startswith("-l")]
    # Not a mod here: WH_EDITING in the flags gives stubs for the Windhawk functions.
    return clang, ["@" + os.path.join(CLANG_DIR, "compile_flags.txt"), "-w", *asked], libs


def stage_for(test):
    """The last of STAGES that has nothing the test doesn't ask for, or None."""
    order = manifest()
    return next((stage for stage in reversed(STAGES) if order.index(stage) <= order.index(TESTS[test])), None) if test not in WHOLE else None


def test_text(test):
    """The test, with CHECK in front of it unless it has one of its own."""
    files = ["tests/scene.cpp"] if test in SCENE else []
    text = "".join(read(file) for file in [*TOGETHER.get(test, []), test])
    if "CHECK(" in text and "#define CHECK" not in text:
        files.append("tests/check.cpp")
    files += TOGETHER.get(test, [])
    # With #line, a failed check and the compiler name the line in the test's own file.
    return "".join(f'#line 1 "{file}"\n{read(file)}' for file in [*files, test])


def sources_for(test, last, stage=None):
    """The mod up to the source a test needs, and the test. Both sit in the one unnamed namespace. After `stage`: only what follows it."""
    sources = manifest()
    sources = sources[: sources.index(last) + 1]
    if stage:
        return f"namespace {{\n{joined(sources[sources.index(stage) + 1:], testing=True)}{test_text(test)}"
    for stand_in, tests in (("tests/fixed_clock.cpp", FIXED_CLOCK), ("tests/pacific_zone.cpp", PACIFIC), ("tests/fake_storage.cpp", STORAGE)):
        if test in tests:
            sources.insert(sources.index("src/prelude/includes.cpp") + 1, stand_in)
    return f"{joined(sources, testing=True)}{test_text(test)}"


class Built:
    """What the compiler made of the tests, kept in the temp folder. A test whose source is still the same runs again as it is."""

    def __init__(self, clang, flags):
        self.folder = os.path.join(tempfile.gettempdir(), "island-built")
        os.makedirs(self.folder, exist_ok=True)
        compiler = os.stat(clang)   # another version of Windhawk brings another one
        with open(flags[0][1:], encoding="utf-8") as f:
            self.setup = repr((clang, compiler.st_size, compiler.st_mtime_ns, flags, f.read()))
        for name in os.listdir(self.folder):
            path = os.path.join(self.folder, name)
            try:
                if time.time() - os.path.getmtime(path) > 3 * 86400:
                    os.remove(path)
            except OSError:
                pass   # another run has it open

    def path(self, name, text, ending):
        return os.path.join(self.folder, f"{name}-{hashlib.sha256((self.setup + text).encode()).hexdigest()[:20]}{ending}")

    @staticmethod
    def place(unfinished, path):
        """Gives it its name, unless another run was first and has that one open."""
        try:
            os.replace(unfinished, path)
        except PermissionError:
            if not os.path.exists(path):
                raise
            os.remove(unfinished)

    @staticmethod
    def make(path, command, **how):
        """Runs the command, which writes to the path put after it. Only what is complete gets its name."""
        if os.path.exists(path):
            try:
                os.utime(path)   # used: it stays
            except OSError:
                pass
            return True
        unfinished = f"{path}.{os.getpid()}"
        if subprocess.run([*command, "-o", unfinished], **how).returncode:
            return False
        Built.place(unfinished, path)
        # Of each test the last few stay, so going back to an earlier version is quick too.
        folder, name = os.path.split(path)
        same = [os.path.join(folder, other) for other in os.listdir(folder) if other.split("-")[0] == name.split("-")[0] and other.endswith(os.path.splitext(name)[1])]

        def used(path):
            try:
                return os.path.getmtime(path)
            except OSError:
                return 0   # another run has just removed it

        for old in sorted(same, key=used)[:-4]:
            try:
                os.remove(old)
            except OSError:
                pass   # another run has it open
        return True


def display_is_on():
    """As Windows says it, to whoever asks to be told: at once, and then with each change."""
    said = []

    @ctypes.WINFUNCTYPE(ctypes.c_ulong, ctypes.c_void_p, ctypes.c_ulong, ctypes.c_void_p)
    def tell(_context, _type, setting):   # POWERBROADCAST_SETTING: a GUID, the length and the value
        said.append(ctypes.c_uint32.from_address(setting + 20).value)
        return 0

    status = uuid.UUID("2b84c20e-ad23-4ddf-93db-05ffbd7efca5").bytes_le   # GUID_SESSION_DISPLAY_STATUS
    callback = (ctypes.c_void_p * 2)(ctypes.cast(tell, ctypes.c_void_p), None)
    registered = ctypes.c_void_p()
    power = ctypes.WinDLL("powrprof")
    if power.PowerSettingRegisterNotification(status, 2, callback, ctypes.byref(registered)):   # 2: DEVICE_NOTIFY_CALLBACK
        return True   # it can't be asked
    for _ in range(20):
        if said:
            break
        time.sleep(0.05)
    power.PowerSettingUnregisterNotification(registered)
    return said[-1:] != [0]


def has_shots():
    """Whether there are pictures to compare with. They aren't in git, so a new copy of the project has none."""
    return bool(glob.glob(os.path.join(SHOTS, "*.png")))


def changed_shots():
    """The names of those that looked different when they were last drawn."""
    return sorted(os.path.splitext(name)[0] for name in os.listdir(CHANGED) if name.endswith(".png")) if os.path.isdir(CHANGED) else []


def show_shots():
    """Draws the first ones, or says which look different now. Those are only kept by name, so a mistake isn't among them unseen."""
    if not has_shots():
        os.makedirs(SHOTS, exist_ok=True)
        return run_tests(["tests/shots_test.cpp"], ["--write"])
    same = run_tests(["tests/shots_test.cpp"])
    if changed := changed_shots():
        print(f"\n{len(changed)} look different: {', '.join(changed)}.\nNone is kept. Before and after: {os.path.join(CHANGED, 'before-and-after')}\n"
              "To keep the ones that are meant to: python build/build.py --shots NAME ...")
    return same


def keep_shots(patterns):
    """Keeps pictures as they were last drawn, which is how they were looked at. All of them, or none if a name is wrong."""
    changed = changed_shots()
    if unknown := [pattern for pattern in patterns if not fnmatch.filter(changed, pattern)]:
        print(f"Not among those that looked different: {', '.join(unknown)}. " + (f"There are: {', '.join(changed)}." if changed else "There are none: run --shots first."))
        return False
    kept = [name for name in changed if any(fnmatch.fnmatch(name, pattern) for pattern in patterns)]
    for name in kept:
        os.replace(os.path.join(CHANGED, f"{name}.png"), os.path.join(SHOTS, f"{name}.png"))
    print(f"Kept {', '.join(kept)}." + (f" Still different: {', '.join(left)}." if (left := changed_shots()) else ""))
    return True


def part_name(test, i):
    """What that part of a test is called: the function it runs, where the test lists them."""
    name = os.path.basename(test).removesuffix(".cpp")
    if listed := re.search(r"kParts\[\].*? = \{(.*?)\};", read(test), re.DOTALL):
        return f"{name}, " + listed[1].split(",")[i].strip("[]{}; \n")
    return f"{name}, part {i}" if test in PARTS else name


def seconds_run(process):
    """How long a program that has ended ran. Windows keeps the times, so nothing has to watch for the end."""
    made, ended, kernel, user = (ctypes.c_uint64() for _ in range(4))
    ctypes.windll.kernel32.GetProcessTimes(ctypes.c_void_p(int(process._handle)), *map(ctypes.byref, (made, ended, kernel, user)))
    return (ended.value - made.value) / 1e7


def run_tests(names=None, args=(), x86=False, times=False):
    tools = toolchain()
    if not tools:
        return False
    clang, flags, libs = tools
    libs = ["-static", "-luuid", *libs]
    if x86:
        flags = [*flags, "--target=i686-w64-mingw32"]
        libs = [*libs, "-Wl,--kill-at"]   # rundll32 looks for Run, not Run@16
    rundll = os.path.join(os.environ["WINDIR"], "SysWOW64" if x86 else "System32", "rundll32.exe")

    built = Built(clang, [*flags, *libs])
    if not args and "tests/shots_test.cpp" in (names or TESTS):
        shutil.rmtree(CHANGED, ignore_errors=True)   # only what looks different now

    # Windows' headers are most of the work, so they are read once for all the tests.
    includes = windows_headers()
    # Without the time in it: the .h may be written again while the .pch stays. What templates come to is worked out here too.
    ahead = [clang, *flags, "-static", "-Xclang", "-fno-pch-timestamp", "-fpch-instantiate-templates"]

    def compile_ahead(name, text, under="", checks=()):
        """The .pch of the text, on top of another one. "" if it doesn't compile."""
        source = built.path(name, repr((ahead, checks)) + text + under, ".h")
        if not os.path.exists(source):
            with open(f"{source}.{os.getpid()}", "w", encoding="utf-8", newline="\n") as f:
                f.write(text)
            built.place(f"{source}.{os.getpid()}", source)
        pch = source[:-2] + ".pch"
        return pch if built.make(pch, [*ahead, *checks, *(["-include-pch", under] if under else []), "-x", "c++-header", source]) else ""

    def compile_stage(stage, before):
        """The sources after the stage before it, or from the start, up to this one."""
        order = manifest()
        under = stages[before].result()
        if not under:
            return ""
        text = joined(order[order.index(before) + 1 if before else 0: order.index(stage) + 1], testing=True)
        return compile_ahead(f"stage{STAGES.index(stage)}", ("namespace {\n" if before else "") + text + "}  // namespace\n", under)

    others = []   # those that aren't TIMED, as futures
    ran = ([], [])   # how long each part took, and its name: of the others, and of those that are TIMED
    stages = {}   # the .pch of each, as a future. None: only the headers, "checked": those with CHECKS

    def ends(dll):
        """Whether a process that has loaded the DLL ends when it is told to."""
        process = subprocess.Popen([rundll, f"{dll},Run"])
        try:
            code = process.wait(20)
        except subprocess.TimeoutExpired:
            process.kill()
            process.wait()
            code = "it never ended"
        print("the process ends at once" if code == 0 else f"  FAILED exit_test: {code} (3: something was let go too late)", flush=True)
        return code == 0

    def went_well(test, i, part, until):
        """A failed check has said so itself. A crash or a test that hangs says nothing."""
        try:
            code = part.wait(max(until - time.monotonic(), 0) if not args else None)   # drawing the films takes as long as it takes
        except subprocess.TimeoutExpired:
            part.kill()
            part.wait()
            code = f"it never ended, in {PATIENCE} seconds"
        if code == 2:
            print(f"  NOT RUN {os.path.basename(test)}, part {i}: it says why", flush=True)
        elif code not in (0, 1):
            print(f"  FAILED {os.path.basename(test)}, part {i}: " + (code if isinstance(code, str) else f"it crashed ({code & 0xFFFFFFFF:08X})"), flush=True)
        return code == 0

    def run(test):
        if test == "tests/shots_test.cpp" and not args and not has_shots():
            print("  FAILED shots_test: no pictures to compare with yet. Draw them with python build/build.py --shots, before changing anything.", flush=True)
            return False
        stage = stage_for(test)
        under = stages["checked" if test in CHECKED else stage].result()
        if stage and not under:
            return False   # the compiler has said why
        body, main_fn = sources_for(test, TESTS[test], stage).split("\nint main() {", 1)   # main() goes outside the namespace
        text = f"{body}\n}}  // namespace\nint main() {{{main_fn}"
        library = test == "tests/exit_test.cpp"
        if library:
            text += 'extern "C" __declspec(dllexport) void CALLBACK Run(HWND, HINSTANCE, LPSTR, int) { ExitProcess(main()); }\n'
        program = built.path(os.path.basename(test)[: -len(".cpp")], text + under, ".dll" if library else ".exe")
        with tempfile.TemporaryDirectory(prefix="island-tests-", ignore_cleanup_errors=True) as work:
            src = os.path.join(work, "test.cpp")
            with open(src, "w", encoding="utf-8", newline="\n") as f:
                f.write(text)
            # The ones that take long to run are built first, and the others don't get in their way.
            behind = {} if test in PARTS else {"creationflags": subprocess.BELOW_NORMAL_PRIORITY_CLASS}
            if not built.make(program, [clang, *flags, *(CHECKS if test in CHECKED else []), *(["-include-pch", under] if under else []), *(["-shared"] if library else []), src, *libs], **behind):
                return False
        if library:
            return ends(program)
        if test in TIMED:
            concurrent.futures.wait(others)
        parts = [subprocess.Popen([program, *args, f"--part={i}"], cwd=ROOT) for i in range(PARTS.get(test, 1))]
        until = time.monotonic() + PATIENCE   # for all of them, since they run at the same time
        well = all([went_well(test, i, part, until) for i, part in enumerate(parts)])
        if times:
            ran[test in TIMED].extend((seconds_run(part), part_name(test, i)) for i, part in enumerate(parts))
        return well

    # With the display off, the island sleeps, and what counts frames would fail.
    awake = ctypes.windll.kernel32.SetThreadExecutionState
    awake(0x80000003)   # ES_CONTINUOUS | ES_SYSTEM_REQUIRED | ES_DISPLAY_REQUIRED: it stays on meanwhile
    try:
        if any(test in PARTS for test in names or TESTS):
            if not display_is_on():
                print("The display is off. Turn it on and run the tests again: --quick has those that don't need it.")
                return False
        with concurrent.futures.ThreadPoolExecutor() as pool:
            needed = {stage_for(test) for test in names or TESTS} - {None}
            # Before the tests, which wait for them.
            stages[None] = pool.submit(compile_ahead, "headers", includes)
            if CHECKED & set(names or TESTS):
                stages["checked"] = pool.submit(compile_ahead, "checked", includes, checks=CHECKS)
            for before, stage in zip((None, *STAGES), STAGES[: max(map(STAGES.index, needed), default=-1) + 1]):
                stages[stage] = pool.submit(compile_stage, stage, before)
            wanted = sorted(names or TESTS, key=lambda test: test not in PARTS)
            others += [pool.submit(run, test) for test in wanted if test not in TIMED]
            timed = [pool.submit(run, test) for test in wanted if test in TIMED]
            well = all([test.result() for test in [*others, *timed]])
        for title, parts in (("The slowest parts", ran[0]), ("The slowest of those that run after them", ran[1])):
            if parts:
                print(f"\n{title}, in seconds:", *(f"{seconds:6.1f}  {name}" for seconds, name in sorted(parts, reverse=True)[:8]), "", sep="\n", flush=True)
        return well
    finally:
        awake(0x80000000)


def run_fuzzers(seconds):
    """libFuzzer, with libc++ checking every index and clang the arithmetic. What it breaks on is left in the temp folder."""
    tools = toolchain()
    if not tools:
        return False
    clang, flags, libs = tools
    libs = ["-static", "-luuid", *libs]
    # clang's driver doesn't offer the fuzzer for this target, but the library is there.
    lib = next(iter(glob.glob(os.path.join(CLANG_DIR, "lib", "clang", "*", "lib", "windows", "libclang_rt.fuzzer-x86_64.a"))), None)
    if not lib:
        print("Windhawk's compiler came without the fuzzer's library.")
        return False
    watch = ["-O1", "-g", "-fsanitize-coverage=inline-8bit-counters,indirect-calls,trace-cmp,pc-table",
             *CHECKS]

    def run(test):
        name = os.path.basename(test)[: -len("_fuzz.cpp")]
        work = os.path.join(tempfile.gettempdir(), "island-fuzz", name)
        os.makedirs(os.path.join(work, "corpus"), exist_ok=True)
        src, exe = os.path.join(work, "fuzz.cpp"), os.path.join(work, "fuzz.exe")
        with open(src, "w", encoding="utf-8", newline="\n") as f:
            f.write(sources_for(test, FUZZ[test]) + "}  // namespace\n"
                    'extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) { return FuzzOne(data, size); }\n')
        if subprocess.run([clang, *flags, *watch, src, "-x", "none", lib, "-o", exe, *libs]).returncode:
            return False
        result = subprocess.run([exe, f"-max_total_time={seconds}", "-max_len=8192", "-timeout=5", "-print_final_stats=1",
                                 f"-artifact_prefix={work}{os.sep}", "corpus", os.path.join(ROOT, "tests", "fuzz", "seeds", name)],
                                cwd=work, capture_output=True, text=True, errors="replace")
        print(f"{name}: " + ("nothing broke" if result.returncode == 0 else "BROKE"))
        print("\n".join("    " + line for line in result.stderr.splitlines()[-9 if result.returncode == 0 else -25:]))
        return result.returncode == 0

    with concurrent.futures.ThreadPoolExecutor() as pool:
        return all(list(pool.map(run, FUZZ)))


def readme_pictures():
    """The names of the readmes' pictures, still and moving, as tests/shots_test.cpp lists them."""
    text = read("tests/shots_test.cpp")
    stills = text.split("kReadmePictures[] = {", 1)[1].split("};", 1)[0]
    return set(re.findall(r'", L"([\w-]+)"\}', stills)) | set(re.findall(r'\{Film\w+, L"([\w-]+)"\}', text))


def draw_readmes(names=()):
    """The readmes' pictures, and the moving ones from their frames. `names`: only these, or all without any."""
    if unknown := sorted(set(names) - readme_pictures()):
        print(f"No such picture: {', '.join(unknown)}. There are: {', '.join(sorted(readme_pictures()))}.")
        return False
    films = os.path.join(tempfile.gettempdir(), "island-films")
    shutil.rmtree(films, ignore_errors=True)
    PARTS["tests/shots_test.cpp"] = read("tests/shots_test.cpp").split("kParts[] = {", 1)[1].split("};", 1)[0].count("{")   # the films as well
    return run_tests(["tests/shots_test.cpp"], ["--readmes", *([f"--only={','.join(names)}"] if names else [])]) and join_films(films)


def count_wakes():
    """How often the loop wakes and draws in each of the quiet moments in tests/loop_test.cpp, one after the other."""
    PARTS["tests/loop_test.cpp"] = 1
    return run_tests(["tests/loop_test.cpp"], ["--wakes"])


def join_films(films):
    if not os.path.isdir(films):
        return True   # only still ones were drawn
    if not shutil.which("ffmpeg"):
        print("ffmpeg isn't installed, so the moving pictures stay as they were.")
        return True
    # Lossless: otherwise the soft shadows pile up from frame to frame, into smears. These come out smaller as well.
    joining = [subprocess.Popen(["ffmpeg", "-v", "error", "-y", "-framerate", "50", "-i", os.path.join(films, name, "%04d.png"), "-c:v", "libwebp_anim",
                                 "-lossless", "1", "-quality", "80", "-loop", "0", os.path.join(ROOT, "docs", "images", f"{name}.webp")]) for name in os.listdir(films)]
    return not any([film.wait() for film in joining])


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--testing", action="store_true", help="also write the test build, with a menu that sets off each alert")
    ap.add_argument("--check", action="store_true", help="build the result with Windhawk's clang, for x86, x64 and ARM64")
    ap.add_argument("--install", action="store_true", help="install the result in Windhawk, compiled quickly and without optimization; with --testing the test build")
    ap.add_argument("--verify", action="store_true", help="fail if dist/ doesn't match the sources")
    ap.add_argument("--test", nargs="*", metavar="NAME", help="build and run the unit tests: those named, or all")
    ap.add_argument("--quick", action="store_true", help="with --test: only the tests that need no screen")
    ap.add_argument("--times", action="store_true", help="with --test: list the parts that took longest, and those of the loop tests on their own")
    ap.add_argument("--x86", action="store_true", help="with --test: as 32-bit programs")
    ap.add_argument("--shots", nargs="*", metavar="NAME", help="list the pictures that look different, or keep those named")
    ap.add_argument("--wakes", action="store_true", help="count how often the loop wakes and draws while nothing happens")
    ap.add_argument("--readmes", nargs="*", metavar="NAME", help="draw the readmes' pictures in docs/images again: those named, or all")
    ap.add_argument("--fuzz", type=int, metavar="SECONDS", help="fuzz the parsers that read from the internet")
    args = ap.parse_args()
    # Without these, it would write dist/ and leave the rest of what was asked for out.
    modes = {"--test": args.test is not None, "--shots": args.shots is not None, "--wakes": args.wakes, "--readmes": args.readmes is not None, "--fuzz": args.fuzz is not None,
             "--install": args.install, "--verify": args.verify, "--check or --testing": args.check or (args.testing and not args.install)}
    if len(asked := [name for name, on in modes.items() if on]) > 1:
        ap.error(f"one at a time: {', '.join(asked)}")
    if (args.quick or args.x86 or args.times) and args.test is None:
        ap.error("--quick, --x86, and --times go with --test")
    if args.quick and args.test:
        ap.error("--quick chooses the tests itself: leave out the names")
    if args.fuzz is not None and args.fuzz < 1:
        ap.error("--fuzz needs at least a second")

    if args.test is not None:
        names = [f"tests/{name.removesuffix('.cpp').removesuffix('_test')}_test.cpp" for name in args.test]
        if unknown := [name for name in names if name not in TESTS]:
            print(f"No such test: {', '.join(unknown)}.")
            return 1
        began = time.time()
        sources_ok = subprocess.run([sys.executable, os.path.join(ROOT, "tests", "build_test.py")]).returncode == 0 and keeps_rules()
        passed = run_tests(names or (quick_tests() if args.quick else None), x86=args.x86, times=args.times) and sources_ok
        print(f"{'Everything passed' if passed else 'SOMETHING FAILED'}, in {time.time() - began:.0f} seconds.")
        return 0 if passed else 1
    if args.shots is not None:
        return 0 if (keep_shots(args.shots) if args.shots else show_shots()) else 1
    if args.wakes:
        return 0 if count_wakes() else 1
    if args.readmes is not None:
        return 0 if draw_readmes(args.readmes) else 1
    if args.fuzz:
        return 0 if run_fuzzers(args.fuzz) else 1

    text = with_tabs(stitch())
    if args.verify:
        current = open(OUT, encoding="utf-8").read() if os.path.exists(OUT) else ""
        if current != text:
            print("dist/ is out of date: run python build/build.py")
            return 1
        print("dist/ matches the sources.")
        return 0

    os.makedirs(os.path.dirname(OUT), exist_ok=True)
    with open(OUT, "w", encoding="utf-8", newline="\n") as f:
        f.write(text)
    print(f"Wrote {os.path.relpath(OUT, ROOT)} ({text.count(chr(10))} lines, {len(manifest())} sources).")
    built, testing = [OUT], None
    if args.testing or args.check:
        testing = with_tabs(stitch(testing=True))
        with open(TESTING_OUT, "w", encoding="utf-8", newline="\n") as f:
            f.write(testing)
        print(f"Wrote {os.path.relpath(TESTING_OUT, ROOT)}, the test build.")
        built.append(TESTING_OUT)
    if args.check:
        if not all([keeps_rules(), compiles(built)]):
            return 1
    if args.install:
        return 0 if install(testing or text) else 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
