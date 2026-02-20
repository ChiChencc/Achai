import sys
import json
import time

def main():
    sys.stderr.write("Test Stderr Log\n")
    sys.stderr.flush()

    line = sys.stdin.readline()
    if not line:
        return

    try:
        req = json.loads(line)
        req_id = req.get("id")
    except json.JSONDecodeError:
        return

    # Send Notification
    print(json.dumps({"jsonrpc": "2.0", "method": "test/notify", "params": {"msg": "hello"}}))
    sys.stdout.flush()

    # Send Stale Response
    print(json.dumps({"jsonrpc": "2.0", "id": 999, "result": "stale"}))
    sys.stdout.flush()

    time.sleep(1)

    # Send Correct Response
    if req_id is not None:
        print(json.dumps({"jsonrpc": "2.0", "id": req_id, "result": "success"}))
        sys.stdout.flush()

if __name__ == "__main__":
    main()
