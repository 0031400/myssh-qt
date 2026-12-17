"""Minimal MCP Streamable-HTTP client for poking at a Sonde-enabled app (no deps)."""
import json, sys, urllib.request, urllib.error

URL = "http://127.0.0.1:8765/mcp"
_session = None


def rpc(method, params=None, notify=False):
    global _session
    body = {"jsonrpc": "2.0", "method": method}
    if not notify:
        body["id"] = rpc.n = getattr(rpc, "n", 0) + 1
    if params is not None:
        body["params"] = params
    req = urllib.request.Request(URL, data=json.dumps(body).encode(), method="POST")
    req.add_header("Content-Type", "application/json")
    req.add_header("Accept", "application/json, text/event-stream")
    if _session:
        req.add_header("Mcp-Session-Id", _session)
    try:
        with urllib.request.urlopen(req, timeout=600) as r:
            sid = r.headers.get("Mcp-Session-Id")
            if sid:
                _session = sid
            raw = r.read().decode("utf-8", "replace")
            ctype = r.headers.get("Content-Type", "")
    except urllib.error.HTTPError as e:
        sys.exit(f"HTTP {e.code}: {e.read().decode('utf-8', 'replace')}")
    if notify or not raw.strip():
        return None
    if "text/event-stream" in ctype:
        for line in raw.splitlines():
            if line.startswith("data:"):
                return json.loads(line[5:].strip())
        sys.exit("empty SSE: " + raw)
    return json.loads(raw)


def init():
    r = rpc("initialize", {
        "protocolVersion": "2025-06-18",
        "capabilities": {},
        "clientInfo": {"name": "sonde_mcp.py", "version": "0"},
    })
    rpc("notifications/initialized", notify=True)
    return r


def main():
    sys.stdout.reconfigure(encoding="utf-8")
    init()
    if len(sys.argv) == 1 or sys.argv[1] == "--list":
        r = rpc("tools/list")
        for t in r["result"]["tools"]:
            print(f"{t['name']}: {t.get('description','').splitlines()[0][:100]}")
        return
    name = sys.argv[1]
    args = json.loads(sys.argv[2]) if len(sys.argv) > 2 else {}
    r = rpc("tools/call", {"name": name, "arguments": args})
    if r is None:
        return
    if "error" in r:
        sys.exit(json.dumps(r["error"], ensure_ascii=False, indent=2))
    for c in r.get("result", {}).get("content", []):
        if c.get("type") == "text":
            print(c["text"])
        else:
            print(json.dumps(c, ensure_ascii=False)[:400])


def close():
    global _session
    if not _session:
        return
    try:
        req = urllib.request.Request(URL, method="DELETE")
        req.add_header("Mcp-Session-Id", _session)
        urllib.request.urlopen(req, timeout=5).read()
    except Exception:
        pass
    _session = None


if __name__ == "__main__":
    try:
        main()
    finally:
        close()
