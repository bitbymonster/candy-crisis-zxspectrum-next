"""Helpers for porting the original's files (used while porting, kept for reference): exact
replacements that must match once, and a whole function replaced by name."""


def edit(path, pairs):
    s = open(path).read()
    for old, new in pairs:
        n = s.count(old)
        assert n == 1, f"{path}: {n} matches for {old[:60]!r}"
        s = s.replace(old, new)
    open(path, "w").write(s)


def replace_func(path, signature, new):
    """The function whose definition starts with signature (at the start of a line), to the
    first "\\n}\\n" after it, replaced by new."""
    s = open(path).read()
    i = s.index("\n" + signature) + 1
    j = s.index("\n}\n", i) + 3
    s = s[:i] + new.rstrip("\n") + "\n" + s[j:]
    open(path, "w").write(s)
