#!/usr/bin/env python3
"""Create bare Raw-Code copy of an RSI snapshot:
- Removes all markdown/docs/playbooks/manifests/git history (*.md, _manifest.json, .git, *.txt notes)
- Strips ALL comments from C/C++ (.cpp/.cc/.cxx/.hpp/.h/.c), Python (.py, incl. docstrings), and Shell (.sh, preserving line-1 shebang)
- Preserves directory structure, build files, executables, and functional equivalence.
"""
from __future__ import annotations

import ast
import io
import json
import os
import re
import shutil
import sys
import tokenize
from pathlib import Path

DROP_NAMES = {"PLAYBOOK.md", "README.md", "_manifest.json", "MANIFEST.json", ".git", ".gitignore", "TRANSFER_NOTES.md"}
DROP_EXTS = {".md", ".rst", ".txt", ".log"}
CPP_EXTS = {".c", ".cc", ".cpp", ".cxx", ".h", ".hh", ".hpp", ".hxx"}


def strip_cpp_comments(src: str) -> str:
    """State-machine C/C++ comment stripper preserving strings, raw strings, and char literals."""
    out = []
    i = 0
    n = len(src)
    while i < n:
        ch = src[i]
        # Raw string literal R"delim(...)delim"
        if ch == "R" and i + 1 < n and src[i + 1] == '"':
            j = i + 2
            while j < n and src[j] != "(" and src[j] not in " \t\r\n()\\":
                j += 1
            if j < n and src[j] == "(":
                delim = src[i + 2 : j]
                end_seq = ")" + delim + '"'
                k = src.find(end_seq, j + 1)
                if k != -1:
                    out.append(src[i : k + len(end_seq)])
                    i = k + len(end_seq)
                    continue
        # Normal string or char literal
        if ch in ('"', "'"):
            quote = ch
            j = i + 1
            while j < n:
                if src[j] == "\\" and j + 1 < n:
                    j += 2
                    continue
                if src[j] == quote:
                    j += 1
                    break
                j += 1
            out.append(src[i:j])
            i = j
            continue
        # Line comment //
        if ch == "/" and i + 1 < n and src[i + 1] == "/":
            j = i + 2
            while j < n and src[j] != "\n":
                # Handle line continuation backslash
                if src[j] == "\\" and j + 1 < n and src[j + 1] == "\n":
                    j += 2
                    continue
                j += 1
            i = j
            continue
        # Block comment /* ... */
        if ch == "/" and i + 1 < n and src[i + 1] == "*":
            j = src.find("*/", i + 2)
            if j == -1:
                break
            # Preserve newline count minimally as single space to avoid token pasting
            comment = src[i : j + 2]
            out.append("\n" if "\n" in comment else " ")
            i = j + 2
            continue
        out.append(ch)
        i += 1
    # Collapse excessive blank lines
    res = "".join(out)
    res = re.sub(r"[ \t]+\n", "\n", res)
    res = re.sub(r"\n{3,}", "\n\n", res)
    return res


def strip_py_comments_and_docstrings(src: str) -> str:
    """Strip all # comments and AST docstrings cleanly from Python code."""
    # First remove docstrings via AST line/col spans -> replace with 'pass' if sole body stmt
    try:
        tree = ast.parse(src)
        doc_nodes: set[int] = set()
        for node in ast.walk(tree):
            if isinstance(node, (ast.Module, ast.FunctionDef, ast.AsyncFunctionDef, ast.ClassDef)):
                if node.body and isinstance(node.body[0], ast.Expr):
                    val = node.body[0].value
                    if isinstance(val, ast.Constant) and isinstance(val.value, str):
                        doc_nodes.add(id(node.body[0]))
        if doc_nodes:
            class DocStripper(ast.NodeTransformer):
                def visit_Expr(self, node):
                    if id(node) in doc_nodes:
                        return ast.Pass()
                    return node
            # Only strip docstrings if we can locate their exact token positions safely via tokenize
    except SyntaxError:
        pass

    # Token-based stripping: removes all COMMENT tokens and standalone docstring STRING tokens
    out_tokens = []
    prev_toktype = tokenize.INDENT
    last_lineno = -1
    last_col = 0
    try:
        toks = list(tokenize.generate_tokens(io.StringIO(src).readline))
    except tokenize.TokenError:
        return src

    # Identify exact (start_line, start_col) of docstrings via AST
    doc_can_delete: dict[tuple[int, int], bool] = {}
    try:
        tree = ast.parse(src)
        for node in ast.walk(tree):
            if isinstance(node, (ast.Module, ast.FunctionDef, ast.AsyncFunctionDef, ast.ClassDef)):
                if node.body and isinstance(node.body[0], ast.Expr):
                    val = node.body[0].value
                    if isinstance(val, ast.Constant) and isinstance(val.value, str):
                        doc_can_delete[(val.lineno, val.col_offset)] = isinstance(node, ast.Module) or len(node.body) > 1
    except SyntaxError:
        pass

    result = []
    for tok_type, tok_str, (sline, scol), (eline, ecol), _ in toks:
        if tok_type == tokenize.COMMENT:
            if sline == 1 and tok_str.startswith("#!"):
                result.append(tok_str)
            last_col = ecol
            last_lineno = eline
            continue
        if tok_type == tokenize.STRING and (sline, scol) in doc_can_delete:
            if sline > last_lineno:
                last_col = 0
            if not doc_can_delete[(sline, scol)]:
                if scol > last_col:
                    result.append(" " * (scol - last_col))
                result.append("pass")
            last_col = ecol
            last_lineno = eline
            continue
        if sline > last_lineno:
            last_col = 0
        if scol > last_col:
            result.append(" " * (scol - last_col))
        result.append(tok_str)
        last_col = ecol
        last_lineno = eline
    cleaned = "".join(result)
    cleaned = re.sub(r"[ \t]+\n", "\n", cleaned)
    cleaned = re.sub(r"\n{3,}", "\n\n", cleaned)
    # Validate syntax; fallback to comment-only strip if AST edge case
    try:
        compile(cleaned, '<stripped>', 'exec')
        return cleaned
    except SyntaxError:
        # Fallback: remove only COMMENT tokens
        lines = []
        for idx, l in enumerate(src.splitlines(True), 1):
            if idx == 1 and l.startswith("#!"):
                lines.append(l)
            elif l.lstrip().startswith("#"):
                continue
            else:
                lines.append(l)
        return "".join(lines)


