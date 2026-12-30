#!/usr/bin/env python3
# Pekka Pirila's sports timekeeping program (Finnish: tulospalveluohjelma)
# Copyright (C) 2015 Pekka Pirila
# Licensed under the GNU General Public License v3 or later.
"""Validates the REST API descriptions and generates their JSON forms
(requirements V-SPEC-2, V-SPEC-6, V-TST-6, V-TST-7).

Sources: doc/api/openapi.yaml, doc/api/asyncapi.yaml (the only hand-edited
form). Generated: doc/api/gen/openapi.json, doc/api/gen/asyncapi.json and
the page of GET /api/docs, doc/api/gen/docs.html (V-SPEC-6). The programs
embed the YAML sources and the generated files as RCDATA resources
(TPsource/V52/Tp/RestApi.rc), so a running program serves the descriptions
of its own build.

Checks, all of which must pass:
  a) openapi.yaml against the OpenAPI 3.1 schema (openapi-spec-validator),
     asyncapi.yaml against the AsyncAPI 3.0.0 schema (tools/schemas/);
  b) lint rules from tools/saannot.json: operationId, summary or
     description, x-roles, error responses, unique ids, every $ref resolves,
     no mapping key without a value (YAML slip);
  c) every example against its schema (format date-time is checked);
  d) info.version of both equals REST_API_VERSION in Tp/RestService.h;
  e) installed tool versions equal tools/requirements.lock (same result
     on every machine);
  f) (tarkista) the generated files equal a fresh generation.

Usage, from the repository root:
  python -I doc/api/tools/kuvaukset.py tarkista   # checks only; build and CI
  python -I doc/api/tools/kuvaukset.py tuota      # checks, then writes doc/api/gen/
Exit status 0 = ok, 1 = check failed, 2 = tool missing or wrong version.
"""

import json
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
API = os.path.dirname(HERE)
ROOT = os.path.dirname(os.path.dirname(API))
GEN = os.path.join(API, 'gen')
SOURCES = ('openapi', 'asyncapi')
SERVICE_H = os.path.join(ROOT, 'TPsource', 'V52', 'Tp', 'RestService.h')


def fail_tools(msg):
    sys.stderr.write('kuvaukset.py: %s\n' % msg)
    sys.stderr.write('Install the locked tools: python -m pip install -r doc/api/tools/requirements.lock\n')
    sys.exit(2)


def check_tools():
    """e) The installed packages must be exactly the locked versions."""
    try:
        from importlib.metadata import version, PackageNotFoundError
    except ImportError:
        fail_tools('Python 3.8 or newer is needed')
    wrong = []
    with open(os.path.join(HERE, 'requirements.lock'), encoding='utf-8') as f:
        for line in f:
            line = line.split('#', 1)[0].strip()
            if not line:
                continue
            name, want = line.split('==')
            try:
                have = version(name)
            except PackageNotFoundError:
                have = None
            if have != want:
                wrong.append('%s: locked %s, installed %s' % (name, want, have or 'none'))
    if wrong:
        fail_tools('tool versions differ from requirements.lock:\n  ' + '\n  '.join(wrong))


def yaml_loader():
    """YAML loader close to YAML 1.2 / JSON: only true/false are booleans
    and dates stay strings, so the JSON form equals what the author wrote."""
    import yaml

    class Loader(yaml.SafeLoader):
        pass

    resolvers = {}
    for ch, lst in yaml.SafeLoader.yaml_implicit_resolvers.items():
        resolvers[ch] = [(tag, rx) for tag, rx in lst
                         if tag not in ('tag:yaml.org,2002:bool', 'tag:yaml.org,2002:timestamp')]
    Loader.yaml_implicit_resolvers = resolvers
    Loader.add_implicit_resolver('tag:yaml.org,2002:bool',
                                 re.compile(r'^(?:true|True|TRUE|false|False|FALSE)$'), list('tTfF'))
    return Loader


def load(name, errors):
    import yaml
    path = os.path.join(API, name + '.yaml')
    try:
        with open(path, 'rb') as f:
            raw = f.read()
        return raw, yaml.load(raw.decode('utf-8'), Loader=yaml_loader())
    except (OSError, UnicodeDecodeError, yaml.YAMLError) as e:
        errors.append('%s.yaml: %s' % (name, e))
        return None, None


def short(text, n=300):
    # Validator messages may quote the whole document.
    return text if len(text) <= n else text[:n] + ' ...'


def check_null_keys(name, doc, errors):
    """A mapping key with no value is almost always a YAML slip, e.g. an
    unquoted comma inside an inline mapping ({ description: a, b })."""
    for path, node in walk(doc):
        if isinstance(node, dict):
            for k, v in node.items():
                if v is None and not path.endswith('/examples') and k not in ('default', 'const', 'example'):
                    errors.append('%s %s: key %r has no value (unquoted comma or colon?)' % (name, path, k))


