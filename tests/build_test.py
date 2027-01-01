"""Tests for what build/build.py checks about the sources. build/build.py --test runs it."""
import contextlib
import io
import os
import re
import sys
import tempfile
import unittest
import unittest.mock

sys.path.insert(0, os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "build"))
import build


class Modules(unittest.TestCase):
    def test_a_feature_cannot_reach_into_a_module(self):
        found = build.check_modules({"src/lyrics/x.cpp": "int a;\nauto w = Weather::Fetch(s, 0);\n"})
        self.assertEqual(len(found), 1)
        self.assertIn("src/lyrics/x.cpp:2", found[0])

    def test_the_state_is_for_everyone(self):
        self.assertEqual(build.check_modules({"src/lyrics/x.cpp": "float t = state.weather->temperature;\nTab::Weather;\nIslandWeather::Look l;\n"}), [])

    def test_a_module_may_use_itself_and_the_shared_code_may_use_it(self):
        self.assertEqual(build.check_modules({"src/weather/x.cpp": "Weather::Fetch(s, 0);", "src/render/x.cpp": "Weather::View v;"}), [])

    def test_comments_do_not_count(self):
        self.assertEqual(build.check_modules({"src/lyrics/x.cpp": "// like Weather::Fetch\n"}), [])


class Boundaries(unittest.TestCase):
    def test_each_source_and_generated_fragment_appears_once(self):
        files = {"src/core/model.cpp"}
        entries = ["generated/setting_values.cpp", *files, "generated/read_settings.cpp"]
        self.assertEqual(build.check_manifest(entries, files), [])
        for broken in (entries[1:], entries + entries[:1], entries + ["src/extra.cpp"], entries[::2]):
            self.assertTrue(build.check_manifest(broken, files))

    def test_only_the_store_exposes_mutable_state(self):
        code = "auto& state = StateStore ::\n app;"
        self.assertEqual(build.check_state({"src/core/state_store.cpp": code}), [])
        self.assertTrue(build.check_state({"src/tools/view.cpp": code}))
        self.assertEqual(build.check_state({"src/tools/view.cpp": "return StateStore::OnWindowThread().tools;"}), [])

    def test_reducers_return_effects(self):
        path = "src/audio/events.cpp"
        for call in ("RunEffect(e)", "g_audioWork . Post(work)", "Tasks::Run(task)", "PostEvent(e)", "Send(e)", "Wh_SetIntValue(k, 1)"):
            self.assertTrue(build.check_state({path: call}))
            self.assertEqual(build.check_state({"src/core/effects.cpp": call}), [])
        self.assertEqual(build.check_state({path: '/* Send(e) */ return {.effects = {SetMute{true}}}; // PostEvent(e)\n'
                                                   'auto example = R"(RunEffect(e))";'}), [])

    def test_tab_indented_testing_markers(self):
        code = "a\n\t// @testing\n\tdebug();\n\t// @end testing\nb\n"
        self.assertEqual(build.pick(code, False), "a\nb\n")
        self.assertEqual(build.pick(code, True), "a\n\tdebug();\nb\n")


class DrawingKitTest(unittest.TestCase):
    def test_a_view_with_a_color_of_its_own_is_listed(self):
        found = build.check_drawing({"src/weather/view.cpp": "int a;\nfill(D2D1::ColorF(1, 1, 1, 1));\n", "src/media/x.cpp": "auto c = D2D1::ColorF(0);"})
        self.assertEqual([line.split(": ")[0] for line in found], ["src/weather/view.cpp:2", "src/media/x.cpp:1"])

    def test_the_kit_itself_may(self):
        self.assertEqual(build.check_drawing({"src/ui/island_ui.cpp": "D2D1::ColorF(1, 1, 1, a)", "src/render/render_core.cpp": "D2D1::ColorF(0)"}), [])

    def test_type_names_and_comments_do_not_count(self):
        self.assertEqual(build.check_drawing({"src/media/x.cpp": "D2D1_COLOR_F c = IslandUI::White(1);\n// D2D1::ColorF(0)\n"}), [])


class QuickTests(unittest.TestCase):
    def test_only_those_that_need_a_screen_are_left_out(self):
        self.assertEqual(set(build.TESTS) - set(build.quick_tests()), {"tests/text_motion_test.cpp", "tests/shots_test.cpp", "tests/motion_test.cpp", "tests/loop_test.cpp", "tests/clicks_test.cpp", "tests/random_test.cpp"})


