#!/bin/sh
# The PC's program and the Mac's, both on this Mac, with something that moves on the screen. Nothing is clicked or typed ("told").   tools/rehearse.sh [seconds] [words for serve]
cd "$(dirname "$0")/.."; n=${1:-6}; [ $# -gt 0 ] && shift
build/bloodsekai serve local told "$@" & s=$!; sleep 1; build/pattern "$n" & FAR_SECONDS=$((n + 1)) build/rehearse 127.0.0.1; sleep 1; kill $s