def to_json(doc):
    return json.dumps(doc, ensure_ascii=False, indent=2) + '\n'


def resolve_pointer(doc, ref):
    node = doc
    for part in ref[2:].split('/') if ref != '#' else []:
        part = part.replace('~1', '/').replace('~0', '~')
        if isinstance(node, dict) and part in node:
            node = node[part]
        elif isinstance(node, list) and part.isdigit() and int(part) < len(node):
            node = node[int(part)]
        else:
            return False, None
    return True, node


def walk(node, path=''):
    yield path, node
    if isinstance(node, dict):
        for k, v in node.items():
            for x in walk(v, path + '/' + str(k)):
                yield x
    elif isinstance(node, list):
        for i, v in enumerate(node):
            for x in walk(v, path + '/' + str(i)):
                yield x


def check_refs(name, doc, errors):
    for path, node in walk(doc):
        if isinstance(node, dict) and isinstance(node.get('$ref'), str):
            ref = node['$ref']
            if not ref.startswith('#'):
                errors.append('%s %s: external $ref not allowed: %s' % (name, path, ref))
            elif not resolve_pointer(doc, ref)[0]:
                errors.append('%s %s: $ref does not resolve: %s' % (name, path, ref))


def deref(doc, node):
    seen = 0
    while isinstance(node, dict) and '$ref' in node and seen < 20:
        ok, node = resolve_pointer(doc, node['$ref'])
        seen += 1
        if not ok:
            return {}
    return node


def validate_schemas(name, doc, errors):
    """a) Standard schemas."""
    if name == 'openapi':
        from openapi_spec_validator import validate
        from openapi_spec_validator.validation.exceptions import OpenAPIValidationError
        try:
            validate(doc)
        except OpenAPIValidationError as e:
            errors.append('openapi.yaml: not valid OpenAPI 3.1: %s' % short(str(e).splitlines()[0]))
        except Exception as e:   # the validator raises other types for broken documents
            errors.append('openapi.yaml: not valid OpenAPI 3.1: %s' % short(str(e)))
    else:
        import jsonschema
        with open(os.path.join(HERE, 'schemas', 'asyncapi-3.0.0.json'), encoding='utf-8') as f:
            schema = json.load(f)
        if doc.get('asyncapi') != '3.0.0':
            errors.append('asyncapi.yaml: asyncapi must be 3.0.0, is %r' % doc.get('asyncapi'))
        for e in sorted(jsonschema.Draft7Validator(schema).iter_errors(doc), key=lambda e: list(e.path)):
            errors.append('asyncapi.yaml /%s: not valid AsyncAPI 3.0: %s'
                          % ('/'.join(str(p) for p in e.path), e.message[:300]))


def lint(name, doc, rules, errors):
    """b) Lint rules."""
    r = rules[name]
    ids = {}
    if name == 'openapi':
        features = ((((doc.get('components') or {}).get('schemas') or {}).get(r['feature_schema']) or {})
                    .get('properties') or {})
        for p, item in (doc.get('paths') or {}).items():
            for method, op in item.items():
                if method not in ('get', 'put', 'post', 'delete', 'patch', 'head', 'options'):
                    continue
                where = 'openapi %s %s' % (method.upper(), p)
                for k in r['operation_required']:
                    if k not in op:
                        errors.append('%s: missing %s' % (where, k))
                if not any(op.get(k) for k in r['operation_text']):
                    errors.append('%s: needs summary or description' % where)
                for role in op.get('x-roles') or []:
                    if role not in r['roles']:
                        errors.append('%s: unknown role %r in x-roles' % (where, role))
                # x-feature (V-SPEC-4): a switch that /api/version reports in
                # its features object.
                feat = op.get('x-feature')
                if feat is not None and feat not in features:
                    errors.append('%s: x-feature %r is not a property of %s' % (where, feat, r['feature_schema']))
                oid = op.get('operationId')
                if oid:
                    if oid in ids:
                        errors.append('%s: operationId %s also used at %s' % (where, oid, ids[oid]))
                    ids[oid] = where
                codes = [str(c) for c in (op.get('responses') or {})]
                if (r['error_response_required'] and oid not in r['error_response_exempt']
                        and not any(c[0] in '45' for c in codes)):
                    errors.append('%s: no error response (4xx/5xx) documented' % where)
    else:
        for oid, op in (doc.get('operations') or {}).items():
            where = 'asyncapi operation %s' % oid
            op = deref(doc, op)
            for k in r['operation_required']:
                if k not in op:
                    errors.append('%s: missing %s' % (where, k))
            if not any(op.get(k) for k in r['operation_text']):
                errors.append('%s: needs summary or description' % where)
        for mid, msg in ((doc.get('components') or {}).get('messages') or {}).items():
            msg = deref(doc, msg)
            for k in r['message_required']:
                if k not in msg:
                    errors.append('asyncapi message %s: missing %s' % (mid, k))
    check_refs(name, doc, errors)