class Stages(unittest.TestCase):
    def test_what_is_compiled_ahead_and_the_rest_are_all_a_test_needs(self):
        order = build.manifest()
        self.assertEqual(sorted(build.STAGES, key=order.index), list(build.STAGES))
        for test, last in build.TESTS.items():
            if stage := build.stage_for(test):
                ahead = build.joined(order[: order.index(stage) + 1], testing=True)
                self.assertEqual(ahead + build.sources_for(test, last, stage).removeprefix("namespace {\n"), build.sources_for(test, last), test)


class Lines(unittest.TestCase):
    def test_every_line_of_a_test_keeps_its_number(self):
        for test in build.TESTS:
            for part in build.test_text(test).split('#line 1 "')[1:]:
                file, text = part.split('"\n', 1)
                self.assertEqual(text, build.read(file), test)


class Arguments(unittest.TestCase):
    def test_what_does_not_go_together_writes_nothing(self):
        for line in ("--quick", "--x86", "--fuzz 0", "--test --shots", "--verify --check", "--install --verify", "--install --testing --check", "--test menu --quick"):
            with self.subTest(line), unittest.mock.patch.object(sys, "argv", ["build.py", *line.split()]), \
                 unittest.mock.patch.object(build, "stitch") as stitch, contextlib.redirect_stderr(io.StringIO()):
                self.assertRaises(SystemExit, build.main)
                stitch.assert_not_called()


class Install(unittest.TestCase):
    def test_only_the_compiler_options_differ(self):
        text = build.stitch()
        lines = list(zip(text.splitlines(), build.unoptimized(text).splitlines(), strict=True))
        self.assertEqual([new for old, new in lines if old != new], [old + " -O0" for old, _ in lines if old.startswith("// @compilerOptions")])

    def test_it_installs_the_build_that_is_asked_for(self):
        for line, menu in (("--install", False), ("--install --testing", True)):   # the folder is in the repo: the temp one may be on another drive
            with self.subTest(line), tempfile.TemporaryDirectory(dir=build.ROOT) as folder, unittest.mock.patch.object(sys, "argv", ["build.py", *line.split()]), \
                 unittest.mock.patch.multiple(build, OUT=os.path.join(folder, "mod.wh.cpp"), TESTING_OUT=os.path.join(folder, "testing.wh.cpp")), \
                 unittest.mock.patch.object(build, "install", return_value=True) as install, contextlib.redirect_stdout(io.StringIO()):
                self.assertEqual(build.main(), 0)
                self.assertEqual("src/menus/test_menu.cpp" in install.call_args.args[0], menu)

    def test_the_headers_are_all_there(self):
        self.assertEqual(build.windows_headers().count("#include"), build.read("src/prelude/includes.cpp").count("#include"))


class Parts(unittest.TestCase):
    def test_every_part_is_run(self):
        loop = build.read("tests/loop_test.cpp").split("kParts[])() = {", 1)[1].split("};", 1)[0]
        self.assertEqual(build.PARTS["tests/loop_test.cpp"], len(loop.split(",")))
        motion = build.read("tests/motion_test.cpp").split("kParts[])() = {", 1)[1].split("};", 1)[0]
        self.assertEqual(build.PARTS["tests/motion_test.cpp"], len(motion.split(",")))
        clicks = re.findall(r"only == (\d+)\)", build.read("tests/clicks_test.cpp"))
        self.assertEqual(build.PARTS["tests/clicks_test.cpp"], max(map(int, clicks)) + 1)
        shots = build.read("tests/shots_test.cpp").split("kParts[] = {{", 1)[1].split("{TheReadmes}", 1)[0]
        self.assertEqual(build.PARTS["tests/shots_test.cpp"], shots.count("}"))
        every = build.read("tests/shots_test.cpp").split("kParts[] = {", 1)[1].split("};", 1)[0]
        with unittest.mock.patch.dict(build.PARTS), unittest.mock.patch.object(build, "run_tests", return_value=False), \
             unittest.mock.patch.object(build.shutil, "rmtree"):
            build.draw_readmes()
            self.assertEqual(build.PARTS["tests/shots_test.cpp"], every.count("}"))

    def test_a_part_has_the_name_of_what_it_runs(self):
        names = [build.part_name(f"tests/{test}_test.cpp", i) for test, i in (("shots", 1), ("loop", 5), ("clicks", 3), ("tools", 0))]
        self.assertEqual(names, ["shots_test, TheAlerts", "loop_test, ShowLyricsKeepsItOpenForAWhile(true)", "clicks_test, part 3", "tools_test"])


