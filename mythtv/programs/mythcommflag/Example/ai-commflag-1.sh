#!/bin/bash

# Run a commflag analysis generating a TSV to speed up subsequent attempts
# Assumes `export FILE=<filename>` has been set

rm -rf /tmp/sheets/*
rm "${FILE}".tsv

AICOMMFLAG_DUMP_SHEETS=/tmp/sheets \
    mythcommflag -v commflag --method ai --file "$FILE" --skipdb \
    --outputmethod full --outputfile "${FILE}".tsv \
    -O AICommDetectOllamaEnable=1 \
    -O AICommDetectOllamaUrl=http://onyx.sobie.us:11434 \
    -O AICommDetectOllamaModel=qwen3.5:9b \
    -O AICommDetectOllamaPromptFile="/home/mythtv/etc/OllamaPrompt-YTTV.ini" \
    --logpath ~/log/ -v commflag
