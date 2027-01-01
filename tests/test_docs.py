"""
Keeps the documentation honest: runs the code in docs/classes, and checks the links of all markdown files.

usage:
  test_docs.py generate <docs> <output.cpp>  make a program out of the C++ code of all pages
  test_docs.py cpp <docs> <program>          run it, one page at a time
  test_docs.py python <docs>                 run the python code. Skipped if there is no numpy
  test_docs.py links <root of the project>   check links, and that the index has every class

All blocks of a page that have the same language are a single program, so later ones can use what earlier ones declared.
Those marked as "```cpp norun" are left out: they need a radio, or only show what something looks like. A block inside
of "<!-- test cpp ... -->" runs as well, but isn't shown to the reader.
"""

import importlib.util
import json
import os
import random
import re
import socket
import subprocess
import sys
import tempfile
from pathlib import Path

SKIPPED = 77  # exit code, known to ctest

#: types that aren't worth a line in the index, as they only mean something inside of another class
NESTED = {"line", "values"}


def get_blocks(page, language):
    """(line number, code) of every block of a page that should run"""
    blocks = []
    end, code, start, wanted = None, [], 0, False
    for number, line in enumerate(page.read_text().splitlines(), 1):
        if end is None:
            if match := re.fullmatch(r"```(\w*) *(norun)?", line):
                end, code, start, wanted = "```", [], number + 1, match[1] == language and not match[2]
            elif match := re.fullmatch(r"<!-- test (\w+)", line):
                end, code, start, wanted = "-->", [], number + 1, match[1] == language
        elif line == end:
            if wanted:
                blocks.append((start, "\n".join(code)))
            end = None
        else:
            code.append(line)
    assert end is None, f"{page}:{start}: block doesn't end"
    return blocks


def get_pages(docs, language):
    return [(page, blocks) for page in sorted(Path(docs).glob("*.md")) if (blocks := get_blocks(page, language))]


def generate(docs, output):
    """a function for each page. Ports are replaced, as the ones in the pages may be in use"""
    includes, functions, names = [], [], []
    for page, blocks in get_pages(docs, "cpp"):
        body = []
        for start, code in blocks:
            body.append(f'#line {start} "{page.resolve()}"')
            for line in code.splitlines():
                if line.startswith("#include"):
                    includes.append(line)
                    line = ""
                line = re.sub(r"\bport=(\d+)", r'port=" + doc_port(\1) + "', line)
                body.append(re.sub(r"\bport = (\d+)", r"port = std::stoi(doc_port(\1))", line))
        names.append(page.stem)
        functions.append(f"static void page_{page.stem}() {{\n" + "\n".join(body) + "\n}\n")
    Path(output).write_text(
        "// generated from docs/classes by test_docs.py\n"
        + "\n".join(dict.fromkeys(includes))
        + "\n#include <cstdlib>\n#include <iostream>\n#include <string>\n"
        + "#undef NDEBUG // also in release builds\n#include <cassert>\n"
        + 'static std::string doc_port(int port) { return std::to_string(std::atoi(std::getenv("DOC_PORT")) + port % 100); }\n'
        + "\n".join(functions)
        + "int main(int argc, char** argv) {\n    const std::string page = argc > 1 ? argv[1] : \"\";\n"
        + "".join(f'    if (page == "{name}") {{ page_{name}(); return 0; }}\n' for name in names)
        + '    std::cerr << "no such page: " << page << "\\n";\n    return 1;\n}\n'
    )


def find_ports():
    """the first of several free ports"""
    while True:
        port = random.randrange(20000, 30000)
        try:
            for offset in range(20):
                with socket.socket() as s:
                    s.bind(("127.0.0.1", port + offset))
            return port
        except OSError:
            pass


