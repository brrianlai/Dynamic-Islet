"""Tests for what build/build.py checks about the sources. build/build.py --test runs it."""
import contextlib
import io
import os
import sys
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


class DrawingKitTest(unittest.TestCase):
    def test_a_view_with_a_colour_of_its_own_is_listed(self):
        found = build.check_drawing({"src/weather/view.cpp": "int a;\nfill(D2D1::ColorF(1, 1, 1, 1));\n", "src/media/x.cpp": "auto c = D2D1::ColorF(0);"})
        self.assertEqual([line.split(": ")[0] for line in found], ["src/weather/view.cpp:2", "src/media/x.cpp:1"])

    def test_the_kit_itself_may(self):
        self.assertEqual(build.check_drawing({"src/ui/island_ui.cpp": "D2D1::ColorF(1, 1, 1, a)", "src/render/render_core.cpp": "D2D1::ColorF(0)"}), [])

    def test_type_names_and_comments_do_not_count(self):
        self.assertEqual(build.check_drawing({"src/media/x.cpp": "D2D1_COLOR_F c = IslandUI::White(1);\n// D2D1::ColorF(0)\n"}), [])


class QuickTests(unittest.TestCase):
    def test_only_those_that_need_a_screen_are_left_out(self):
        self.assertEqual(set(build.TESTS) - set(build.quick_tests()), {"tests/shots_test.cpp", "tests/loop_test.cpp", "tests/clicks_test.cpp"})


class ReadmePictures(unittest.TestCase):
    def test_every_picture_there_is_can_be_drawn_by_name(self):
        there = {os.path.splitext(name)[0] for name in os.listdir(os.path.join(build.ROOT, "docs", "images"))}
        self.assertEqual(build.readme_pictures(), there)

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
        for word in ("Test alerts", "TestAlertItems", "AlertTried", "test_menu", "@testing"):
            self.assertNotIn(word, build.stitch())


if __name__ == "__main__":
    unittest.main(verbosity=0)
