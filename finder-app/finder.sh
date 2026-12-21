#!/bin/sh
# finder.sh - count files in a directory tree and lines containing a string
# Usage: finder.sh <filesdir> <searchstr>

if [ $# -ne 2 ]; then
    echo "Error: expected 2 arguments, got $#"
    echo "Usage: $0 <filesdir> <searchstr>"
    exit 1
fi

filesdir="$1"
searchstr="$2"

if [ ! -d "$filesdir" ]; then
    echo "Error: $filesdir is not a directory"
    exit 1
fi

# X: number of regular files in filesdir and all subdirectories
numfiles=$(find "$filesdir" -type f | wc -l)

# Y: number of lines containing searchstr, across all those files
numlines=$(grep -r -- "$searchstr" "$filesdir" | wc -l)

echo "The number of files are $numfiles and the number of matching lines are $numlines"
