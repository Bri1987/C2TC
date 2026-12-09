"""Check TrustC targets against the current TranslationRule JSON shape."""
import argparse
import json
from pathlib import Path
import re
from generate_ir import binding_header

ROOT = Path(__file__).resolve().parents[1]


def type_info(info):
    assert isinstance(info, dict) and isinstance(info.get('type'), str) and info['type']
    assert not (info.get('is_refcount_pointer') and info.get('is_unsafe_pointer'))
    assert set(info) <= {'type', 'is_refcount_pointer', 'is_unsafe_pointer', 'include'}


def fragments(body, arity):
    assert isinstance(body, list)
    for item in body:
        assert isinstance(item, dict) and len(item) == 1
        kind, value = next(iter(item.items()))
        if kind == 'text':
            assert isinstance(value, str)
        elif kind == 'placeholder':
            assert isinstance(value['arg'], int) and 0 <= value['arg'] < arity
            assert set(value) == {'arg'}
        else:
            assert kind == 'va_args' and value is True


def check(rules_dir):
    count = 0
    for path in sorted(rules_dir.glob('*/ir_*.json')):
        target_source = ROOT / path.parent.name / 'src.c'
        if path.parent.name in ('builtin_types', 'ip', 'socket', 'time'):
            declarations = re.findall(r'^typedef .*\b(t\d+);$', target_source.read_text(), re.M)
            rules = set()
            for model_ir in path.parent.glob('ir_*.json'):
                rules.update(json.loads(model_ir.read_text()))
            assert set(declarations) == {name for name in rules if name.startswith('t')}
        for name, rule in json.loads(path.read_text()).items():
            assert re.fullmatch('[ft][0-9]+', name), (path, name)
            assert 'function' not in rule, 'obsolete function-only target binding'
            origin, line = rule['_origin'].rsplit(':', 1)
            declaration = (ROOT.parent / origin).read_text().splitlines()[int(line) - 1]
            binding = ROOT / path.parent.name / f'bindings_{path.stem.removeprefix("ir_")}.tc'
            # 真实编译已校验该 include；允许直接依赖原生系统头，不强制另建转发 .th。
            assert rule['include'] == binding_header(binding), (path, name)
            assert ROOT.parent / origin == binding, (path, name, origin)
            assert re.search(r'\bC2TC_(?:EXTERN_|TYPE_|OPAQUE_TYPE_|VALUE_|TYPED_VALUE_|PLACE_|VARIADIC_|TEMPLATE_|EXPR_|BORROWED_)?RULE\(' + name + r'\s*,', declaration), (path, name, rule['_origin'])
            if name.startswith('t'):
                if 'generic' in rule:
                    assert isinstance(rule['generic'], int) and rule['generic'] > 0
                if 'byte_repr' in rule:
                    assert isinstance(rule['byte_repr'], str) and rule['byte_repr']
                type_info({k: v for k, v in rule.items()
                           if k not in {'_origin', 'init', 'generic', 'owned_record',
                                        'native_record', 'byte_repr'}})
            else:
                params = rule['params']
                assert set(params) == {f'a{i}' for i in range(len(params))}
                for param in params.values():
                    type_info(param)
                type_info(rule['return_type'])
                fragments(rule['body'], len(params))
            count += 1
    assert count > 0, 'no target IR entries found'
    print(f'TrustC target IR: {count} entries checked')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--rules-dir', type=Path, required=True)
    check(parser.parse_args().rules_dir)
