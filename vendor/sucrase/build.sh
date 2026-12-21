#!/bin/sh
# Rebuilds ts2js.js from entry.js and the pinned Sucrase (Node.js and npm).
set -eu
cd "$(dirname "$0")"
npm install --no-save --no-audit --no-fund
npx esbuild entry.js --bundle --minify --format=iife --target=es2020 \
    --legal-comments=none --outfile=ts2js.js
rm -rf node_modules
