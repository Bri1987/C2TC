"""默认值/ABI 检查只读取构建产物；缺少某个模型的文件表示该模型没有规则。"""
import json
import os
from pathlib import Path

ROOT = Path(os.environ['RULES_IR_DIR']).resolve()
assert ROOT.is_dir(), f'build rules directory does not exist: {ROOT}'


def load_rules(module, model):
    path = ROOT / module / f'ir_{model}.json'
    return json.loads(path.read_text()) if path.is_file() else {}
