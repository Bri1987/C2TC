"""从 TrustC 编译器校验的函数、类型与表达式绑定生成 TranslationRule IR。"""
import argparse
import json
from pathlib import Path
import re
import subprocess
import sys

PREFIX = '__c2tc_rule_'
CHECKED_POINTER = re.compile(r'(?:Ptr|ScalarPtr|SlotPtr|ArrayPtr|RecordPtr)<.*>')


def relative_name(path, root, fallback):
    try:
        return path.relative_to(root).as_posix()
    except ValueError:
        return fallback


def binding_header(source):
    # 绑定的第一个目标头同时是生成代码的依赖，不再额外维护模块/头映射。
    root = Path(__file__).resolve().parents[1]
    for header in re.findall(r'^\s*#include\s+["<]([^">]+)[">]', source.read_text(), re.M):
        if header == 'common/bindings.th':
            continue
        local = source.parent / header
        return relative_name(local, root, header) if local.is_file() else header
    raise ValueError(f'no target header in {source}')


def declarations(text):
    # ast-dump-filter 为每个匹配声明分别输出一个 JSON 对象。
    decoder = json.JSONDecoder()
    position = 0
    while position < len(text):
        while position < len(text) and text[position].isspace():
            position += 1
        if position == len(text):
            break
        node, position = decoder.raw_decode(text, position)
        if node.get('kind') in ('TypedefDecl', 'FunctionDecl') and node.get('name', '').startswith(PREFIX):
            yield node


def binding_arguments(data, offset, separators, positions=False):
    # 编译已校验语法；只取宏实参的原文，保留默认值/常量而不复制一份 IR。
    text = data[offset:].decode()
    start = text.index('(') + 1
    begin = start
    depth, result, offsets = 1, [], []
    def append(end):
        raw = text[begin:end]
        left = begin + len(raw) - len(raw.lstrip())
        result.append(raw.strip())
        offsets.append(offset + len(text[:left].encode()))
    tokens = re.finditer(r'"(?:\\.|[^"\\])*"|\'(?:\\.|[^\'\\])*\'|/\*.*?\*/|//[^\n]*|[(),]', text[start:], re.S)
    for token in tokens:
        value = token.group()
        position = start + token.start()
        if value == '(':
            depth += 1
        elif value == ')':
            depth -= 1
            if depth == 0:
                append(position)
                return (result, offsets) if positions else result
        elif value == ',' and depth == 1 and len(result) < separators:
            append(position)
            begin = position + 1
    raise ValueError('unterminated rule binding')


def underlying(node):
    while node['kind'] in ('QualType', 'TypedefType', 'ElaboratedType', 'ParenType') and node.get('inner'):
        node = node['inner'][0]
    return node


def type_info(node):
    semantic = node['type']['qualType']
    # 仅去掉真实类声明已承载的拥有型标记，包括嵌套模板；其他限定符照实保留。
    spelling, pending = semantic, [node]
    while pending:
        current = pending.pop()
        printed = current.get('type', {}).get('qualType', '')
        owned = re.match(r'_Owned (?:struct )?(\w+)', printed)
        if owned and underlying(current)['kind'] in ('RecordType', 'TemplateSpecializationType'):
            name = owned.group(1)
            spelling = re.sub(r'\b_Owned\s+(?:struct\s+)?' + re.escape(name) + r'\b', name, spelling)
        pending.extend(current.get('inner', []))
    spelling = re.sub(r'\s+>', '>', spelling)
    result = {'type': spelling}
    # 对应原 syntactic.rs::pointer_flags；只识别当前内存模型的指针类型。
    if spelling == 'AnyPtr' or CHECKED_POINTER.fullmatch(spelling):
        result['is_refcount_pointer'] = True
    else:
        if underlying(node)['kind'] == 'PointerType':
            result['is_unsafe_pointer'] = True
    return result


