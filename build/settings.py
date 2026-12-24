"""Turns mod/settings.yaml into the C++ that holds and reads the settings.

Every setting's line ends in a note that says which field it becomes:

    - AutoExpand: false             #> mediaAutoExpand
    - SoundVolume: 50               #> toolVolume 0..100
    - RememberTab: '2'              #> rememberTabMin 0..1440 always=-1
    - Position: top-center          #> Position position
    - TimeDisplay: remaining        #> showTotalTime = total
    - ShowSeconds: "off"            #> secondsCollapsed = collapsed both, secondsExpanded = expanded both
    - TimerSound: windows           #> timerSound text
    - SecondZone: ""                #> by hand

The field's type and default come from the setting. "0..100" keeps a number in
range, "always=-1" gives an option's word a value, "Position position" makes an
enum of the options, and "showTotalTime = total" is true for those options.
Settings marked "by hand" are read in src/core/settings_load.cpp. The notes are
left out of the mod itself.
"""
import re

NOTE = re.compile(r"[ \t]*#> *(.*)$")


def without_notes(yaml):
    return "".join(NOTE.sub("", line) + "\n" for line in yaml.splitlines())


class Setting:
    def __init__(self, name, default, note):
        self.name, self.note, self.options = name, note, []
        self.quoted = default[:1] in "'\""
        self.default = default.strip("'\"")


def parse(yaml):
    settings, section = [], None
    for number, line in enumerate(yaml.splitlines(), 1):
        if m := re.match(r"- (\w+):\s*$", line):
            section = m[1]
        elif m := re.match(r"  - (\w+): (.*)$", line):
            note = NOTE.search(m[2])
            if not note:
                raise SystemExit(f"mod/settings.yaml:{number}: {section}.{m[1]} doesn't say which field it is (#> ...)")
            settings.append(Setting(f"{section}.{m[1]}", NOTE.sub("", m[2]).strip(), note[1].strip()))
        elif m := re.match(r"      - ('[^']*'|\"[^\"]*\"|[^:]+): ", line):
            settings[-1].options.append(m[1].strip("'\""))
    return settings


def camel(word):
    return "".join(part.capitalize() for part in re.split(r"[-_ ]", word))


def text(value):
    return 'L"' + value.replace("\\", "\\\\").replace('"', '\\"') + '"'


def generate(yaml):
    """(the struct, the function that reads it)"""
    enums, fields, reads = [], [], []

    def field(kind, name, default, setting, read):
        fields.append(f"    {kind} {name} = {default};   // {setting.name}\n")
        reads.append(f"    s.{name} = {read};\n")

    for s in parse(yaml):
        note = s.note
        key = text(s.name)

        def need(words):
            for word in words:
                if word not in s.options:
                    raise SystemExit(f"mod/settings.yaml: {s.name} has no option \"{word}\"")

        if note == "by hand":
            continue
        if "=" in note and re.match(r"\w+ = ", note):                     # true for some of the options
            for part in note.split(","):
                name, words = (side.strip() for side in part.split("="))
                words = words.split()
                need(words)
                field("bool", name, str(s.default in words).lower(), s,
                      f"OneOf(from.Text({key}), {{{', '.join(map(text, words))}}}, {text(s.default)})")
        elif m := re.fullmatch(r"(\w+) text", note):                      # the option's own word
            field("std::wstring", m[1], text(s.default), s, f"from.Text({key})")
        elif m := re.fullmatch(r"([A-Z]\w*) (\w+)", note):                 # an enum of the options
            enums.append(f"enum class {m[1]} {{ {', '.join(map(camel, s.options))} }};\n")
            pairs = ", ".join(f"{{{text(o)}, {m[1]}::{camel(o)}}}" for o in s.options)
            field(m[1], m[2], f"{m[1]}::{camel(s.default)}", s,
                  f"Word<{m[1]}>(from.Text({key}), {{{pairs}}}, {m[1]}::{camel(s.default)})")
        elif s.default in ("true", "false") and not s.quoted:
            field("bool", note, s.default, s, f"from.Number({key}) != 0")
        else:
            name, *rest = note.split()
            low, high, words = None, None, {}
            for item in rest:
                if m := re.fullmatch(r"(-?[\d.]+?)\.\.(-?[\d.]+)", item):
                    low, high = m[1], m[2]
                else:
                    word, value = item.split("=", 1)
                    words[word] = value
            need(words)
            numeric = [o for o in s.options if o not in words]
            if not s.quoted and re.fullmatch(r"-?\d+", s.default):         # a number typed in
                read = f"from.Number({key})"
                field("int", name, s.default, s, f"std::clamp({read}, {low}, {high})" if low else read)
            elif s.options:                                               # a list of numbers, perhaps with words among them
                if bad := [o for o in numeric if not re.fullmatch(r"-?[\d.]+", o)]:
                    raise SystemExit(f"mod/settings.yaml: {s.name}: nothing says what \"{bad[0]}\" means")
                kind = "float" if "." in "".join(numeric) else "int"
                as_kind = (lambda v: f"{float(v)}f") if kind == "float" else str
                default = words.get(s.default, None) or as_kind(s.default)
                pairs = ", ".join(f"{{{text(w)}, {v}}}" for w, v in words.items())
                number = f"Among<{kind}>(from.Text({key}), {{{pairs}}}, {default}"
                field(kind, name, default, s, f"{number}, {as_kind(low)}, {as_kind(high)})" if low else f"{number})")
            else:
                field("std::wstring", name, text(s.default), s, f"from.Text({key})")

    struct = ("// Made by build/settings.py from mod/settings.yaml.\n" + "".join(enums)
              + "struct SettingValues {\n" + "".join(fields) + "};\n\n")
    read = ("// Made by build/settings.py from mod/settings.yaml.\ntemplate <class Source>\n"
            "void ReadSettingValues(const Source& from, SettingValues& s) {\n" + "".join(reads) + "}\n\n")
    return struct, read
