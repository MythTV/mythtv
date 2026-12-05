#!/bin/bash

# RE-run a commflag analysis using a TSV from the first attempt.
# Assumes `export FILE=<filename>` has been set

rm -rf /tmp/sheets/*

AICOMMFLAG_DUMP_SHEETS=/tmp/sheets AICOMMFLAG_REPLAY="${FILE}".tsv \
    mythcommflag -v commflag --method ai --file "${FILE}" --skipdb \
    -O AICommDetectOllamaEnable=1 \
    -O AICommDetectOllamaUrl=http://onyx.sobie.us:11434 \
    -O AICommDetectOllamaModel=qwen3.5:9b \
    -O AICommDetectOllamaPromptFile="/home/mythtv/etc/OllamaPrompt-YTTV.ini" \
    --logpath ~/log/ -v commflag
