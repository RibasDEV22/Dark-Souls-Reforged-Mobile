"""Generate a release footer from the actual APK badging and bytes."""
import hashlib
import json
import re
import sys
from pathlib import Path

badging = Path(sys.argv[1]).read_text()
match = re.search(r"versionName='(0\.1\.[1-9]\d*\.[1-9]\d*\.[0-9a-f]{12})'", badging)
if not match:
    raise SystemExit("APK has no canonical CI build identity")
digest = hashlib.sha256(Path(sys.argv[2]).read_bytes()).hexdigest()
print("$[" + json.dumps({"build": match.group(1), "sha256": digest,
                         "changes": ["REPLACE WITH RELEASE NOTES"]}, ensure_ascii=False, indent=2) + "]$")
