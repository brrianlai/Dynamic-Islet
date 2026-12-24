"""Stitches mod/ and src/ into the single .wh.cpp file Windhawk loads.

    python build/build.py            write dist/dynamic-islet.wh.cpp
    python build/build.py --testing  also write dist/dynamic-islet-testing.wh.cpp, with a menu that sets off each alert
    python build/build.py --check    also build it with Windhawk's own clang, for x86, x64 and ARM64
    python build/build.py --verify   fail if the committed dist file is out of date
    python build/build.py --test     build and run the unit tests in tests/ (--quick: only those that need no screen,
                                     --x86: as 32-bit programs)
    python build/build.py --shots    draw the pictures in tests/shots again, after a change that is meant to show
    python build/build.py --readmes  draw the readmes' pictures in docs/images again (the moving ones need ffmpeg).
                                     Names after it (--readmes tabs weather-pages) draw only those
    python build/build.py --fuzz 60  feed the lyrics and weather parsers made-up input, for 60 seconds each

Windhawk needs one source file, so the sources are plain text pieces that are
joined in the order build/manifest.txt lists them, much like SQLite's
amalgamation. A "// @source" line marks where each piece starts. What sits between
"// @testing" and "// @end testing" is only in the test build, never in the published mod.
"""
import argparse
import concurrent.futures
import os
import re
import shlex
import shutil
import subprocess
import sys
import tempfile

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import settings

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT = os.path.join(ROOT, "dist", "dynamic-islet.wh.cpp")
TESTING_OUT = OUT.replace(".wh.cpp", "-testing.wh.cpp")
# Every kind of processor Windhawk builds a mod for.
TARGETS = ("i686", "x86_64", "aarch64")
CLANG_DIR = os.path.join(os.environ.get("WINDHAWK_PATH", r"C:\Program Files\Windhawk"), "Compiler")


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
    """The views take their colours and springs from the kit (src/ui). Lists where one makes its own; `sources`: {path: text}."""
    return [f"{path}:{number}: {name} in a view; use IslandUI, SystemColor or a named spring instead"
            for path, text in sources.items() if path.split("/")[1] not in SHARED
            for number, line in enumerate(text.splitlines(), 1)
            for name in ("D2D1::ColorF(", "StepSpring(") if name in line.split("//")[0]]


def pick(text, testing):
    """Leaves out the parts for the test build, or keeps them without the lines that mark them."""
    if not testing:
        text = re.sub(r"^ *// @testing\n.*?^ *// @end testing\n", "", text, flags=re.M | re.S)
    return re.sub(r"^ *// @(end )?testing\n", "", text, flags=re.M)


def stitch(markers=True, sources=None, testing=False):
    parts = [header()]
    for rel in sources or manifest():
        text = pick(read(rel), testing)
        if not text.strip():
            continue
        if markers:
            parts.append(f"// @source {rel}\n")
        parts.append(text)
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
        return True
    clang, flags, libs = tools

    def build(job):
        path, target = job
        with tempfile.TemporaryDirectory(prefix="island-check-", ignore_cleanup_errors=True) as work:
            result = subprocess.run([clang, flags[0], f"--target={target}-w64-mingw32", "-shared", path,
                                     "-o", os.path.join(work, "mod.dll"), *libs],
                                    capture_output=True, text=True, encoding="utf-8", errors="replace")
        print(f"{os.path.basename(path)}, {target}: " + ("ok" if result.returncode == 0 else "FAILED") + "\n" + result.stderr, end="")
        return result.returncode == 0

    with concurrent.futures.ThreadPoolExecutor() as pool:
        return all(list(pool.map(build, [(path, target) for path in paths for target in TARGETS])))


