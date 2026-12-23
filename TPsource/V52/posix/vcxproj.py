#!/usr/bin/env python3
"""Read what the POSIX Makefile needs from a Visual Studio project.

The Windows project files stay the one place that says what goes into each
program, so a source file or a define added there is built the same way here.

    vcxproj.py sources <project.vcxproj>
        The C++ sources, as paths relative to TPsource/V52 with the real case of
        each file name (Windows paths are case-insensitive).
    vcxproj.py defines <project.vcxproj> [Configuration|Platform]
        The preprocessor definitions of that configuration (default Release|Win32)
        as -D options, with UNICODE/_UNICODE or _MBCS from its character set, and
        -funsigned-char if the project compiles with /J (char is unsigned).
    vcxproj.py includes <project.vcxproj> [Configuration|Platform]
        The additional include directories of that configuration as -I options,
        relative to TPsource/V52.
"""
import os
import re
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))


def read(project):
    with open(project, encoding='utf-8-sig', errors='replace') as f:
        return f.read()


def sources(project):
    files = {}
    for d, _, names in os.walk(ROOT):
        for n in names:
            rel = os.path.relpath(os.path.join(d, n), ROOT).replace(os.sep, '/')
            files[rel.lower()] = rel
    base = os.path.dirname(os.path.abspath(project))
    out, missing = [], []
    for inc in re.findall(r'<ClCompile\s+Include="([^"]+)"', read(project)):
        path = os.path.normpath(os.path.join(base, inc.replace('\\', '/')))
        rel = os.path.relpath(path, ROOT).replace(os.sep, '/')
        real = files.get(rel.lower())
        if real is None:
            missing.append(rel)
        elif real not in out:
            out.append(real)
    if missing:
        sys.exit('%s: missing sources: %s' % (project, ' '.join(missing)))
    return out


def condition(config):
    return r"Condition=\"'\$\(Configuration\)\|\$\(Platform\)'=='%s'\"" % re.escape(config)


def clcompile(project, text, config):
    group = re.search(r'<ItemDefinitionGroup\s+%s\s*>(.*?)</ItemDefinitionGroup>' % condition(config), text, re.S)
    if not group:
        sys.exit('%s: no ItemDefinitionGroup for %s' % (project, config))
    m = re.search(r'<ClCompile>(.*?)</ClCompile>', group.group(1), re.S)
    return m.group(1) if m else ''


def includes(project, config='Release|Win32'):
    m = re.search(r'<AdditionalIncludeDirectories>(.*?)</AdditionalIncludeDirectories>',
                  clcompile(project, read(project), config), re.S)
    base = os.path.dirname(os.path.abspath(project))
    out = []
    for d in (m.group(1).split(';') if m else []):
        d = d.strip()
        if not d or d.startswith('%('):
            continue
        path = os.path.normpath(os.path.join(base, d.replace('\\', '/')))
        out.append('-I' + os.path.relpath(path, ROOT).replace(os.sep, '/'))
    return out


def defines(project, config='Release|Win32'):
    text = read(project)
    cond = condition(config)
    clcompile_text = clcompile(project, text, config)
    m = re.search(r'<PreprocessorDefinitions>(.*?)</PreprocessorDefinitions>', clcompile_text, re.S)
    options = re.search(r'<AdditionalOptions>(.*?)</AdditionalOptions>', clcompile_text, re.S)
    unsigned_char = bool(options and re.search(r'(^|\s)/J(\s|$)', options.group(1)))
    names = [d.strip() for d in m.group(1).split(';')] if m else []
    names = [d for d in names if d and not d.startswith('%(')]
    props = re.search(r'<PropertyGroup\s+%s\s+Label="Configuration"\s*>(.*?)</PropertyGroup>' % cond, text, re.S)
    charset = re.search(r'<CharacterSet>(\w+)</CharacterSet>', props.group(1)) if props else None
    if charset and charset.group(1) == 'Unicode':
        names += ['UNICODE', '_UNICODE']
    elif charset and charset.group(1) == 'MultiByte':
        names += ['_MBCS']
    seen = []
    for d in names:
        if d not in seen:
            seen.append(d)
    return ['-D' + d for d in seen] + (['-funsigned-char'] if unsigned_char else [])


if __name__ == '__main__':
    if len(sys.argv) < 3 or sys.argv[1] not in ('sources', 'defines', 'includes'):
        sys.exit(__doc__)
    if sys.argv[1] == 'sources':
        print(' '.join(sources(sys.argv[2])))
    elif sys.argv[1] == 'includes':
        print(' '.join(includes(*sys.argv[2:4])))
    else:
        print(' '.join(defines(*sys.argv[2:4])))