def run(docs, language, get_command):
    """run every page in an empty directory, using virtual SDRs only"""
    failed = []
    for page, _ in get_pages(docs, language):
        with tempfile.TemporaryDirectory() as directory:
            config = Path(directory, "config.json")
            config.write_text(json.dumps({"ALLOW_VIRTUAL": True, "FORCE_VIRTUAL": True}))
            port = find_ports()
            env = {**os.environ, "MANTIS_CONFIG_FILE": str(config), "DOC_PORT": str(port)}
            result = subprocess.run(
                get_command(page, directory, port), cwd=directory, env=env, capture_output=True, text=True, timeout=60
            )
            print(f"=== {page.name}: {result.returncode}", result.stdout, result.stderr, sep="\n")
            if result.returncode != 0:
                failed.append(page.name)
    assert not failed, failed


def run_cpp(docs, program):
    run(docs, "cpp", lambda page, directory, port: [program, page.stem])


def run_python(docs):
    if importlib.util.find_spec("numpy") is None:
        print("SKIPPED: no numpy")
        sys.exit(SKIPPED)

    def get_command(page, directory, port):
        lines = []
        for start, code in get_blocks(page, "python"):
            lines += [""] * (start - 1 - len(lines)) + code.splitlines()  # errors have the line of the page
        code = re.sub(r"\bport=(\d+)", lambda match: f"port={port + int(match[1]) % 100}", "\n".join(lines))
        script = Path(directory, page.stem + "_page.py")
        script.write_text(code)
        return [sys.executable, str(script)]

    run(docs, "python", get_command)


def get_anchors(path):
    """what GitHub turns the headings of a file into"""
    anchors, in_code = set(), False
    for line in path.read_text().splitlines():
        if line.lstrip().startswith("```"):
            in_code = not in_code
        elif not in_code and (match := re.match(r"#+ +(.*)", line)):
            text = re.sub(r"\[([^]]*)]\([^)]*\)", r"\1", match[1]).strip().lower()
            anchor = re.sub(r"[^\w\- ]", "", text).replace(" ", "-")
            number = 0
            while (unique := anchor + (f"-{number}" if number else "")) in anchors:
                number += 1
            anchors.add(unique)
    return anchors


def check_links(root):
    problems = []
    for path in [*root.glob("*.md"), *root.glob("docs/**/*.md")]:
        text = re.sub(r"^```.*?^```", "", path.read_text(), flags=re.M | re.S)
        text = re.sub(r"`[^`\n]*`", "", text)  # code such as [&](auto) isn't a link. Text of links may be code
        for target in re.findall(r"]\(([^)\s]+)\)", text):
            if re.match(r"\w+:", target):  # another site
                continue
            name, _, anchor = target.partition("#")
            file = (path.parent / name).resolve() if name else path
            if not file.exists():
                problems.append(f"{path}: no such file: {target}")
            elif anchor and anchor not in get_anchors(file):
                problems.append(f"{path}: no such heading: {target}")
    return problems


def check_index(root):
    """every class that someone may come across has to be in the index, and every page has to be linked from it"""
    docs = root / "docs/classes"
    index = (docs / "README.md").read_text()
    sources = [
        path
        for directory in ("include", "src", "engine", "tui", "app")
        for path in (root / directory).rglob("*")
        if path.suffix in (".h", ".cpp")
    ]
    names = set()
    for path in sources:
        depth = 4 if path.suffix == ".h" else 8  # deeper ones belong to another class
        pattern = rf"^ {{0,{depth}}}(?:template <[^>]*> )?(?:class|struct|enum class) (?:MANTIS_API )?(\w+)[^;]*$"
        names |= set(re.findall(pattern, path.read_text(), flags=re.M))
    problems = [f"{name} isn't in the index" for name in sorted(names - NESTED) if not re.search(rf"\b{name}\b", index)]
    pages = {page.name for page in docs.glob("*.md")} - {"README.md"}
    return problems + [f"{page} isn't linked from the index" for page in sorted(pages) if f"]({page}" not in index]


def main():
    mode, *args = sys.argv[1:]
    if mode == "links":
        root = Path(args[0]).resolve()
        problems = check_links(root) + check_index(root)
        assert not problems, "\n" + "\n".join(problems)
    else:
        {"generate": generate, "cpp": run_cpp, "python": run_python}[mode](*args)


if __name__ == "__main__":
    main()
