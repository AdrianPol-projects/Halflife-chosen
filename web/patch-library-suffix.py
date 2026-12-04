"""Half-Life Chosen, web version: teaches engine/3rdparty/library_suffix (an external submodule) about
Emscripten: XASH_EMSCRIPTEN, platform "emscripten" (the name the game code's CMake uses too).
shortcut: patched at build time, not in the submodule; drop this when upstream library-suffix knows Emscripten."""
import pathlib

root = pathlib.Path(__file__).resolve().parent.parent / 'engine/3rdparty/library_suffix'


def sub(rel, old, new):
    p = root / rel
    s = p.read_text()
    if new in s:
        return
    assert s.count(old) == 1, (rel, old)
    p.write_text(s.replace(old, new))


sub('include/build.h', '\t#elif defined __wasi__\n', '\t#elif defined __EMSCRIPTEN__\n\t\t#define XASH_EMSCRIPTEN 1\n\t#elif defined __wasi__\n')
sub('include/buildenums.h', '#define PLATFORM_PS4        20\n', '#define PLATFORM_PS4        20\n#define PLATFORM_EMSCRIPTEN 21\n')
sub('include/buildenums.h', '#elif XASH_PS4\n\t#define XASH_PLATFORM PLATFORM_PS4\n',
    '#elif XASH_PS4\n\t#define XASH_PLATFORM PLATFORM_PS4\n#elif XASH_EMSCRIPTEN\n\t#define XASH_PLATFORM PLATFORM_EMSCRIPTEN\n')
sub('src/library_suffix.c', '\tcase PLATFORM_PS4:\n\t\treturn "ps4";\n',
    '\tcase PLATFORM_PS4:\n\t\treturn "ps4";\n\tcase PLATFORM_EMSCRIPTEN:\n\t\treturn "emscripten";\n')
print('library_suffix: Emscripten added')
