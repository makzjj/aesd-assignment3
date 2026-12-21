#!/bin/sh
# writer.sh - write a string to a file, creating the path if needed
# Usage: writer.sh <writefile> <writestr>

if [ $# -ne 2 ]; then
    echo "Error: expected 2 arguments, got $#"
    echo "Usage: $0 <writefile> <writestr>"
    exit 1
fi

writefile="$1"
writestr="$2"

# Create the parent directory (and any missing parents) if needed
if ! mkdir -p "$(dirname "$writefile")"; then
    echo "Error: could not create directory $(dirname "$writefile")"
    exit 1
fi

# Write the string, overwriting any existing file
if ! echo "$writestr" > "$writefile"; then
    echo "Error: could not write to $writefile"
    exit 1
fi
