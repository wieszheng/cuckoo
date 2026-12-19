#!/usr/bin/env python3
"""从 ServerManager.cpp 的 kRoutes[] 生成 / 校验 docs/API.md §2 端点总览。

用法：
    python tools/gen_api_routes.py            # 重新生成 §2 表格（写回文档）
    python tools/gen_api_routes.py --check   # 只比对，不一致退出码 1（可接 CI）

路由的唯一真源是 src/ServerManager.cpp 里 ROUTES_BEGIN..ROUTES_END 之间的
kRoutes[] 数组。增删/改名路由只改那里，然后跑一次本脚本即可，不要再手工
编辑 docs/API.md 的表格区块。非 /api/v1 的页面路由（/ui/notify、/update）
在 §11 手工维护更详细的说明，本脚本只校验它们没有从文档里彻底消失。
"""

import argparse
import re
import sys
import unicodedata
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
SRC = ROOT / "src" / "ServerManager.cpp"
DOC = ROOT / "docs" / "API.md"

SRC_BEGIN = "// ROUTES_BEGIN"
SRC_END = "// ROUTES_END"
DOC_BEGIN = "<!-- ROUTES_TABLE_BEGIN -->"
DOC_END = "<!-- ROUTES_TABLE_END -->"

# 每行一条，字段顺序固定：method, path, handler, uploadHandler, auth, summary
LINE_RE = re.compile(
    r'^\s*\{\s*(HTTP_[A-Z]+)\s*,\s*"([^"]+)"\s*,\s*'
    r'([A-Za-z_]\w*)\s*,\s*(nullptr|[A-Za-z_]\w*)\s*,\s*'
    r'(true|false)\s*,\s*"([^"]*)"\s*\}\s*,?\s*$'
)

METHODS = {
    "HTTP_GET": "GET",
    "HTTP_POST": "POST",
    "HTTP_PUT": "PUT",
    "HTTP_PATCH": "PATCH",
    "HTTP_DELETE": "DELETE",
    "HTTP_OPTIONS": "OPTIONS",
    "HTTP_HEAD": "HEAD",
    "HTTP_ANY": "ANY",
}


def display_width(text):
    """中文/全角按 2 列算，用于表格对齐。"""
    return sum(2 if unicodedata.east_asian_width(ch) in ("W", "F") else 1
               for ch in text)


def pad(text, width):
    return text + " " * max(0, width - display_width(text))


def parse_routes():
    source = SRC.read_text(encoding="utf-8")
    begin = source.find(SRC_BEGIN)
    end = source.find(SRC_END)
    if begin < 0 or end < 0 or end < begin:
        sys.exit(f"错误：{SRC} 里找不到 {SRC_BEGIN} / {SRC_END} 标记")

    # 从标记行的下一个换行开始，避免把标记行自身的注释尾巴当成路由行
    line_end = source.find("\n", begin)
    block = source[(line_end + 1 if line_end >= 0 else begin + len(SRC_BEGIN)):end]
    routes = []
    for raw in block.splitlines():
        line = raw.strip()
        if (not line or line.startswith("//")
                or line.startswith("static const") or line in ("{", "};")):
            continue
        match = LINE_RE.match(line)
        if not match:
            sys.exit(f"错误：无法解析路由行，请保持 kRoutes[] 每行一条的固定格式：\n  {line}")
        method_const, path, handler, upload, auth, summary = match.groups()
        if method_const not in METHODS:
            sys.exit(f"错误：未知方法常量 {method_const}（方法映射表需扩展）")
        routes.append({
            "method": METHODS[method_const],
            "path": path,
            "handler": handler,
            "upload": upload,
            "auth": auth == "true",
            "summary": summary,
        })

    if not routes:
        sys.exit("错误：kRoutes[] 解析结果为空")

    # 结构性校验：重复路由、/api/v1 路由缺用途说明
    seen = set()
    for route in routes:
        key = (route["method"], route["path"])
        if key in seen:
            sys.exit(f"错误：重复路由 {route['method']} {route['path']}")
        seen.add(key)
        if route["path"].startswith("/api/v1/") and not route["summary"]:
            sys.exit(f"错误：{route['method']} {route['path']} 缺少 summary（文档用途列）")
    return routes


def build_table(routes):
    api_routes = [r for r in routes if r["path"].startswith("/api/v1/")]
    rows = [("方法", "路径", "用途")]
    # 源码里 UriBraces 的占位符是 {}，文档历来写 {name}（与 §6 标题一致）
    rows += [(r["method"], f"`{r['path'].replace('{}', '{name}')}`", r["summary"])
             for r in api_routes]

    widths = [max(display_width(row[i]) for row in rows) for i in range(3)]
    lines = [
        "| " + " | ".join(pad(rows[0][i], widths[i]) for i in range(3)) + " |",
        "| " + " | ".join("-" * widths[i] for i in range(3)) + " |",
    ]
    lines += [
        "| " + " | ".join(pad(row[i], widths[i]) for i in range(3)) + " |"
        for row in rows[1:]
    ]
    return "\n".join(lines), len(api_routes), len(routes) - len(api_routes)


def main():
    parser = argparse.ArgumentParser(description="生成 / 校验 docs/API.md §2 端点总览")
    parser.add_argument("--check", action="store_true",
                        help="只比对不写回；不一致时退出码 1")
    args = parser.parse_args()

    routes = parse_routes()
    table, api_count, page_count = build_table(routes)

    doc = DOC.read_text(encoding="utf-8")
    begin = doc.find(DOC_BEGIN)
    end = doc.find(DOC_END)
    if begin < 0 or end < 0 or end < begin:
        sys.exit(f"错误：{DOC} 里找不到 {DOC_BEGIN} / {DOC_END} 标记")

    current = doc[begin + len(DOC_BEGIN):end].strip("\n")
    expected = table.strip("\n")

    # 非 /api/v1 的页面路由必须在文档别处（§11）有记录，防止彻底漏掉
    missing_pages = [r["path"] for r in routes
                     if not r["path"].startswith("/api/v1/") and r["path"] not in doc]

    if args.check:
        problems = []
        if current != expected:
            problems.append("§2 表格与 kRoutes[] 不一致，请运行 python tools/gen_api_routes.py 重新生成")
        if missing_pages:
            problems.append(f"以下页面路由未在文档中出现：{', '.join(missing_pages)}")
        if problems:
            for problem in problems:
                print("FAIL " + problem)
            sys.exit(1)
        print(f"OK   {len(routes)} 条路由（§2 表格 {api_count} 条 + 页面路由 {page_count} 条）与文档一致")
        return

    updated = (doc[:begin + len(DOC_BEGIN)] + "\n" + expected + "\n"
               + doc[end:])
    with open(DOC, "w", encoding="utf-8", newline="\n") as handle:
        handle.write(updated)

    print(f"已生成 §2 表格：{api_count} 条 /api/v1 路由（共 {len(routes)} 条，"
          f"页面路由 {page_count} 条见 §11）")
    for path in missing_pages:
        print(f"WARN 页面路由未在文档中出现：{path}")


if __name__ == "__main__":
    main()
