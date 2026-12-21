# Sucrase, as TIC-80's TypeScript transpiler

`ts2js.js` is [Sucrase](https://github.com/alangpierce/sucrase) 3.35.1 with its
dependencies, bundled and minified by esbuild from `entry.js`. TIC-80 runs it
in a QuickJS context of its own to turn a `ts` cart into JavaScript; only the
output reaches the cart's context (`src/api/js.c`).

Sucrase only removes what TypeScript adds (types, interfaces, `enum`
becomes an object, parameter properties become assignments) and keeps every
line where it was, so an error points at the cart's line. It does not check
types: that is the editor's job, with `templates/typescript`.

To rebuild after changing the pinned version: `./build.sh` (Node.js 18+).

The licenses of everything in the bundle are in `LICENSE`.
