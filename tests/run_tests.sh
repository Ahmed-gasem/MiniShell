#!/bin/sh
# quick checks: feeds commands to the shell and looks for the expected output
cd "$(dirname "$0")/.." || exit 1
SH=./build/minishell
pass=0; fail=0

check() {   # check "name" "commands" "text that must appear"
    out=$(printf '%s\n' "$2" | $SH 2>&1)
    if printf '%s' "$out" | grep -qF -- "$3"; then
        pass=$((pass+1)); echo "ok    $1"
    else
        fail=$((fail+1)); echo "FAIL  $1"; echo "$out" | sed 's/^/      /'
    fi
}

tmp=$(mktemp -d)
check "run a program"        "echo hello"                          "hello"
check "exit code 0"          "true
echo \$?"                                                          "0"
check "exit code 1"          "false
echo code=\$?"                                                     "code=1"
check "command not found"    "nosuchcmd123
echo code=\$?"                                                     "code=127"
check "cd + pwd"             "cd /tmp
pwd"                                                               "/tmp"
check "pipe"                 "printf 'a\nb\nc\n' | wc -l"          "3"
check "redirect > and <"     "echo saved > $tmp/f.txt
cat < $tmp/f.txt"                                                  "saved"
check "append >>"            "echo one > $tmp/g.txt
echo two >> $tmp/g.txt
wc -l < $tmp/g.txt"                                                "2"
check "background job"       "sleep 1 &
jobs"                                                              "Running"
check "wait for background"  "sleep 1 &
wait"                                                              "Done (exit 0)"
check "quotes"               "echo 'a   b'"                         "a   b"
check "syntax error"         "ls |"                                "missing command after |"
check "history"              "echo x
history"                                                           "echo x"
check "killed by signal"     "sh -c 'kill -9 \$\$'
echo code=\$?"                                                     "code=137"
rm -rf "$tmp"

echo "$pass passed, $fail failed"
[ "$fail" -eq 0 ]
