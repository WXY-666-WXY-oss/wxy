"""把仓库改成截图那样：Keil 工程文件平铺在根目录
删除 key/ rgb_led/ sos/ 子目录，把 Demo_Code 根目录工程文件放到仓库根。
"""
import base64
import json
import os
import subprocess
import urllib.request

REPO = "WXY-666-WXY-oss/wxy"
BRANCH = "main"
API = "https://api.github.com"
ROOT = "D:/WXY/Demo_Code"
SUBDIRS = ("key/", "rgb_led/", "sos/")
MSG = "k1控制led灯，k2控制蜂鸣器"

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


commit = api(f"/repos/{REPO}/commits/{BRANCH}")
base_sha = commit["sha"]
tree = api(f"/repos/{REPO}/git/trees/{base_sha}?recursive=1")

entries = []
# 1. 删除三个子工程目录下的文件
removed = 0
for item in tree["tree"]:
    if item["type"] == "blob" and item["path"].startswith(SUBDIRS):
        entries.append({"path": item["path"], "mode": "100644",
                        "type": "blob", "sha": None})
        removed += 1
print(f"删除子目录文件: {removed}")

# 2. 上传 Demo_Code 根目录工程文件（排除子工程目录和 .git）
out = subprocess.run(
    ["git", "ls-files", "--cached", "--others", "--exclude-standard", "-z"],
    cwd=ROOT, capture_output=True).stdout
added = 0
for raw in out.split(b"\0"):
    if not raw:
        continue
    rel = raw.decode("utf-8")
    if rel.startswith(SUBDIRS):
        continue
    full = f"{ROOT}/{rel}"
    if not os.path.isfile(full):
        continue
    with open(full, "rb") as f:
        content = base64.b64encode(f.read()).decode()
    blob = api(f"/repos/{REPO}/git/blobs", "POST",
               {"content": content, "encoding": "base64"})
    entries.append({"path": rel, "mode": "100644", "type": "blob", "sha": blob["sha"]})
    added += 1
print(f"平铺上传根目录文件: {added}")

new_tree = api(f"/repos/{REPO}/git/trees", "POST",
               {"base_tree": tree["sha"], "tree": entries})
new_commit = api(f"/repos/{REPO}/git/commits", "POST",
                 {"message": MSG, "tree": new_tree["sha"], "parents": [base_sha]})
api(f"/repos/{REPO}/git/refs/heads/{BRANCH}", "PATCH",
    {"sha": new_commit["sha"], "force": False})
print(f"\n完成！新 commit: {new_commit['sha']}")