def expression_body(function, data, offset):
    arguments, offsets = binding_arguments(data, offset, 3, positions=True)
    body, begin = arguments[3], offsets[3]
    compound, = [n for n in function['inner'] if n['kind'] == 'CompoundStmt']
    # 编译器为拥有型参数插入移动标记和无源位置的析构分支。
    # 仅提取实际正文语句，合成清理不属于目标源代码。
    statements = []
    for node in compound.get('inner', []):
        location = node['range']['begin']
        location = location.get('spellingLoc', location)
        if not location or node['kind'] == 'NullStmt' or (node['kind'] == 'DeclStmt' and location.get('offset', -1) < begin):
            continue
        statements.append(node)
    returned = len(statements) == 1 and statements[0]['kind'] == 'ReturnStmt'
    body = body.rstrip()
    if body.endswith(';'):
        body = body[:-1].rstrip()
    end = begin + len(body.encode())
    params = {n['id']: i for i, n in enumerate(n for n in function['inner'] if n['kind'] == 'ParmVarDecl')}
    uses, pending = {}, list(statements)
    while pending:
        node = pending.pop()
        reference = node.get('referencedDecl', {})
        if node['kind'] == 'DeclRefExpr' and reference.get('id') in params:
            location = node['range']['begin']
            location = location.get('spellingLoc', location)
            position = location.get('offset', -1)
            if not begin <= position < end:
                raise ValueError('parameter reference outside expression binding')
            uses[position] = (location['tokLen'], params[reference['id']])
        if node['kind'] == 'ReturnStmt':
            if node is not statements[-1]:
                raise ValueError('inline expression binding must have a single final return')
            location = node['range']['begin']
            location = location.get('spellingLoc', location)
            position = location['offset']
            if data[position:position + 6] != b'return' or not begin <= position < end:
                raise ValueError('return outside expression binding')
            after = position + 6
            while after < end and data[after:after + 1].isspace():
                after += 1
            uses[position] = (after - position, None)
        pending.extend(node.get('inner', []))
    fragments, cursor = [], begin
    for position, (length, index) in sorted(uses.items()):
        if position > cursor:
            fragments.append({'text': data[cursor:position].decode()})
        if index is not None:
            fragments.append({'placeholder': {'arg': index}})
        cursor = position + length
    if cursor < end:
        fragments.append({'text': data[cursor:end].decode()})
    merged = []
    for fragment in fragments:
        if 'text' in fragment and merged and 'text' in merged[-1]:
            merged[-1]['text'] += fragment['text']
        else:
            merged.append(fragment)
    return merged, not returned


