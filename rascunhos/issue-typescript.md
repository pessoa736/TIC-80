# Rascunho: issue no TIC-80 oficial sobre TypeScript

Para colar em https://github.com/nesbox/TIC-80/issues/new antes de abrir o PR
do branch `feat/typescript`. O texto está em inglês, a língua das issues de lá.

---

**Title:** TypeScript carts with a light transpiler (Sucrase), not the compiler

In #290 (2017) TypeScript was turned down because of the size of the
compiler. Would it be welcome with a transpiler only?

[Sucrase](https://github.com/alangpierce/sucrase) (MIT) takes the types out
and nothing else: no type checking, no downleveling. Bundled and minified it is
201 KB, about a fiftieth of the TypeScript compiler, and it keeps every line
where it was, so errors point at the cart's line.

How it works in my branch
([pessoa736:feat/typescript](https://github.com/pessoa736/TIC-80/tree/feat/typescript)):

- A `// script: ts` cart goes through Sucrase in a QuickJS context of its own,
  then runs as JavaScript on the existing QuickJS and API bindings. A transpile
  takes about 13 ms when the cart starts.
- `src/api/ts.c` compiles `js.c` a second time under the name `ts`, so the
  bindings are shared; `BUILD_WITH_TS` can turn it off.
- `templates/typescript` has a `tic80.d.ts` with every API function typed, so
  VS Code completes and checks the API; a test keeps it in sync with
  `TIC_API_LIST`.
- Demo, bunnymark, `ts-test`, and the conformance probes (133/133, no
  divergence from js).

If this is something you would accept, I will open the PR.
