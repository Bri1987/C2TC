"""Audit active native C declarations against target IR; check errno alias values."""
import argparse
import hashlib
import json
from pathlib import Path
import subprocess
import tempfile

def declarations(tree):
    found=set()
    def walk(value):
        if isinstance(value,dict):
            if 'dir' in value and 'name' in value:
                found.add(value['name'])
            for child in value.values():walk(child)
        elif isinstance(value,list):
            for child in value:walk(child)
    walk(tree)
    return found


def audit(index_dir,compiler,rules_dir):
    modules=[]
    names = {path.stem for path in index_dir.glob('*.json')}
    names.update(path.parent.name for path in rules_dir.glob('*/ir_*.json'))
    assert names, 'no generated rule modules found'
    for name in sorted(names):
        part = index_dir / f'{name}.json'
        indexed = part.is_file()
        active = declarations(json.loads(part.read_text()).get('c', {})) if indexed else set()
        models={}
        for model in ['unsafe','refcount']:
            target=rules_dir/name/f'ir_{model}.json'
            models[model]=json.loads(target.read_text()) if target.exists() else {}
        # 原生索引按 Linux/C 预处理；共享声明只须有实际需要的模型目标。
        targets=set(models['unsafe'])|set(models['refcount'])
        assert targets==active,(name,'C target coverage',active^targets)
        assert set(models['refcount'])<=active,(name,'refcount target absent from C source')
        modules.append({'module':name,'active_C_declarations':sorted(active),
                        'unsafe_IR':len(models['unsafe']),'refcount_IR':len(models['refcount']),
                        'source_indexed':indexed,
                        'index_sha256':hashlib.sha256(part.read_bytes()).hexdigest() if indexed else None})
    # 整数常量不再映射；仍核对目标 C 平台的三组 errno 别名。
    aliases=[('EWOULDBLOCK','EAGAIN'),('EDEADLOCK','EDEADLK'),('ENOTSUP','EOPNOTSUPP')]
    lines=['#include <errno.h>']
    for alias,original in aliases:
        lines.append(f'_Static_assert({alias} == {original}, "errno alias {alias} differs");')
    with tempfile.TemporaryDirectory(prefix='c2tc-rule-audit-') as directory:
        probe=Path(directory)/'errno-values.c'
        probe.write_text('\n'.join(lines)+'\n')
        subprocess.run([compiler,'-std=gnu17','-fsyntax-only',str(probe)],check=True)
    return {'module_count':len(modules),'active_C_declarations':sum(len(m['active_C_declarations']) for m in modules),
            'target_IR_entries':sum(m['unsafe_IR']+m['refcount_IR'] for m in modules),
            'errno_value_assertions':len(aliases),'modules':modules}

if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--index-dir',type=Path,required=True)
    parser.add_argument('--cc',required=True)
    parser.add_argument('--rules-dir',type=Path,required=True)
    parser.add_argument('--report',type=Path)
    args=parser.parse_args()
    report=audit(args.index_dir,args.cc,args.rules_dir)
    if args.report:
        args.report.parent.mkdir(parents=True,exist_ok=True)
        args.report.write_text(json.dumps(report,indent=2)+'\n')
    print(f'C source audit: PASS ({report["module_count"]} modules, {report["active_C_declarations"]} active declarations, '
          f'{report["target_IR_entries"]} target bindings, {report["errno_value_assertions"]} errno value assertions)')
