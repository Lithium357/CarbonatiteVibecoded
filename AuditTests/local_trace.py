"""Run only the trusted Linux loopback driver under strace."""
import re
import subprocess
import sys
import tempfile

with tempfile.TemporaryFile(mode="w+") as trace:
    subprocess.run(["strace", "-f", "-qq", "-s", "1", "-e",
                    "trace=sendmsg,sendto,connect,sendmmsg", "--", sys.argv[1]],
                   stderr=trace, check=True)
    trace.seek(0)
    seen = 0
    for line in trace:
        if "AF_INET" not in line:
            continue
        if line.count("AF_INET") != 1 or 'inet_addr("127.0.0.1")' not in line:
            raise SystemExit("Unexpected or ambiguous IP destination")
        if re.search(r"send(msg|to)\(", line):
            seen += 1
    if not seen:
        raise SystemExit("No IP sends observed")
    print(seen, "explicit IPv4 sends to 127.0.0.1")
