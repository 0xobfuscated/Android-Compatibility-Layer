#!/usr/bin/env bash
set -uo pipefail

launcher="${1:?usage: run-webview-gate.sh <acl> <webview.apk>}"
apk="${2:?usage: run-webview-gate.sh <acl> <webview.apk>}"
SKIP_EXIT_CODE=77

found=""
for browser in "${ACL_BROWSER:-}" /usr/bin/chromium-browser /usr/bin/chromium /usr/bin/google-chrome; do
    if [ -n "$browser" ] && [ -x "$browser" ]; then
        found="$browser"
        break
    fi
done

if [ -z "$found" ]; then
    echo "gate SKIPPED: no browser to stand behind WebView"
    exit "$SKIP_EXIT_CODE"
fi

work="$(mktemp -d)"
trap 'rm -rf "${work:?}"' EXIT

timeout -k 5 30 "$launcher" "$apk" --verbose --no-network --window 450x900 --data-root "$work" > "$work/log" 2>&1

for line in "page computed 5" \
            "finished file:///android_asset/index.html titled asset page" \
            'evaluated "2 + 3 = 5 from Java"' \
            "link app://tapped"; do
    if ! grep -qF "WebViewGate: $line" "$work/log"; then
        grep -E "WebView|WebEngine|Exception" "$work/log" | head -40
        echo "gate FAILED: missing '$line'"
        exit 1
    fi
done

echo "gate PASSED"
