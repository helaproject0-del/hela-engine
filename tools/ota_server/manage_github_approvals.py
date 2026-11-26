"""
HELA Engine - Owner CLI for Approving/Rejecting GitHub Source Code Access Requests
Usage:
  python tools/ota_server/manage_github_approvals.py              (Interactive console)
  python tools/ota_server/manage_github_approvals.py approve USER (Approve a GitHub user)
  python tools/ota_server/manage_github_approvals.py reject USER  (Reject a GitHub user)
  python tools/ota_server/manage_github_approvals.py list         (List all requests)
"""

import sys
import json
from datetime import datetime
from pathlib import Path

ENGINE_ROOT = Path(__file__).resolve().parent.parent.parent
REQUESTS_DB_PATH = ENGINE_ROOT / "saves" / "github_access_requests.json"


def load_db():
    REQUESTS_DB_PATH.parent.mkdir(parents=True, exist_ok=True)
    if REQUESTS_DB_PATH.exists():
        try:
            return json.loads(REQUESTS_DB_PATH.read_text(encoding="utf-8"))
        except Exception:
            pass
    return {"requests": {}}


def save_db(db):
    REQUESTS_DB_PATH.parent.mkdir(parents=True, exist_ok=True)
    REQUESTS_DB_PATH.write_text(json.dumps(db, indent=2), encoding="utf-8")


def print_table(db):
    reqs = list(db.get("requests", {}).values())
    if not reqs:
        print("\n  [i] No GitHub access requests submitted yet.\n")
        return
    print("\n  ------------------------------------------------------------------------------")
    print(f"  {'REQ ID':<12} | {'GITHUB USERNAME':<22} | {'STATUS':<12} | {'REQUESTED AT'}")
    print("  ------------------------------------------------------------------------------")
    for r in reqs:
        print(f"  {r.get('request_id',''):<12} | @{r.get('username',''):<21} | {r.get('status','PENDING'):<12} | {r.get('requested_at','')}")
    print("  ------------------------------------------------------------------------------\n")


def set_status(username, status):
    db = load_db()
    key = username.strip().lstrip("@").lower()
    reqs = db.setdefault("requests", {})
    if key not in reqs:
        reqs[key] = {
            "request_id": f"REQ-{key[:6].upper()}",
            "username": username.strip().lstrip("@"),
            "email": "",
            "reason": "CLI Admin Entry",
            "status": status,
            "requested_at": datetime.now().strftime("%Y-%m-%d %H:%M:%S"),
            "decided_at": datetime.now().strftime("%Y-%m-%d %H:%M:%S")
        }
    else:
        reqs[key]["status"] = status
        reqs[key]["decided_at"] = datetime.now().strftime("%Y-%m-%d %H:%M:%S")
    save_db(db)
    print(f"  [OK] @{username.strip().lstrip('@')} status updated to -> {status}")


def main():
    if len(sys.argv) >= 2:
        cmd = sys.argv[1].lower()
        if cmd == "list":
            print_table(load_db())
            return
        elif cmd == "approve" and len(sys.argv) >= 3:
            set_status(sys.argv[2], "APPROVED")
            print_table(load_db())
            return
        elif cmd == "reject" and len(sys.argv) >= 3:
            set_status(sys.argv[2], "REJECTED")
            print_table(load_db())
            return

    while True:
        db = load_db()
        print_table(db)
        print("  Commands: [a] Approve username  |  [r] Reject/Revoke username  |  [q] Quit")
        choice = input("  Select command (a/r/q): ").strip().lower()
        if choice == "q":
            break
        elif choice == "a":
            u = input("  Enter GitHub username to APPROVE: ").strip()
            if u:
                set_status(u, "APPROVED")
        elif choice == "r":
            u = input("  Enter GitHub username to REJECT/REVOKE: ").strip()
            if u:
                set_status(u, "REJECTED")


if __name__ == "__main__":
    main()