def extract(text, source, header, safety=None):
    result = {}
    data = source.read_bytes()
    root = Path(__file__).resolve().parents[2]
    origin = relative_name(source, root, str(source))
    nodes = list(declarations(text))
    functions = {n['name']: n for n in nodes if n['kind'] == 'FunctionDecl'}
    borrowed = {n['name'][len(PREFIX) + len('borrowed_'):]: n
                for n in nodes if n['name'].startswith(PREFIX + 'borrowed_')}
    array_borrows = {n['name'][len(PREFIX) + len('array_borrow_'):]: n
                     for n in nodes if n['name'].startswith(PREFIX + 'array_borrow_')}
    byte_reprs = {n['name'][len(PREFIX) + len('byte_repr_'):]: n['type']['qualType']
                  for n in nodes if n['name'].startswith(PREFIX + 'byte_repr_')}
    for node in (n for n in nodes if n['kind'] == 'TypedefDecl'):
        name = node['name'][len(PREFIX):]
        if name.startswith(('borrowed_', 'array_borrow_', 'byte_repr_')):
            continue
        category = 'function'
        if name.startswith(('type_', 'value_', 'typedvalue_', 'place_', 'variadic_', 'template_', 'expr_')):
            category, name = name.split('_', 1)
        native = name.startswith('extern_')
        if native:
            name = name[len('extern_'):]
        if not re.fullmatch(r't\d+' if category == 'type' else r'f\d+', name) or name in result:
            raise ValueError(f'invalid or duplicate rule binding: {name}')
        location = node['loc'].get('expansionLoc', node['loc'])
        line = data[:location['offset']].count(b'\n') + 1
        metadata = {'include': header, '_origin': f'{origin}:{line}'}
        if safety is not None and category in ('function', 'template', 'variadic'):
            metadata['is_unsafe_call'] = node['name'] not in safety
        typeof, = node['inner']
        if category in ('type', 'value', 'typedvalue'):
            defaults = category == 'type' and typeof['kind'] == 'TypeOfExprType'
            prototype_value = category == 'typedvalue'
            if defaults or prototype_value:
                prototype, = [n for n in typeof['inner'] if n['kind'] == 'FunctionProtoType']
                target_type = prototype['inner'][0]
            elif category == 'value':
                target_type = typeof['inner'][-1]
            else:
                target_type = typeof
            arguments = binding_arguments(data, location['offset'], 2 if defaults or prototype_value else 1)
            info = type_info(target_type)
            if category == 'type':
                result[name] = {**metadata, **info}
                if name in byte_reprs:
                    result[name]['byte_repr'] = byte_reprs.pop(name)
                if defaults:
                    result[name]['init'] = arguments[2]
                    record = underlying(target_type)
                    if record['kind'] == 'RecordType':
                        if any(n['type']['qualType'].startswith('_Owned ')
                               for n in (target_type, record)):
                            result[name]['owned_record'] = True
                        elif tag := record.get('decl', {}).get('name'):
                            result[name]['native_record'] = tag
            else:
                result[name] = {**metadata, 'params': {}, 'return_type': info,
                                'body': [{'text': arguments[-1]}]}
            continue
        prototype, = [n for n in typeof['inner'] if n['kind'] == 'FunctionProtoType']
        separators = 3 if category == 'expr' else 2 if category == 'template' or name in borrowed else 1
        arguments = binding_arguments(data, location['offset'], separators)
        target = arguments[1]
        return_type, *params = prototype['inner']
        if category == 'variadic':
            if not params or type_info(params[-1])['type'] != 'Slice<VaArg>':
                raise ValueError(f'{name}: variadic target must end in Slice<VaArg>')
            params.pop()
        body = [{'text': target + '('}]
        for i in range(len(params)):
            if i:
                body.append({'text': ', '})
            body.append({'placeholder': {'arg': i}})
        if category == 'variadic':
            if params:
                body.append({'text': ', '})
            body.extend([{'va_args': True}, {'text': ')'}])
        elif params:
            body.append({'text': ')'})
        else:
            body[0]['text'] += ')'
        result[name] = {**metadata,
                        'params': {'a' + str(i): type_info(p) for i, p in enumerate(params)},
                        'return_type': type_info(return_type), 'body': body}
        if category == 'place':
            result_type = result[name]['return_type']
            if (params or native or not result_type.get('is_refcount_pointer')
                    or not result_type['type'].startswith('Ptr<')
                    or (safety is not None and node['name'] not in safety)):
                raise ValueError(f'{name}: place getter must be safe and return Ptr<T>')
            result[name]['returns_place'] = True
        if name in borrowed:
            alternative = borrowed[name]
            prototype, = [n for n in alternative['inner'][0]['inner']
                          if n['kind'] == 'FunctionProtoType']
            borrowed_result, *borrowed_params = map(type_info, prototype['inner'])
            types = list(result[name]['params'].values())
            if (category != 'function' or native or safety is None
                    or node['name'] not in safety or alternative['name'] not in safety
                    or not types or len(types) != len(borrowed_params)
                    or borrowed_result != result[name]['return_type']
                    or any(not CHECKED_POINTER.fullmatch(owned['type'])
                           or ''.join(borrow['type'].replace('_Owned ', '').split())
                           != 'const' + ''.join(owned['type'].split()) + '*_Borrow'
                           for owned, borrow in zip(types, borrowed_params))):
                raise ValueError(f'{name}: borrowed rule must be safe and take const checked pointer borrows')
            entry = arguments[2]
            if not re.fullmatch(r'[A-Za-z_]\w*', entry):
                raise ValueError(f'{name}: expected a function name for borrowed rule')
            result[name]['borrowed_function'] = entry
        if category != 'expr' and not native:
            result[name]['is_function_call'] = True
        if native:
            result[name].update(body=[], is_extern=True)
        if category == 'expr':
            body, statements = expression_body(functions[PREFIX + 'exprfn_' + name], data, location['offset'])
            result[name]['body'] = body
            if statements:
                result[name]['multi_statement'] = True
    if byte_reprs:
        raise ValueError(f'byte representation without a type rule: {sorted(byte_reprs)}')
    for name, binding in array_borrows.items():
        rule = result.get(name)
        prototype, = [n for n in binding['inner'][0]['inner']
                      if n['kind'] == 'FunctionProtoType']
        returns, *params = map(type_info, prototype['inner'])
        if (not rule or not rule.get('is_function_call') or safety is None
                or rule.get('is_unsafe_call') or binding['name'] not in safety
                or len(params) != len(rule['params'])):
            raise ValueError(f'{name}: array borrow must match a safe rule call')
        discard_result = returns != rule['return_type']
        if discard_result and (returns['type'] != 'void'
                               or not rule['return_type'].get('is_refcount_pointer')):
            raise ValueError(f'{name}: array borrow must preserve the return type or discard a pointer result')
        modes = []
        for i, param in enumerate(params):
            original = rule['params'][f'a{i}']
            array = re.fullmatch(r'(const)?char\(\*_Borrow\)\[1\]', ''.join(param['type'].split()))
            if array and original.get('is_refcount_pointer') and original['type'] in ('AnyPtr', 'Ptr<char>', 'ScalarPtr<char>'):
                modes.append('read' if array[1] else 'write')
            elif param == original and not param.get('is_unsafe_pointer'):
                modes.append('value')
            else:
                raise ValueError(f'{name}: invalid array borrow for argument {i}')
        if all(mode == 'value' for mode in modes):
            raise ValueError(f'{name}: array borrow requires an array argument')
        location = binding['loc'].get('expansionLoc', binding['loc'])
        _, entry, _ = binding_arguments(data, location['offset'], 2)
        if not re.fullmatch(r'[A-Za-z_]\w*', entry):
            raise ValueError(f'{name}: expected a function template name for array borrow')
        rule['array_borrow'] = {'function': entry, 'params': modes, 'discard_result': discard_result}
    if not result:
        raise ValueError(f'no {PREFIX} bindings in {source}')
    return result


