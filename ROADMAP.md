# Roadmap do fork

O que **falta** fazer neste fork do [TIC-80 oficial](https://github.com/nesbox/TIC-80). O que já está pronto fica no [CHANGELOG.md](CHANGELOG.md); os motivos e as medidas de cada escolha, no [plano](plan.md). Ao terminar uma tarefa, ela sai daqui e entra no changelog.

Revisado em 24 de dezembro de 2026. O `main` está no commit `3f80fb39` do oficial (1.5-dev); o que este fork acrescenta fica no branch `fork`. Os números das etapas são os de sempre, então as que já acabaram deixam buracos.

## Situação

| Etapa | O que falta | PR no oficial |
| --- | --- | --- |
| [2. Linguagem perdida ao salvar](#2-linguagem-perdida-ao-salvar-fixlang-chunk) | Abrir o PR | Sim |
| [3. Lua 5.5](#3-lua-55-fork) | Só se quiser propor ao oficial | Possível |
| [4. TypeScript](#4-typescript-fork) | Só se quiser propor ao oficial, com issue antes | Possível |
| [6. Projeto num repo git](#6-projeto-num-repo-git-fork) | Login, tela de git e a pasta opcional | Não |
| [7. Rust](#7-rust-fork) | Tudo, menos o protótipo | Pouco provável |
| [8. vVPU](#8-vvpu-fork) | A API no Rust | Pouco provável |
| [9. Clock de console antigo](#9-clock-de-console-antigo-fork) | Contadores do Rhai, Rust e C | Não |
| [10b. Sugestões, tipos e checagem no editor](#10b-sugestões-tipos-e-checagem-no-editor-fork) | **Em andamento** | Não |
| [12. Rhai](#12-rhai-fork) | Tudo, menos o protótipo | Pouco provável |
| [13. Help](#13-help) | Revisão final | – |

Sem pendência: 1 (fork em dia), 5 (vários scripts: motor), 10 (vários scripts: interface), 11 (`io` e `os`) e 14 (C). Os lançamentos automáticos também estão no changelog.

"Protótipo rodou" quer dizer que a parte arriscada funcionou em teste, num código que ainda não foi publicado.

**Esperando você:** o app OAuth do GitHub com *device flow* (etapa 6), abrir o PR da etapa 2, e liberar `static.rust-lang.org` em Configurações → Capabilities para o Rust (etapas 7, 8, 9 e 12).

## Branches

Ficam só quatro:

- **`fork`**: tudo o que este fork acrescenta, num branch só: Lua 5.5, TypeScript, vários scripts, git, Rust, vVPU, clock, Rhai e o `io` e `os` só do fantasy computer.
- **`fix/...`**: uma correção para o oficial, saindo do `main` **do oficial** e levando só ela. Hoje há o `fix/lang-chunk`. Depois de aberto o PR, ele também entra no `fork` por merge.
- **`main`**: igual ao oficial, para comparar e para começar um `fix/` novo. Não dá para apagar enquanto for o branch padrão.
- **`doc`**: os documentos, que não trocam PR com ninguém (ver o [README](README.md)).

Cada feature atualiza o `help` da sua parte. Os antigos `feat/lua55` e `feat/typescript` já estão dentro do `fork`; se um dia for abrir PR deles, dá para recriá-los a partir dos commits `bee38e1` (Lua 5.5) e `229ee47` (TypeScript).

Para ver o fork inteiro no GitHub, dá para trocar o branch padrão do repositório para `fork` em Settings → General → Default branch.

```sh
git remote add oficial https://github.com/nesbox/TIC-80   # só na primeira vez
git fetch oficial
git switch --no-track -c fix/nome oficial/main            # começar uma correção para o oficial
git rebase oficial/main                                   # antes do PR
git switch fork && git merge fix/nome                     # levar a correção para o fork
```

## Etapas

### 2. Linguagem perdida ao salvar (`fix/lang-chunk`)

Correção e teste prontos, e passam no `clang-format` e no `clang-tidy`.

- [ ] [Abrir o PR no oficial](https://github.com/nesbox/TIC-80/compare/main...pessoa736:fix/lang-chunk?expand=1)

### 3. Lua 5.5 (`fork`)

Pronto no `fork`. Falta só, se quiser:

- [ ] PR no oficial: recriar o branch a partir do commit `bee38e1` e citar a [#1126](https://github.com/nesbox/TIC-80/issues/1126)

### 4. TypeScript (`fork`)

Pronto no `fork`. Falta só, se quiser:

- [ ] Abrir uma issue no oficial antes do PR: em 2017 o autor [recusou pelo peso do compilador](https://github.com/nesbox/TIC-80/issues/290). Depois, recriar o branch a partir do commit `229ee47`

### 6. Projeto num repo git (`fork`)

O cart fica ligado a um repo git, com uma tela de git no editor, no PC e no celular. Serve qualquer servidor: GitHub, GitLab, Codeberg ou um próprio. A maquete da tela está no [plano](plan.md#a-tela-de-git). Já existem o cart como árvore de arquivos e o git por dentro (clone, pull, commit, push e merge), sem login nem tela.

**Por padrão, tudo continua dentro do `.tic`.** Quem quiser abrir os arquivos em outro editor pede uma pasta de verdade:

```text
meu-jogo/        só com "project meu-jogo"
  main.lua       cabeçalho, com "-- repo: <url>", e código principal
  inimigo.lua    um arquivo por script
  assets/
    tiles.txt    um tile por linha
    map.txt      uma fileira do mapa por linha
```

A pasta (opcional):

- [ ] `project <nome>` abre o cart como pasta, portado de `antigo/lua54` sem as pastas do LuaRocks; `save` e `load` de pasta usam as seções de texto de `src/studio/project.c` (pedem `-DBUILD_PRO=On`)
- [ ] Na pasta: `.gitattributes` com `eol=lf` e `.gitignore` com `*.wasm`
- [ ] O mesmo teste de git com a pasta, quando ela existir

O login:

- [ ] Registrar um app OAuth do fork no GitHub, com o *device flow* ligado (você registra; o *Client ID* entra no fork)
- [ ] Login com código no GitHub e no GitLab (17.1 ou mais novo)
- [ ] Token colado, para os outros servidores
- [ ] Token guardado na pasta do app, como o login do tic80.com
- [ ] Nome e e-mail do autor dos commits escritos à mão, perguntados no primeiro commit e guardados nas opções

A tela:

- [ ] Editor novo, ao lado dos de código, sprites, mapa, sons e música
- [ ] Aba CHANGES: mudanças por parte do cart, mensagem e botões PULL, COMMIT e PUSH
- [ ] Aba HISTORY: commits e abrir uma versão antiga
- [ ] Aba CONFLICTS: tile em conflito lado a lado, escolhido com KEEP
- [ ] Atalhos no console: `git push`, `git pull` e `git clone`
- [ ] Help: os comandos, a tecla da tela e a licença da libgit2

Na web, no 3DS, no Switch e no Raspberry Pi sem sistema não há git: a libgit2 não roda no navegador, e os outros não têm rede ou arquivos do jeito que ela precisa.

**Pronto quando** um PC e um celular mudam partes diferentes do mesmo jogo e o PULL junta tudo.

### 7. Rust (`fork`)

A fonte fica no cart, o `rustc` do PC compila para WASM, e o resultado vai no chunk binário que o TIC-80 já tem. O C (etapa 14, pronta) já fez a parte comum: o hash da fonte no módulo, o compilador chamado sem shell numa pasta temporária, a saída e a linha do erro no console, o `export` como `wasm` (`src/studio/ccompile.c`). O Rust entra pelo mesmo caminho. Só o protótipo rodou.

- [ ] Ctrl+R compila só se a fonte mudou, comparando o hash
- [ ] Chamar o `rustc` sem shell e sem travar a tela, com a saída no console
- [ ] `tic80.rs` com a API, sem cargo
- [ ] Sem LTO no Ctrl+R (0,16 s) e com LTO no export (até 1 s)
- [ ] Cart baixado roda o WASM que veio junto e nunca compila sozinho. Projeto clonado pergunta antes de compilar
- [ ] Help: `script: rust`

**Pronto quando** o erro do `rustc` aparece no console, com a linha do cart.

### 8. vVPU (`fork`)

Pronta no `fork` em Lua, JS, TypeScript e C.

- [ ] Rust: a mesma API no `tic80.rs` (com a etapa 7)

**Pronto quando** o mesmo exemplo de partículas roda em Lua, JS, TypeScript e Rust.

### 9. Clock de console antigo (`fork`)

Pronto em Lua, JS e TypeScript, e na vVPU.

- [ ] Rhai (contador de operações), quando ele chegar
- [ ] Rust e C: um contador posto no WASM ao compilar

**Pronto quando** um cart com a linha fica lento no mesmo ponto em Lua e em TypeScript (já é verdade) e nas linguagens de WASM.

### 10b. Sugestões, tipos e checagem no editor (`fork`)

Para todas as linguagens. **Desempenho vem primeiro**: nada disso pode travar a digitação nem o Ctrl+R.

A caixa de sugestões:

- [ ] Abre enquanto se digita e sugere funções da API (com os parâmetros), variáveis e funções do cart, o que vem dos arquivos do `require` e as palavras-chave da linguagem
- [ ] Pequena: poucas linhas, logo abaixo do cursor, sem cobrir a linha que se está escrevendo; Tab ou Enter aceita, Esc fecha
- [ ] A lista sai de um índice do cart refeito em segundo plano, só das linhas que mudaram

Os tipos:

- [ ] Nomes de tipo (`number`, `string`, interfaces, classes, enums) na cor 11 da paleta, o ciano claro, como uma cor nova do tema do editor
- [ ] Tipo escrito na variável (TypeScript) ou em comentário: `---@type number` e `---@class` no Lua, como o LuaLS lê, e `/** @type {number} */` no JS

A checagem:

- [ ] TypeScript conferido por inteiro, com o compilador do TypeScript rodando numa thread própria, depois de uma pausa na digitação, e mostrando os erros na margem do editor
- [ ] Nível de cada alerta por metadata, como num eslint: `-- check: unused=warn, implicit-any=off, strict=error` no cabeçalho
- [ ] Ligar a um language server quando houver um instalado no PC, começando pelo LuaLS no Lua: o TIC-80 abre o programa e passa os arquivos do cart como documentos em memória
- [ ] No celular, sem language server, a caixa e as cores continuam; a checagem completa do TypeScript fica desligada por padrão, ligável nas opções
- [ ] Medir: quanto tempo leva a checagem de um cart de 64 KB no PC e no celular, e quanta memória ela usa
- [ ] Help: a caixa, a cor dos tipos e a linha `check:`

**Pronto quando** um erro de tipo aparece na margem sem travar a digitação, e a caixa sugere uma função de outro arquivo.

### 12. Rhai (`fork`)

Por último, porque nada depende dele. Custa 2,2 MB, exige cargo na build e é de 5 a 13 vezes mais lento que o Lua nos testes. Só o protótipo rodou.

- [ ] Crate em `src/api/rhai/` e ponte em `src/api/rhai.c`
- [ ] Desligado por padrão; liga com `-DBUILD_WITH_RHAI=ON`
- [ ] Linux, Windows e macOS primeiro
- [ ] Contador de operações ligado ao clock
- [ ] Help: a linguagem `rhai`

**Pronto quando** a demo de partículas roda em Rhai dentro do clock de 3,58 MHz.

### 13. Help

Cada etapa atualiza o `help` da sua parte. Já estão `ram`, `files`, `vpu` e o clock em `spec`. No fim, uma revisão no `main` confere tudo junto:

- [ ] `help spec`: revisar com as linguagens novas, a vVPU e os clocks
- [ ] `help api`: revisar as funções da vVPU
- [ ] `help keys` e `help hotkeys`: a tela de git e as abas de arquivo
- [ ] `help commands`: os comandos de git (com a etapa 6)
- [ ] `help license`: libgit2, Sucrase, Rhai e Lua 5.5

**Pronto quando** tudo o que o fork acrescenta aparece no `help`.

## Antes de abrir um PR no oficial

As regras e o que o oficial já recusou estão no [plano](plan.md#contribuir-com-o-oficial). O CI do oficial confere:

- `clang-format` 20.1.6 nos arquivos alterados
- `clang-tidy` 20.1.0
- Nenhum aviso com `-Wall -Wextra -Werror`
- `ctest` passa com `-DBUILD_TESTS=ON`

Linguagem nova também precisa de:

- `src/api/<lang>.c`, `cmake/<lang>.cmake` e registro em `src/script.c`
- Demo e bunnymark em `demos/`
- Teste em `tests/conformance/probes/`
- Nome nas listas de `build.yml`, `assets.sh`, `package.sh` e `check-export-stubs.sh`
