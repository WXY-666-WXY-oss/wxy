"""把 key / rgb_led / sos 三个工程分别作为独立目录提交到 GitHub 仓库"""
import base64
import json
import os
import subprocess
import urllib.request

REPO = "WXY-666-WXY-oss/wxy"
BRANCH = "main"
API = "https://api.github.com"
ROOT = "D:/WXY/Demo_Code"
PROJECTS = ["key", "rgb_led", "sos"]

cred = subprocess.run(["git", "credential", "fill"],
                      input="protocol=https\nhost=github.com\n\n",
                      text=True, capture_output=True).stdout
TOKEN = next((l.split("=", 1)[1] for l in cred.splitlines()
              if l.startswith("password=")), "")
if not TOKEN:
    raise SystemExit("无法读取 GitHub token")


def api(path, method="GET", payload=None):
    data = json.dumps(payload, ensure_ascii=False).encode("utf-8") if payload is not None else None
    req = urllib.request.Request(
        f"{API}{path}", data=data, method=method,
        headers={"Authorization": f"Bearer {TOKEN}",
                 "Accept": "application/vnd.github+json",
                 "Content-Type": "application/json; charset=utf-8",
                 "User-Agent": "workbuddy-git-push"})
    with urllib.request.urlopen(req, timeout=60) as resp:
        return json.loads(resp.read())


def list_files(proj):
    """用 -z 获取原始字节路径，避免中文被转义；返回相对工程目录的路径"""
    out = subprocess.run(
        ["git", "ls-files", "--cached", "--others", "--exclude-standard", "-z"],
        cwd=f"{ROOT}/{proj}", capture_output=True).stdout
    paths = []
    for raw in out.split(b"\0"):
        if not raw:
            continue
        p = raw.decode("utf-8")
        # 若输出带了工程名前缀则去掉
        if p.startswith(proj + "/"):
            p = p[len(proj) + 1:]
        full = f"{ROOT}/{proj}/{p}"
        if os.path.isfile(full):
            paths.append(p)
    return paths


for proj in PROJECTS:
    files = list_files(proj)
    print(f"\n=== 提交工程 {proj}/ ({len(files)} 文件) ===")

    commit = api(f"/repos/{REPO}/commits/{BRANCH}")
    base_sha = commit["sha"]
    base_tree = api(f"/repos/{REPO}/git/trees/{base_sha}")["sha"]

    entries = []
    for i, rel in enumerate(files, 1):
        with open(f"{ROOT}/{proj}/{rel}", "rb") as f:
            content = base64.b64encode(f.read()).decode()
        blob = api(f"/repos/{REPO}/git/blobs", "POST",
                   {"content": content, "encoding": "base64"})
        entries.append({"path": f"{proj}/{rel}", "mode": "100644",
                        "type": "blob", "sha": blob["sha"]})
        if i % 25 == 0:
            print(f"  已上传 {i}/{len(files)}")

    new_tree = api(f"/repos/{REPO}/git/trees", "POST",
                   {"base_tree": base_tree, "tree": entries})
    new_commit = api(f"/repos/{REPO}/git/commits", "POST",
                     {"message": f"Add {proj} project (STM32F103)",
                      "tree": new_tree["sha"], "parents": [base_sha]})
    api(f"/repos/{REPO}/git/refs/heads/{BRANCH}", "PATCH",
        {"sha": new_commit["sha"], "force": False})
    print(f"  提交完成 commit: {new_commit['sha'][:12]}")

print(f"\n全部完成: https://github.com/{REPO}/tree/{BRANCH}")
