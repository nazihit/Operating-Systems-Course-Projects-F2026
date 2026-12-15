import subprocess
import sys
from pathlib import Path

for executable in sys.argv[1:]:
    path = Path(executable).resolve()
    result = subprocess.run([str(path)], text=True, capture_output=True, timeout=12)
    if result.returncode != 0:
        sys.stderr.write(result.stdout)
        sys.stderr.write(result.stderr)
        raise SystemExit(f"experiment failed: {path.name}")
    print(result.stdout.strip())
print("PASS: three OS behavior experiments completed")