def read_safety(command):
    # 当前编译器 JSON AST 未输出函数安全位；文本 AST 的声明行保留该位。
    # 仍由同一个目标编译器读取真实声明，不手写 API 安全名单。
    text_command = ['-ast-dump' if arg == '-ast-dump=json' else arg for arg in command]
    dumped = subprocess.run(text_command, capture_output=True, text=True, check=True).stdout
    safe = set()
    for line in dumped.splitlines():
        if line.startswith(('TypedefDecl ', 'TypeAliasDecl ')) and line.endswith(' _Safe'):
            match = re.search(r'\b' + PREFIX + r'\w+', line)
            if match:
                safe.add(match.group())
    return safe


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--clang', required=True)
    parser.add_argument('--source', type=Path, required=True)
    parser.add_argument('--output', type=Path, required=True)
    parser.add_argument('--depfile', type=Path, required=True)
    parser.add_argument('flags', nargs=argparse.REMAINDER)
    args = parser.parse_args()
    args.output.parent.mkdir(parents=True, exist_ok=True)
    flags = args.flags[1:] if args.flags[:1] == ['--'] else args.flags
    # 复用真正的目标编译器；类型检查失败时不发布部分 IR。
    command = [args.clang, *flags, '-fsyntax-only', '-MMD', '-MF', str(args.depfile),
               '-MQ', str(args.output), '-Xclang', '-ast-dump=json', '-Xclang',
               '-ast-dump-filter', '-Xclang', PREFIX, str(args.source)]
    compiled = subprocess.run(command, stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True)
    if compiled.stderr:
        sys.stderr.write(compiled.stderr)
    if compiled.returncode:
        return compiled.returncode
    source = args.source.resolve()
    result = extract(compiled.stdout, source, binding_header(source), read_safety(command))
    temporary = args.output.with_suffix('.json.tmp')
    temporary.write_text(json.dumps(result, indent=2) + '\n')
    temporary.replace(args.output)
    return 0


if __name__ == '__main__':
    sys.exit(main())