def strip_sh_comments(src: str) -> str:
    """Strip full-line shell comments while preserving line-1 shebang and quoted strings."""
    out = []
    for idx, line in enumerate(src.splitlines(True), 1):
        if idx == 1 and line.startswith("#!"):
            out.append(line)
            continue
        if line.lstrip().startswith("#"):
            continue
        out.append(line)
    res = "".join(out)
    res = re.sub(r"\n{3,}", "\n\n", res)
    return res


def strip_repo(src_dir: Path, dst_dir: Path) -> dict:
    if dst_dir.exists() or dst_dir.is_symlink():
        raise FileExistsError(f'Refusing to overwrite existing destination directory: {dst_dir}')
    src_r, dst_r = src_dir.resolve(), dst_dir.resolve()
    if dst_r == src_r or dst_r.is_relative_to(src_r) or src_r.is_relative_to(dst_r):
        raise ValueError('Source and destination directories must not overlap')
    dst_dir.mkdir(parents=True, exist_ok=True)
    stats = {"kept": 0, "dropped": 0, "cpp_stripped": 0, "py_stripped": 0, "sh_stripped": 0, "bytes_before": 0, "bytes_after": 0}
    for root, dirs, files in os.walk(src_dir):
        dirs[:] = [d for d in dirs if d not in (".git", "__pycache__", ".pytest_cache")]
        rel_root = Path(root).relative_to(src_dir)
        for fn in files:
            src_f = Path(root) / fn
            if fn in DROP_NAMES or src_f.suffix.lower() in DROP_EXTS:
                stats["dropped"] += 1
                continue
            dst_f = dst_dir / rel_root / fn
            dst_f.parent.mkdir(parents=True, exist_ok=True)
            ext = src_f.suffix.lower()
            raw = src_f.read_bytes()
            stats["bytes_before"] += len(raw)
            if ext in CPP_EXTS:
                cleaned = strip_cpp_comments(raw.decode("utf-8", errors="ignore")).encode("utf-8")
                dst_f.write_bytes(cleaned)
                stats["cpp_stripped"] += 1
                stats["bytes_after"] += len(cleaned)
            elif ext == ".py":
                cleaned = strip_py_comments_and_docstrings(raw.decode("utf-8", errors="ignore")).encode("utf-8")
                dst_f.write_bytes(cleaned)
                stats["py_stripped"] += 1
                stats["bytes_after"] += len(cleaned)
            elif ext == ".sh":
                cleaned = strip_sh_comments(raw.decode("utf-8", errors="ignore")).encode("utf-8")
                dst_f.write_bytes(cleaned)
                stats["sh_stripped"] += 1
                stats["bytes_after"] += len(cleaned)
            else:
                shutil.copy2(src_f, dst_f)
                stats["bytes_after"] += len(raw)
            shutil.copymode(src_f, dst_f)
            stats["kept"] += 1
    return stats


if __name__ == "__main__":
    if len(sys.argv) != 3:
        raise SystemExit("Usage: strip_raw_code.py <src_snapshot_dir> <dst_raw_code_dir>")
    st = strip_repo(Path(sys.argv[1]), Path(sys.argv[2]))
    print(json.dumps(st, indent=2) if "json" in globals() else st)