class Flags(unittest.TestCase):
    def test_the_mod_is_built_with_all_that_its_header_asks_for(self):
        with unittest.mock.patch.object(build.os.path, "exists", return_value=True):
            _, flags, libs = build.toolchain()
        asked = next(line for line in build.read("mod/metadata.txt").splitlines() if "@compilerOptions" in line).split()[1:]
        self.assertEqual(sorted(flags[2:] + libs), sorted(asked))

    def test_without_the_compiler_nothing_passes(self):
        with unittest.mock.patch.object(build, "toolchain", return_value=None):
            self.assertFalse(build.compiles([build.OUT]))


class LocalPictures(unittest.TestCase):
    def test_all_mean_the_same_folder(self):
        folder = os.path.relpath(build.SHOTS, build.ROOT)
        self.assertIn('L"' + folder.replace(os.sep, "\\\\") + '\\\\"', build.read("tests/shots_test.cpp"))
        self.assertIn("/" + folder.replace(os.sep, "/") + "/", build.read(".gitignore").splitlines())

    def test_a_new_copy_has_none(self):
        with unittest.mock.patch.object(build, "SHOTS", os.path.join(build.ROOT, "no such folder")):
            self.assertFalse(build.has_shots())


class KeptPictures(unittest.TestCase):
    def test_only_the_named_ones_are_kept(self):
        with tempfile.TemporaryDirectory() as folder:
            changed, shots = os.path.join(folder, "changed"), os.path.join(folder, "shots")
            os.makedirs(os.path.join(changed, "before-and-after")), os.makedirs(shots)
            for name in ("alert_1", "alert_2", "clock"):
                with open(os.path.join(changed, f"{name}.png"), "w") as f:
                    f.write("new")
            with unittest.mock.patch.object(build, "CHANGED", changed), unittest.mock.patch.object(build, "SHOTS", shots), \
                 contextlib.redirect_stdout(io.StringIO()) as said:
                self.assertFalse(build.keep_shots(["clock", "clocks"]))   # one is wrong: none is kept
                self.assertEqual(os.listdir(shots), [])
                self.assertTrue(build.keep_shots(["alert_*"]))
                self.assertEqual(sorted(os.listdir(shots)), ["alert_1.png", "alert_2.png"])
                self.assertEqual(build.changed_shots(), ["clock"])
            self.assertIn("Still different: clock", said.getvalue())


class ReadmePictures(unittest.TestCase):
    def test_every_picture_there_is_can_be_drawn_by_name(self):
        there = {os.path.splitext(name)[0] for name in os.listdir(os.path.join(build.ROOT, "docs", "images"))}
        self.assertEqual(build.readme_pictures(), there)

    def test_only_still_ones_leave_no_films_to_join(self):
        with unittest.mock.patch.object(build.shutil, "which", return_value="ffmpeg"):
            self.assertTrue(build.join_films(os.path.join(build.ROOT, "no such folder")))

    def test_a_name_that_is_not_one_draws_nothing(self):
        with unittest.mock.patch.object(build, "run_tests") as run, contextlib.redirect_stdout(io.StringIO()) as said:
            self.assertFalse(build.draw_readmes(["tabs", "wether"]))
        run.assert_not_called()
        self.assertIn("No such picture: wether.", said.getvalue())


class TestMenu(unittest.TestCase):
    TEXT = "a\n// @testing\nb\n// @end testing\nc\n"

    def test_only_the_test_build_has_it(self):
        self.assertEqual(build.pick(self.TEXT, testing=False), "a\nc\n")
        self.assertEqual(build.pick(self.TEXT, testing=True), "a\nb\nc\n")

    def test_the_published_mod_has_no_trace_of_it(self):
        self.assertIn("Test alerts", build.stitch(testing=True))
        for word in ("Test alerts", "TestAlertItems", "AlertTried", "AnimationSpeedItems", "g_testSpeed", "EnterIdleItem", "PretendIdle", "test_menu", "EndRollingFrom", "WaitRollingFrom", "@testing"):
            self.assertNotIn(word, build.stitch())


if __name__ == "__main__":
    unittest.main(verbosity=0)
