#!/usr/bin/env bash
# Lint for the feature random streams (FeatureRng): flags statements that
# make more than one random draw where C++ leaves the order of evaluation
# unspecified (function arguments, operands of + - * / and so on). Such code
# gives different sprites with different compilers (GCC and clang evaluate
# function arguments in opposite orders).
#
#   cpp/tests/verify/lint_rng.sh [files...]      (default: cpp/src/*.cpp)
#
# Draws are calls of .uniform/.range/.below/.chance/.next, of local lambdas
# whose body draws, and of functions taking a FeatureRng& parameter.
# A fork of a stream reads the stream's state, so a draw from a stream and a
# fork of the same stream in one such expression are flagged as well.
# Ordered constructs are fine: separate statements, top-level commas
# (declarators, the comma operator), braced initializer lists, && || and ?:.
# What they order is their own pieces: an expression of && || or ?: that is
# an operand or an argument counts as one draw toward what is around it, so
# "(r.chance(0.5) ? a : b) + r.range(0, 1)" is flagged.
# A statement can be exempted with a trailing comment "// lint-rng: ok".
set -euo pipefail
repo=$(git -C "$(dirname "$0")" rev-parse --show-toplevel)
if (($# == 0)); then
    set -- "$repo"/cpp/src/*.cpp
fi
exec python3 - "$@" <<'EOF'
import re
import sys

DRAW_METHODS = r"\.\s*(?:uniform|range|below|chance|next)\s*\("
DRAWN_FROM = r"(\w+)\s*\.\s*(?:uniform|range|below|chance|next)\s*\("
FORKED = r"(\w+)\s*\.\s*fork\s*\("


def strip(src):
    """Removes comments, string and character literals (keeps line breaks);
    statements carrying a 'lint-rng: ok' comment are blanked."""
    out = []
    i, n = 0, len(src)
    while i < n:
        c = src[i]
        if src.startswith("//", i):
            j = src.find("\n", i)
            j = n if j < 0 else j
            if "lint-rng: ok" in src[i:j]:
                out.append("\x00")  # marker: exempt the statement it ends
            i = j
        elif src.startswith("/*", i):
            j = src.find("*/", i + 2)
            j = n if j < 0 else j + 2
            out.append("\n" * src.count("\n", i, j))
            i = j
        elif c in "\"'":
            j = i + 1
            while j < n and src[j] != c:
                j += 2 if src[j] == "\\" else 1
            out.append(c + c)
            i = j + 1
        else:
            out.append(c)
            i += 1
    return "".join(out)


def statements(code):
    """Yields (first line, last line, text) of every statement (split at ; { })."""
    start, line, start_line = 0, 1, 1
    for i, c in enumerate(code):
        if c in ";{}":
            yield start_line, line, code[start:i]
            start = i + 1
            start_line = line
        elif c == "\n":
            line += 1
            if code[start:i + 1].strip() == "":
                start_line = line
    yield start_line, line, code[start:]


def split_ordered(text, commas=True, deep=True, ordered=True):
    """Splits a statement into pieces whose evaluation order is defined
    relative to each other: &&, ||, ? and : (if `ordered`; at any depth if
    `deep`, else outside every bracket) and top-level commas (if `commas`)."""
    pieces, depth, cur = [], 0, []
    i = 0
    while i < len(text):
        c = text[i]
        if c in "([":
            depth += 1
        elif c in ")]":
            depth = max(0, depth - 1)
        two = text[i:i + 2]
        if ordered and (deep or depth == 0):
            if two in ("&&", "||"):
                pieces.append("".join(cur)); cur = []; i += 2; continue
            if c == "?" or (c == ":" and two != "::" and text[i - 1:i + 1] != "::"):
                pieces.append("".join(cur)); cur = []; i += 1; continue
        if c == "," and depth == 0 and commas:
            pieces.append("".join(cur)); cur = []; i += 1; continue
        cur.append(c)
        i += 1
    pieces.append("".join(cur))
    return pieces


def bracketed(piece):
    """A piece without what its outermost brackets hold, and what they hold:
    "f(a, g(b)) + c[d]" gives "f() + c[]" and ["a, g(b)", "d"]."""
    outside, inners, depth, cur = [], [], 0, []
    for c in piece:
        if c in "([":
            if depth == 0:
                outside.append(c)
                cur = []
            else:
                cur.append(c)
            depth += 1
        elif c in ")]":
            if depth == 0:
                outside.append(c)  # (a statement cut inside brackets, as the head of a for)
                continue
            depth -= 1
            if depth == 0:
                inners.append("".join(cur))
                outside.append(c)
            else:
                cur.append(c)
        else:
            (outside if depth == 0 else cur).append(c)
    if depth > 0:
        inners.append("".join(cur))
    return "".join(outside), inners


def unordered(text, count, top=True):
    """The most draws of `text` whose order C++ leaves open.

    The parts of a statement between its top-level commas (declarators, the
    comma operator) are evaluated in order, and so are the pieces of an
    expression between &&, ||, ? and :, so together such pieces count as one
    draw toward what is around them. Within a piece nothing is ordered: its
    own draws, and what its brackets hold, the arguments of a call among
    them. "(r.chance(0.5) ? a : b) + r.range(0, 1)" has two, and so has
    "f(c ? r.range(0, 1) : 0, r.range(0, 1))"."""
    parts = split_ordered(text, commas=True, deep=False, ordered=False)
    counts = []
    for part in parts:
        worst = total = 0
        for piece in split_ordered(part, commas=False, deep=False):
            outside, inners = bracketed(piece)
            draws = count(outside) + sum(unordered(inner, count, top=False) for inner in inners)
            worst = max(worst, draws)
            total += draws
        counts.append(max(worst, min(1, total)))
    # the parts of a statement come in order; the arguments in brackets do not
    return max(counts) if top else sum(counts)


def main(files):
    bad = 0
    for path in files:
        src = open(path, encoding="utf-8").read()
        code = strip(src)
        # drawing helpers: lambdas whose body draws, functions taking FeatureRng&
        helpers = set()
        for m in re.finditer(r"\b(?:auto|const auto)\s+(\w+)\s*=\s*\[[^\]]*\]\s*\([^)]*\)[^{]*\{([^{}]*)\}", code):
            if re.search(DRAW_METHODS, m.group(2)):
                helpers.add(m.group(1))
        for m in re.finditer(r"\b(\w+)\s*\(([^()]*\bFeatureRng\s*&[^()]*)\)\s*(?:const\s*)?\{", code):
            helpers.add(m.group(1))
        helper_re = re.compile(r"(?<![\w.])(?:%s)\s*\(" % "|".join(sorted(helpers))) if helpers else None
        # "// lint-rng: ok" exempts the statement ending on (or spanning) that line
        exempt = {k + 1 for k, l in enumerate(code.split("\n")) if "\x00" in l}
        for first, last, text in statements(code):
            if any(k in exempt for k in range(first, last + 1)):
                continue
            if re.match(r"\s*(?:auto|const auto)\s+\w+\s*=\s*\[", text):
                continue  # a lambda definition itself
            def count(piece):
                return len(re.findall(DRAW_METHODS, piece)) + (len(helper_re.findall(piece)) if helper_re else 0)

            draws = unordered(text, count)
            if draws > 1:
                snippet = " ".join(text.split())[:110]
                print(f"{path}:{first}: {draws} random draws in one unordered expression: {snippet}")
                bad += 1
                continue
            for piece in split_ordered(text):
                both = set(re.findall(DRAWN_FROM, piece)) & set(re.findall(FORKED, piece))
                if both:
                    snippet = " ".join(piece.split())[:110]
                    print(f"{path}:{first}: {', '.join(sorted(both))} is drawn from and forked in one unordered expression: {snippet}")
                    bad += 1
    if bad:
        print(f"lint_rng: {bad} problem(s)")
        return 1
    print(f"lint_rng: {len(files)} file(s) OK")
    return 0


sys.exit(main(sys.argv[1:]))
EOF