def check_examples(name, doc, errors):
    """c) Examples against their schemas, $refs resolved inside the document."""
    import jsonschema
    from referencing import Registry, Resource
    from referencing.jsonschema import DRAFT202012, DRAFT7

    spec = DRAFT202012 if name == 'openapi' else DRAFT7
    cls = jsonschema.Draft202012Validator if name == 'openapi' else jsonschema.Draft7Validator
    registry = Registry().with_resource('urn:doc', Resource.from_contents(doc, default_specification=spec))
    checker = cls.FORMAT_CHECKER

    def check(path, value, schema_ptr):
        v = cls({'$ref': 'urn:doc#' + schema_ptr}, registry=registry, format_checker=checker)
        for e in v.iter_errors(value):
            errors.append('%s %s: example %r does not match its schema: %s'
                          % (name, path, value, e.message[:200]))

    for path, node in walk(doc):
        if not isinstance(node, dict):
            continue
        # Schema objects with JSON Schema "examples" (a list).
        if isinstance(node.get('examples'), list) and ('type' in node or '$ref' in node or 'enum' in node):
            if name == 'asyncapi' and '/messages/' in path and 'payload' in node:
                pass   # message examples are handled below
            else:
                for i, ex in enumerate(node['examples']):
                    check('%s/examples/%d' % (path, i), ex, path)
        # OpenAPI media types and parameters: example / examples{name: {value}}.
        if name == 'openapi' and 'schema' in node:
            sp = path + '/schema'
            if 'example' in node:
                check(path + '/example', node['example'], sp)
            if isinstance(node.get('examples'), dict):
                for k, ex in node['examples'].items():
                    ex = deref(doc, ex)
                    if isinstance(ex, dict) and 'value' in ex:
                        check('%s/examples/%s' % (path, k), ex['value'], sp)
        # AsyncAPI messages: examples[{payload}] against payload.
        if name == 'asyncapi' and 'payload' in node and isinstance(node.get('examples'), list):
            for i, ex in enumerate(node['examples']):
                if isinstance(ex, dict) and 'payload' in ex:
                    check('%s/examples/%d' % (path, i), ex['payload'], path + '/payload')


def check_version(name, doc, errors):
    """d) info.version equals the code constant."""
    with open(SERVICE_H, encoding='utf-8-sig') as f:
        m = re.search(r'#define\s+REST_API_VERSION\s+"([^"]+)"', f.read())
    code = m.group(1) if m else None
    ver = (doc.get('info') or {}).get('version')
    if ver != code:
        errors.append('%s.yaml: info.version %r differs from REST_API_VERSION %r' % (name, ver, code))


APP_MARK = '<!--tp:application-->'
METHODS = ('get', 'put', 'post', 'delete', 'patch', 'head', 'options')
DOCS_STYLE = ('body{font-family:system-ui,sans-serif;margin:1em;max-width:70em;color:#222}'
              'table{border-collapse:collapse;width:100%;margin-bottom:1.5em}'
              'th,td{border:1px solid #ccc;padding:.3em .5em;text-align:left;vertical-align:top}'
              'th{background:#eee}td.m{font-family:monospace;white-space:nowrap}'
              'p.d{color:#555;margin:.2em 0 .5em}')