# Each test file and the last source it needs: the manifest up to there goes in front of it.
TESTS = {
    "tests/tasks_test.cpp": "src/core/tasks.cpp",
    "tests/http_test.cpp": "src/net/http.cpp",
    "tests/settings_test.cpp": "src/core/settings_load.cpp",
    "tests/part_test.cpp": "src/core/part.cpp",
    "tests/reducer_test.cpp": "src/weather/events.cpp",
    "tests/devices_test.cpp": "src/weather/events.cpp",
    "tests/state_store_test.cpp": "src/core/state_store.cpp",
    "tests/source_picker_test.cpp": "src/media/source_picker.cpp",
    "tests/players_test.cpp": "src/media/session_task.cpp",
    "tests/window_choice_test.cpp": "src/media/window_choice.cpp",
    "tests/covers_test.cpp": "src/media/covers.cpp",
    "tests/cover_stack_test.cpp": "src/render/cover_stack.cpp",
    "tests/text_field_test.cpp": "src/core/reducer.cpp",
    "tests/tools_state_test.cpp": "src/tools/events.cpp",
    "tests/tools_test.cpp": "src/weather/module.cpp",
    "tests/activities_test.cpp": "src/weather/module.cpp",
    "tests/island_test.cpp": "src/weather/module.cpp",
    "tests/loop_test.cpp": "src/island/loop.cpp",
    "tests/waits_test.cpp": "src/lyrics/task.cpp",
    "tests/exit_test.cpp": "src/app/lifecycle.cpp",
    "tests/parsers_test.cpp": "src/lyrics/karaoke_timing.cpp",
    "tests/lyrics_cache_test.cpp": "src/lyrics/cache.cpp",
    "tests/menu_test.cpp": "src/menus/menu.cpp",
    "tests/weather_test.cpp": "src/weather/wttr.cpp",
    "tests/images_test.cpp": "src/platform/images.cpp",
    "tests/hardware_names_test.cpp": "src/system/stats.cpp",
    "tests/clicks_test.cpp": "src/window/window_proc.cpp",
    "tests/shots_test.cpp": "src/weather/module.cpp",
}
# The slow ones, and how many parts they can run in at the same time. They draw, on a desktop of their own.
PARTS = {"tests/shots_test.cpp": 8, "tests/loop_test.cpp": 20, "tests/clicks_test.cpp": 7}

def quick_tests():
    """Those that need no desktop, no graphics device and none of this PC's fonts."""
    return [test for test in TESTS if test not in PARTS]


FUZZ = {
    "tests/fuzz/lyrics_fuzz.cpp": "src/lyrics/task.cpp",
    "tests/fuzz/weather_fuzz.cpp": "src/weather/wttr.cpp",
}


def toolchain():
    """(clang, its flags, the libraries the mod's header asks for and no others), or None without Windhawk's compiler."""
    clang = os.path.join(CLANG_DIR, "bin", "clang++.exe")
    if not os.path.exists(clang):
        print("Windhawk's compiler isn't installed here; can't build with it.")
        return None
    options = next(line.split(None, 1)[1] for line in read("mod/metadata.txt").splitlines() if "@compilerOptions" in line)
    libs = [flag for flag in shlex.split(options) if flag.startswith("-l")]
    # Not a mod here: WH_EDITING in the flags gives stubs for the Windhawk functions.
    return clang, ["@" + os.path.join(CLANG_DIR, "compile_flags.txt"), "-w"], libs


def sources_for(test, last):
    """The mod up to the source a test needs, and the test. Both sit in the one unnamed namespace."""
    sources = manifest()
    sources = sources[: sources.index(last) + 1]
    if test == "tests/shots_test.cpp":
        sources.insert(sources.index("src/prelude/includes.cpp") + 1, "tests/fixed_clock.cpp")
    return f"{stitch(sources=sources, testing=True)}// @source {test}\n{read(test)}"


def run_tests(names=None, args=(), x86=False):
    tools = toolchain()
    if not tools:
        return False
    clang, flags, libs = tools
    libs = ["-static", "-luuid", *libs]
    if x86:
        flags = [*flags, "--target=i686-w64-mingw32"]
        libs = [*libs, "-Wl,--kill-at"]   # rundll32 looks for Run, not Run@16
    rundll = os.path.join(os.environ["WINDIR"], "SysWOW64" if x86 else "System32", "rundll32.exe")

    # Windows' headers are most of the work, so they are read once for all the tests.
    headers = tempfile.TemporaryDirectory(prefix="island-headers-", ignore_cleanup_errors=True)
    top, pch = os.path.join(headers.name, "top.h"), os.path.join(headers.name, "top.pch")
    includes = read("src/prelude/implementation_notes.cpp") + read("src/prelude/includes.cpp")
    with open(top, "w", encoding="utf-8", newline="\n") as f:
        f.write(includes[: includes.index("\n", includes.rindex("#include"))] + "\n")
    shared = [] if subprocess.run([clang, *flags, "-static", "-x", "c++-header", top, "-o", pch]).returncode else ["-include-pch", pch]

    def ends(src, dll):
        """Whether a process that has loaded the DLL ends when it is told to."""
        if subprocess.run([clang, *flags, *shared, "-shared", src, "-o", dll, *libs]).returncode:
            return False
        process = subprocess.Popen([rundll, f"{dll},Run"])
        try:
            code = process.wait(20)
        except subprocess.TimeoutExpired:
            process.kill()
            process.wait()
            code = "it never ended"
        print("the process ends at once" if code == 0 else f"  FAILED exit_test: {code} (3: something was let go too late)", flush=True)
        return code == 0

    def run(test):
        with tempfile.TemporaryDirectory(prefix="island-tests-", ignore_cleanup_errors=True) as work:
            src = os.path.join(work, "test.cpp")
            exe = os.path.join(work, "test.exe")
            body, main_fn = sources_for(test, TESTS[test]).split("\nint main() {", 1)   # main() goes outside the namespace
            with open(src, "w", encoding="utf-8", newline="\n") as f:
                f.write(f"{body}\n}}  // namespace\nint main() {{{main_fn}")
                if test == "tests/exit_test.cpp":
                    f.write('extern "C" __declspec(dllexport) void CALLBACK Run(HWND, HINSTANCE, LPSTR, int) { ExitProcess(main()); }\n')
            if test == "tests/exit_test.cpp":
                return ends(src, os.path.join(work, "test.dll"))
            if subprocess.run([clang, *flags, *shared, src, "-o", exe, *libs]).returncode:
                return False
            parts = [subprocess.Popen([exe, *args, f"--part={i}"], cwd=ROOT) for i in range(PARTS.get(test, 1))]
            return not any([part.wait() for part in parts])

    with headers, concurrent.futures.ThreadPoolExecutor() as pool:
        return all(list(pool.map(run, names or TESTS)))


