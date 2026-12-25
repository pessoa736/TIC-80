# Changelog do fork

> **Mudou de lugar em 25 de dezembro de 2026.** A versão em dia destes documentos está no branch [`doc` do Ticotico](https://github.com/pessoa736/ticotico/tree/doc), que é o antigo branch `fork` com nome e repositório próprios. Este repositório fica só para sugerir correções ao TIC-80 oficial.

O que já está pronto, por etapa. O que falta está no [ROADMAP.md](ROADMAP.md); os motivos e as medidas, no [plano](plan.md). Os players de cada lançamento estão em [Releases](https://github.com/pessoa736/TIC-80/releases), com as notas em inglês geradas pela Build.

Ao terminar uma tarefa do roadmap, ela vem para cá e sai de lá.

## Pronto no `fork`

### Fork em dia (20/12)

- Código antigo (Lua 5.4) guardado em `antigo/lua54`; `main` trazido para o commit atual do oficial (1.5-dev)
- Um clone limpo compila e passa nos 48 testes do oficial
- Repositório renomeado para `TIC-80`; com o nome igual ao do oficial, o CI de 3DS e Switch passou
- O Android do fork falha no CI do oficial por não ter as senhas de assinatura; no `fork` passou a usar uma chave descartável por build e o id `com.nesbox.tic.fork`

### Linguagem perdida ao salvar (`fix/lang-chunk`)

O cart pode guardar a linguagem num chunk próprio, e o oficial perde esse chunk ao salvar.

- Correção em `src/cart.c` e teste novo em `tests/cart.c`
- Testes, `clang-format` e `clang-tidy` passam

### Lua 5.5

- Lua 5.5.1 ao lado do 5.3, escolhido pela linha `-- lua: 5.5`; sem a linha, o cart roda no 5.3 como no oficial; versão que a build não tem dá erro no console
- Lua e binding num arquivo só (`onelua.c`), com símbolos `static` para não bater com o 5.3
- `src/api/lua55.c`, `cmake/lua55.cmake`, registro em `src/script.c`
- Demo, bunnymark e teste de conformidade (133 de 133)
- Help: a linha `lua:`
- `new lua` cria cart com `-- lua: 5.5`
- Os antigos `feat/lua55` e `feat/typescript` já estão dentro do `fork`. Para abrir PR deles um dia, dá para recriar a partir de `bee38e1` (Lua 5.5, citar a [#1126](https://github.com/nesbox/TIC-80/issues/1126)) e `229ee47` (TypeScript)

### TypeScript

- `// script: ts`: o [Sucrase](https://github.com/alangpierce/sucrase) 3.35.1 (201 KB, em `vendor/sucrase/`, com `build.sh` para refazer) tira os tipos no início do cart (uns 13 ms) e o código roda no QuickJS do `js`; cada linha fica no lugar, então o erro aponta a linha certa
- `src/api/ts.c` compila o `js.c` de novo com o nome `ts`; `cmake/ts2js.cmake`
- `templates/typescript/tic80.d.ts` e `tsconfig.json`; o `ts-test` confere que toda função de `TIC_API_LIST` está declarada
- Demo, bunnymark, `new ts` e teste de conformidade (133 de 133)
- Uma build só com `ts`, sem `js`, também funciona; no 3DS o `ts` fica desligado, junto com o `js`
- Help: a linguagem `ts`

### Vários scripts num cart: motor

- Arquivos separados por linhas `-- @@@ file: nome.ext`; um arquivo de outra linguagem roda numa VM só dele, aberta no primeiro `require`, e todas dividem a mesma RAM
- `require "nome"`: módulo normal na mesma linguagem, ponte entre linguagens diferentes (passam número, booleano e texto)
- Lua 5.3, Lua 5.5 e JS chamam e são chamados; WASM, Fennel, MoonScript e YueScript só são chamados
- Erro com a linha certa do cart, em qualquer arquivo (Lua e JS)
- `export` html, win e mac juntam tudo num script só quando dá (só Lua 5.3 ou só JS); senão avisam que o cart só roda no player do fork. O `export linux` local usa o executável do fork
- `help files`

### Lançamentos

- Todo push no `fork` roda a Build em todas as plataformas e os testes das features no Linux x64 e arm64, no Windows e no macOS
- Com feature nova (commit `feat...` ou merge de `feat/...`), a Build publica um pre-release `fork-<data>-<commit>` com os players **sem o PRO**: Windows, Linux, Linux arm64, macOS Intel e Apple, web e Android. Os com PRO ficam um dia como artefato e vão para a pasta *TIC-80 fork PRO* no Drive
- Workflow **Fork release** para publicar à mão
- Pre-releases já publicados: `fork-2026.12.21-520ff7d`, `-c0ad697`, `-feb2e25` e `fork-2026.12.22-e1c498b`

### Projeto num repo git: o que já existe

- O cart como árvore de arquivos montada só na memória, sem tocar no disco: um arquivo por script e por parte (`assets/tiles.txt`, `map.txt`...), uma linha por fileira, com linha em branco entre elas e `NNN:` até nas fileiras vazias, para dois aparelhos não darem conflito (`src/studio/cartree.c`)
- Arquivo com marca de conflito é recusado, dizendo qual (o loader da pasta ainda aceita sem avisar e perde os tiles dali para baixo: no teste, sobraram 7 de 181)
- [libgit2](https://github.com/libgit2/libgit2) 1.9.8 em `vendor/` (`BUILD_GIT`, ligado no PC e no Android; GPLv2 com exceção de linkagem, que permite linkar). HTTPS do sistema no Windows e no macOS, mbedTLS 3.6.8 no Linux e no Android
- Clone, pull, commit, push e merge, só com endereço `https://` (`src/studio/git.c`); o pull com conflito não mexe no cart e diz quais arquivos
- Teste com repos locais, sem rede, com o cart só em memória: clone, merge de dois tiles, fast-forward e conflito, nas quatro plataformas de PC

### vVPU

- RAM própria de 64 KB, de `0x18000` a `0x27FFF`, com registradores nos primeiros 64 bytes; `peek`, `poke`, `memcpy` e `memset` chegam até `0x27FFF`; RAM cheia dá erro
- Nos carts WASM, a vVPU fica fora da memória do módulo e é usada pela API
- Núcleo em C: contas com broadcast, `madd`, `lerp`, `wrap`, `clamp`, produto escalar e vetorial, comprimento, distância, normalizar e matriz; recusa formatos que não combinam
- Lua 5.3 e 5.5: `vec(1, 2, 3)`, `vec{{...}}`, `vec.batch(n, dim, ...)`, com operadores. JS e TypeScript: `new Vec(...)`, `Vec.batch(...)`, `data` como `Float32Array`, `Vec<N>` no `tic80.d.ts`. C: `Vec` no `tic80.h`
- Comandos pelos registradores (`NEW`, `FREE`, `GET`, `SET`, `RUN`, números em ponto fixo 16.16, registrador `STATUS`) para as linguagens sem a API
- Funções de desenho e de mapa aceitam um vetor no lugar de `x, y`, e um lote desenha em cada vetor: `pix(estrelas, 12)`
- Medido: mover 10 mil pontos em Lua caiu de 0,40 ms para 0,003 ms
- `help ram` e `help vpu`

### Clock de console antigo

Só no fork (o oficial [recusou limite de CPU](https://github.com/nesbox/TIC-80/issues/1788)). Vale para carts com `-- clock: 3.58`.

- vCPU de 3,58 MHz (Super Nintendo): uma instrução da VM é um ciclo, 59.667 por quadro. vVPU de 10,7 MHz (Super FX): cada conta num componente é um ciclo, 178.333 por quadro
- Contador do Lua 5.3 e 5.5 (um gancho a cada 128 instruções, cobre Fennel, MoonScript e YueScript) e do JS e TypeScript (pela interrupção do QuickJS). Medido: um laço de 30 mil voltas pula 10 quadros a 0,358 MHz nos três
- Passou do limite, o quadro seguinte é pulado; nada trava nem dá erro. Carregar e o `BOOT` não contam
- `new` cria cart com `clock: 3.58`; linguagem sem contador ignora a linha com um aviso
- `help spec`

### Vários scripts num cart: interface

O cart é um cartão de memória: o código (64 KB, 512 KB no PRO) guarda todos os arquivos, em blocos de 1 KB.

- Tela do cartão (ícone na barra, ALT+6): grade de blocos, uma cor por arquivo, lista com nome e blocos. INS cria código, SHIFT+INS cria dados (`.txt`, `.json`, `.csv`), F2 renomeia, CTRL+D copia, DEL apaga com confirmação, ENTER abre
- Arquivos de dados ficam no cart e não rodam; `require` de um deles dá erro e o export recusa juntar
- O editor de código mostra um arquivo por vez, sem as linhas `@@@`; CTRL+PGUP e CTRL+PGDN passam de arquivo; o erro abre o arquivo na linha certa; ALL FILES no menu mostra o código inteiro
- `help files`

### `io` e `os` só do fantasy computer

- `io.open` e `io.lines` só leem os arquivos do próprio cart, pelo nome com extensão (`read`, `lines`, `seek`, `close`; `write` dá erro). `os.time`, `os.clock`, `os.date` e `os.difftime`. Lua 5.3 e 5.5
- Fora: `os.execute`, `os.exit`, `os.remove`, `os.rename`, `os.getenv`, `os.tmpname`, `os.setlocale`, `io.open` fora do cart, `io.popen`, `io.write`, `io.input`
- JS e TypeScript: `readFile("levels.txt")` dá o texto ou `undefined`
- `require` não procura mais `.lua` no disco (no oficial, um cart muda `package.path` e roda qualquer `.lua` da máquina; testado); só `package.preload` e os arquivos do cart; `package.loadlib` saiu. Fica só no fork

### C

- Escolhido o caminho compilado pelo `clang` do PC para WASM (21/12); a comparação com a PicoC está no [plano](plan.md#c-interpretado-ou-compilado)
- `// script: c`, arquivos `.c` e `.h` no cart, cor de sintaxe, outline das funções e `new c` com demo
- Ao rodar, compila só se a fonte mudou (o módulo leva o hash da fonte numa seção do WASM); sem `clang`, roda o módulo que veio no cart; compila sem travar a tela
- `clang --target=wasm32` chamado sem shell, numa pasta temporária, com a saída no console; erro com a linha do cart (`cart:12:5: error: ...`) e o editor vai até ela (`src/studio/ccompile.c`)
- Nada da máquina: `#include` só aceita `tic80.h`, os `.h` do cart e cabeçalhos tipo `stdint.h`; `#embed`, `__has_include`, `_Pragma` e `#pragma GCC dependency` dão erro, mesmo escondidos
- `tic80.h` com a API e um pouco de biblioteca C (`memcpy`, `memset`, `strlen`, `itoa10`, `sinf`, `cosf`, `atan2f`, `sqrtf`...)
- Um `.c` num cart Lua é chamado com `require`; o `export` compila antes e entrega `wasm`, que o oficial roda
- `help files`

### Sugestões e tipos no editor

- Caixa de sugestões sob o cursor, para todas as linguagens: nomes do cart (também dos outros arquivos), palavras da linguagem e a API com os parâmetros. Abre depois de duas letras ou de um ponto, ou com Ctrl+Space; setas escolhem, Tab ou Enter aceitam (Enter quebra a linha se a palavra já é um nome), Esc fecha, o mouse também escolhe. `EDITOR > SUGGEST` liga e desliga
- Cor nova do tema, `TYPE`, o ciano claro (11) quando o tema não a define: tipos embutidos e declarados em TypeScript (`class`, `interface`, `type`, `enum`), em C (`struct`, `enum`, `typedef`) e as anotações dos comentários, como o LuaLS (`---@class`, `---@param`...) e o JSDoc (`{number}`) as leem
- Desempenho: o índice é refeito no máximo a cada 10 ticks e só se o texto mudou (uns 2 ms num cart de 64 KB); a cor dos tipos custa menos de 1,5 ms a mais por edição num cart de 64 KB
- `help hotkeys` e `help files` falam da caixa e da cor; os testes `code-text-test` e `code-suggest-test` entram no CI
- Checagem de tipos do TypeScript (`src/studio/typecheck.c`): depois de uma pausa na digitação, o editor manda os arquivos do cart para o compilador do TypeScript, que roda num QuickJS próprio, numa thread própria, e guarda o último programa para conferir só a edição. Linha com problema ganha uma barra na margem, e a mensagem aparece na barra de status com o cursor nela. `EDITOR > CHECK` liga e desliga; no Android nasce desligada. O `typescript.js` (9 MB) não vem no programa: fica numa pasta `typescript/` do TIC-80, com os `lib.*.d.ts` ao lado, ou onde `TIC80_TYPESCRIPT` apontar. No PC, 1,8 s a primeira checagem de um cart de 64 KB. `typecheck-test` e o teste do editor rodam no CI com o `typescript` do npm
- A checagem conhece os tipos da API do TIC-80 (`print`, `spr`, `btn`, `mouse`, `pix`... o resto entra como `any`) e lê o nível dos alertas de um comentário nas dez primeiras linhas: `// check: unused=warn, implicit-any=off, strict=off` (também com `--`). O problema também é sublinhado no texto, na palavra onde começa
- CI: o pré-lançamento não espera mais o `sdl-macos` nem o runner arm64 do GitHub (sempre sem capacidade); o jogador de Mac arm64 sai de uma build cruzada no runner Intel e é publicado sem teste num Mac de Apple Silicon

### Help

- `help ram` (RAM da vVPU), `help files`, `help vpu`, `help spec` (clock)

## Decisões tomadas

| Decisão | Resposta |
| --- | --- |
| Clocks de 3,58 MHz para a CPU e 10,7 MHz para a vVPU? | Sim (21/12), os números do Super Nintendo e do Super FX |
| Registrar o app OAuth do fork no GitHub? | Sim (21/12): você registra na sua conta, com o *device flow* ligado, e o *Client ID* entra no fork. Até lá, o login é por token |
| A correção do `require` que não lê o disco vai para o oficial? | Não (21/12): fica só no fork |
| C: interpretado ou compilado? | Compilado pelo `clang` do PC (21/12): 2 a 4 vezes mais rápido que o Lua, contra uns 35 vezes mais lento na PicoC |