def docs_page(openapi, asyncapi):
    """V-SPEC-6: the self-contained page of GET /api/docs, built from the
    descriptions at build time and embedded as a resource. The program puts
    its name and version in place of APP_MARK at run time."""
    from html import escape

    def first_line(op):
        text = op.get('summary') or (op.get('description') or '').strip().split('\n')[0]
        return escape(text)

    info = openapi.get('info') or {}
    out = ['<!DOCTYPE html>', '<html lang="en"><head><meta charset="utf-8">',
           '<meta name="viewport" content="width=device-width, initial-scale=1">',
           '<title>%s</title>' % escape(info.get('title', '')),
           '<style>%s</style></head><body>' % DOCS_STYLE,
           '<h1>%s</h1>' % escape(info.get('title', '')),
           '<p>%s, API %s</p>' % (APP_MARK, escape(str(info.get('version', '')))),
           '<p>Descriptions: <a href="/api/v1/openapi.json">OpenAPI (JSON)</a>, '
           '<a href="/api/v1/openapi.yaml">OpenAPI (YAML)</a>, '
           '<a href="/api/v1/asyncapi.json">AsyncAPI (JSON)</a>, '
           '<a href="/api/v1/asyncapi.yaml">AsyncAPI (YAML)</a>.</p>',
           '<p>Roles: the key needs one of the listed roles; "none" needs no key. A safety '
           'key also has the role commentator, and a commentator key the role public. A '
           'request without a key has the anonymous roles of the configuration.</p>']
    groups = {}
    for p, item in (openapi.get('paths') or {}).items():
        for method in METHODS:
            op = item.get(method)
            if not op:
                continue
            tag = (op.get('tags') or ['other'])[0]
            roles = ', '.join(op.get('x-roles') or []) or 'none'
            if op.get('x-feature'):
                roles += ' (feature %s)' % op['x-feature']
            groups.setdefault(tag, []).append(
                '<tr><td class="m">%s</td><td class="m">%s</td><td>%s</td><td>%s</td></tr>'
                % (method.upper(), escape(p), escape(roles), first_line(op)))
    tags = [t for t in (openapi.get('tags') or []) if t.get('name') in groups]
    tags += [{'name': n} for n in groups if n not in [t['name'] for t in tags]]
    out.append('<h2>Operations</h2>')
    for t in tags:
        out.append('<h3>%s</h3>' % escape(t['name']))
        if t.get('description'):
            out.append('<p class="d">%s</p>' % escape(t['description'].strip()))
        out.append('<table><tr><th>Method</th><th>Path</th><th>Roles</th><th>Summary</th></tr>')
        out.extend(groups[t['name']])
        out.append('</table>')

    ainfo = asyncapi.get('info') or {}
    out.append('<h2>WebSocket messages</h2>')
    for ch in (asyncapi.get('channels') or {}).values():
        out.append('<p>%s: <code>%s</code>, AsyncAPI %s.</p>'
                   % (escape(ainfo.get('title', '')), escape(ch.get('address', '')),
                      escape(str(ainfo.get('version', '')))))
    out.append('<table><tr><th>Message</th><th>Direction</th><th>Summary</th></tr>')
    messages = (asyncapi.get('components') or {}).get('messages') or {}
    direction = {}
    for op in (asyncapi.get('operations') or {}).values():
        way = 'server to client' if op.get('action') == 'send' else 'client to server'
        for m in op.get('messages') or []:
            direction[m.get('$ref', '').split('/')[-1]] = way
    for mid, msg in messages.items():
        msg = deref(asyncapi, msg)
        out.append('<tr><td class="m">%s</td><td>%s</td><td>%s</td></tr>'
                   % (escape(mid), direction.get(mid, ''), first_line(msg)))
    out.append('</table>')
    out.append('</body></html>')
    return '\n'.join(out) + '\n'


def main(argv):
    mode = argv[1] if len(argv) > 1 else 'tarkista'
    if mode not in ('tarkista', 'tuota'):
        sys.stderr.write(__doc__)
        return 1
    check_tools()
    with open(os.path.join(HERE, 'saannot.json'), encoding='utf-8') as f:
        rules = json.load(f)

    errors = []
    generated = {}
    docs = {}
    for name in SOURCES:
        raw, doc = load(name, errors)
        if doc is None:
            continue
        validate_schemas(name, doc, errors)
        lint(name, doc, rules, errors)
        check_null_keys(name, doc, errors)
        check_examples(name, doc, errors)
        check_version(name, doc, errors)
        generated[name + '.json'] = to_json(doc)
        docs[name] = doc

    if not errors:
        generated['docs.html'] = docs_page(docs['openapi'], docs['asyncapi'])
        for name, text in generated.items():
            path = os.path.join(GEN, name)
            if mode == 'tuota':
                os.makedirs(GEN, exist_ok=True)
                with open(path, 'w', encoding='utf-8', newline='\n') as f:
                    f.write(text)
            else:
                try:
                    with open(path, encoding='utf-8', newline='') as f:
                        current = f.read()
                except OSError:
                    current = None
                if current != text:
                    errors.append('doc/api/gen/%s is out of date; run: '
                                  'python -I doc/api/tools/kuvaukset.py tuota' % name)

    for e in errors:
        sys.stderr.write('ERROR %s\n' % e)
    if errors:
        sys.stderr.write('kuvaukset.py: %d error(s); the descriptions must be fixed before building.\n'
                         % len(errors))
        return 1
    print('kuvaukset.py %s: openapi.yaml and asyncapi.yaml valid, lint and examples ok, '
          'doc/api/gen up to date' % mode)
    return 0


if __name__ == '__main__':
    sys.exit(main(sys.argv))