def run_fuzzers(seconds):
    """libFuzzer, with libc++ checking every index and clang the arithmetic. What it breaks on is left in the temp folder."""
    tools = toolchain()
    if not tools:
        return False
    clang, flags, libs = tools
    libs = ["-static", "-luuid", *libs]
    # clang's driver doesn't offer the fuzzer for this target, but the library is there.
    lib = os.path.join(CLANG_DIR, "lib", "clang", "20", "lib", "windows", "libclang_rt.fuzzer-x86_64.a")
    watch = ["-O1", "-g", "-fsanitize-coverage=inline-8bit-counters,indirect-calls,trace-cmp,pc-table",
             "-fsanitize=undefined", "-fno-sanitize=vptr,function,alignment", "-fsanitize-trap=undefined",
             "-D_LIBCPP_HARDENING_MODE=_LIBCPP_HARDENING_MODE_DEBUG"]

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
    PARTS["tests/shots_test.cpp"] = 22   # the last fourteen are only for the readmes
    return run_tests(["tests/shots_test.cpp"], ["--readmes", *([f"--only={','.join(names)}"] if names else [])]) and join_films(films)


def join_films(films):
    if not shutil.which("ffmpeg"):
        print("ffmpeg isn't installed, so the moving pictures stay as they were.")
        return True
    joining = [subprocess.Popen(["ffmpeg", "-v", "error", "-y", "-framerate", "50", "-i", os.path.join(films, name, "%04d.png"), "-c:v", "libwebp_anim",
                                 "-quality", "80", "-loop", "0", os.path.join(ROOT, "docs", "images", f"{name}.webp")]) for name in os.listdir(films)]
    return not any([film.wait() for film in joining])


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--testing", action="store_true", help="also write the test build, with a menu that sets off each alert")
    ap.add_argument("--check", action="store_true", help="build the result with Windhawk's clang, for x86, x64 and ARM64")
    ap.add_argument("--verify", action="store_true", help="fail if dist/ doesn't match the sources")
    ap.add_argument("--test", action="store_true", help="build and run the unit tests")
    ap.add_argument("--quick", action="store_true", help="with --test: only the tests that need no screen")
    ap.add_argument("--x86", action="store_true", help="with --test: as 32-bit programs")
    ap.add_argument("--shots", action="store_true", help="draw the pictures in tests/shots again")
    ap.add_argument("--readmes", nargs="*", metavar="NAME", help="draw the readmes' pictures in docs/images again: those named, or all")
    ap.add_argument("--fuzz", type=int, metavar="SECONDS", help="fuzz the parsers that read from the internet")
    args = ap.parse_args()

    if args.test:
        sources_ok = subprocess.run([sys.executable, os.path.join(ROOT, "tests", "build_test.py")]).returncode == 0
        return 0 if run_tests(quick_tests() if args.quick else None, x86=args.x86) and sources_ok else 1
    if args.shots:
        return 0 if run_tests(["tests/shots_test.cpp"], ["--write"]) else 1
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
    built = [OUT]
    if args.testing or args.check:
        with open(TESTING_OUT, "w", encoding="utf-8", newline="\n") as f:
            f.write(with_tabs(stitch(testing=True)))
        print(f"Wrote {os.path.relpath(TESTING_OUT, ROOT)}, the test build.")
        built.append(TESTING_OUT)
    if args.check:
        sources = {rel: read(rel) for rel in manifest() if rel.startswith("src/")}
        crossings = check_modules(sources) + check_drawing(sources)
        print("\n".join(crossings), end="\n" if crossings else "")
        if crossings or not compiles(built):
            return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
