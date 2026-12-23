# Roadmap do fork

O que este fork acrescenta ao [TIC-80 oficial](https://github.com/nesbox/TIC-80), em que ordem, e o que falta em cada etapa. Ao terminar uma tarefa, marque a caixa aqui. Os motivos e as medidas de cada escolha estão no [plano](plan.md).

Revisado em 21 de dezembro de 2026. O `main` está no commit `3f80fb39` do oficial (1.5-dev); o que este fork acrescenta fica no branch `fork`.

## Situação

| Etapa | Situação | PR no oficial |
| --- | --- | --- |
| [1. Fork em dia](#1-fork-em-dia) | Feito | – |
| [2. Linguagem perdida ao salvar](#2-linguagem-perdida-ao-salvar-fixlang-chunk) | Falta abrir o PR | Sim |
| [3. Lua 5.5](#3-lua-55-fork) | Pronto no `fork` | Possível |
| [4. TypeScript](#4-typescript-fork) | Pronto no `fork` | Possível, com issue antes |
| [5. Vários scripts: motor](#5-vários-scripts-num-cart-motor-fork) | Pronto no `fork` | Não |
| [6. Projeto num repo git](#6-projeto-num-repo-git-fork) | Cart como árvore e git sem tela prontos; falta login e tela | Não |
| [7. Rust](#7-rust-fork) | Protótipo rodou | Pouco provável |
| [8. vVPU](#8-vvpu-fork) | Pronta no `fork`, menos o Rust | Pouco provável |
| [9. Clock de console antigo](#9-clock-de-console-antigo-fork) | vCPU e vVPU prontas no `fork`; faltam Rust, C e Rhai | Não |
| [10. Vários scripts: interface](#10-vários-scripts-num-cart-interface-fork) | Tela do cartão e editor de um arquivo prontos no `fork` | Não |
| [10b. Sugestões, tipos e checagem no editor](#10b-sugestões-tipos-e-checagem-no-editor-fork) | A começar | Não |
| [11. io e os do fantasy computer](#11-io-e-os-só-do-fantasy-computer-fork) | Pronto no `fork` (Lua) | Não |
| [12. Rhai](#12-rhai-fork) | Protótipo rodou | Pouco provável |
| [13. Help](#13-help) | Em cada etapa e no fim | – |
| [14. C](#14-c-fork) | Pronto no `fork` | Não |

"Protótipo rodou" quer dizer que a parte arriscada funcionou em teste, num código que ainda não foi publicado.

## Lançamentos

- Todo push no `fork` roda a Build em todas as plataformas e os testes das features (Lua, Lua 5.5, JS, TypeScript, vários arquivos, cart como árvore, arquivos do cart, tela do cartão, editor de código, git e a conformidade da API) no Linux x64 e arm64, no Windows e no macOS.
- Se tudo passar e houver commit novo começando com `feat` (ou um merge de `feat/...`) desde o último `fork-*`, a Build publica um pre-release com os players **sem o PRO**: Windows, Linux, Linux arm64, macOS Intel e Apple, web e Android.
- Os players **com o PRO** não vão para o GitHub: ficam um dia como artefato da Build e vão para a pasta *TIC-80 fork PRO* no Drive.
- O console, o 3DS, o Switch, o Raspberry Pi e a web só compilam no CI: não há como rodar os testes neles lá.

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

### 1. Fork em dia

- [x] Código antigo guardado em `antigo/lua54`
- [x] `main` trazido para o commit atual do oficial
- [x] Um clone limpo compila e passa nos 48 testes
- [x] Repositório renomeado para `TIC-80`
- [x] 3DS e Switch passaram no CI com o nome novo (o Android do fork falha por não ter as senhas de assinatura, que são segredos do oficial)

### 2. Linguagem perdida ao salvar (`fix/lang-chunk`)

O cart pode guardar a linguagem num chunk próprio, e o oficial perde esse chunk ao salvar.

- [x] Correção em `src/cart.c` e teste novo em `tests/cart.c`
- [x] Testes, `clang-format` e `clang-tidy` passam
- [ ] [Abrir o PR no oficial](https://github.com/nesbox/TIC-80/compare/main...pessoa736:fix/lang-chunk?expand=1)

### 3. Lua 5.5 (`fork`)

O Lua 5.5.1 entra ao lado do 5.3, escolhido por uma linha no cabeçalho. Sem a linha, o cart roda no 5.3, como no oficial.

```lua
-- script: lua
-- lua: 5.5
```

- [x] Lua 5.5.1 e o binding num arquivo só (`onelua.c`), com símbolos `static` para não bater com o 5.3
- [x] `src/api/lua55.c`, `cmake/lua55.cmake` e registro em `src/script.c`
- [x] Ler a linha `lua:`; um valor desconhecido dá erro no console
- [x] Demo, bunnymark e teste de conformidade
- [x] Help: a linha `lua:`
- [x] No `fork`: `new lua` cria cart com `-- lua: 5.5`
- [ ] PR no oficial, se quiser: recriar o branch a partir do commit `bee38e1` e citar a [#1126](https://github.com/nesbox/TIC-80/issues/1126)

**Pronto quando** um cart com a linha roda no 5.5 e um sem ela continua no 5.3.

### 4. TypeScript (`fork`)

O TypeScript vira JavaScript na hora de rodar, com o [Sucrase](https://github.com/alangpierce/sucrase) embutido (201 KB), e usa o QuickJS que o TIC-80 já tem.

- [ ] Abrir uma issue no oficial antes do PR: em 2017 o autor [recusou pelo peso do compilador](https://github.com/nesbox/TIC-80/issues/290)
- [x] Binding de JS compartilhado: `src/api/ts.c` compila o `js.c` de novo com o nome `ts`, como o Lua 5.5 faz com o `lua.c`
- [x] `src/api/ts.c`, `cmake/ts2js.cmake` e `vendor/sucrase/` (Sucrase 3.35.1, com `build.sh` para refazer)
- [x] `templates/typescript/tic80.d.ts` e `tsconfig.json`; o `ts-test` confere que toda função de `TIC_API_LIST` está declarada
- [x] Demo, bunnymark e teste de conformidade
- [x] Help: a linguagem `ts` (no README, em `new ts` e em `help version`)
- [x] No `fork`: arquivo `.ts` num cart de vários arquivos

**Pronto quando** o cart roda e o VS Code completa a API.

### 5. Vários scripts num cart: motor (`fork`)

O código continua num texto só, dividido por linhas `-- @@@ file: nome.ext`. Um arquivo de outra linguagem roda numa VM só dele, aberta no primeiro `require`, e todas dividem a mesma RAM.

- [x] Separar os arquivos e rodar o principal
- [x] `require "nome"`: módulo normal na mesma linguagem, ponte entre linguagens diferentes
- [x] Erro com a linha certa do cart, em qualquer arquivo (Lua e JS)
- [x] Lua 5.3, Lua 5.5 e JS chamam e são chamados; WASM, Fennel, MoonScript e YueScript são chamados
- [x] `export` html, win e mac juntam tudo num script só quando dá (só Lua 5.3 ou só JS), para rodar no TIC-80 oficial; senão avisam que o cart precisa do player do fork
- [x] Players deste fork no GitHub Releases, para os carts que não dá para juntar: a cada push no `fork` com feature nova, a Build termina publicando um pre-release `fork-<data>-<commit>`, sem o PRO
- [x] Help: `help files`, com `require`, a linha `@@@ file:`, a ponte e o export

**Pronto quando** um cart com Lua e TypeScript roda usando `require`.

### 6. Projeto num repo git (`fork`)

O cart fica ligado a um repo git, com uma tela de git no editor, no PC e no celular. Serve qualquer servidor: GitHub, GitLab, Codeberg ou um próprio. A maquete da tela está no [plano](plan.md#a-tela-de-git).

**Por padrão, tudo continua dentro do `.tic`.** Os scripts são os arquivos virtuais da etapa 5 (`-- @@@ file:`), e a tela de git trata o cart como uma árvore de arquivos sem tirar nada dele: cada script e cada parte (tiles, mapa, sons...) vira um arquivo no commit, montado pela libgit2 direto da memória. O repo local fica escondido na pasta do app. Quem quiser abrir os arquivos em outro editor pede uma pasta de verdade:

```text
meu-jogo/        só com "project meu-jogo"
  main.lua       cabeçalho, com "-- repo: <url>", e código principal
  inimigo.lua    um arquivo por script
  assets/
    tiles.txt    um tile por linha
    map.txt      uma fileira do mapa por linha
```

Os arquivos:

- [x] O cart como árvore: um arquivo por script e por parte, gerado e lido sem tocar no disco (`src/studio/cartree.c`)
- [x] Linha em branco entre as linhas de `assets/`. Sem ela, mudar tiles vizinhos em dois aparelhos dá conflito
- [x] Recusar arquivo com marca de conflito, dizendo qual (o loader da pasta ainda aceita sem avisar e perde os tiles dali para baixo: no teste, sobraram 7 de 181)
- [ ] Opcional: `project <nome>` abre o cart como pasta, portado de `antigo/lua54` sem as pastas do LuaRocks; `save` e `load` de pasta usam as seções de texto de `src/studio/project.c` (pedem `-DBUILD_PRO=On`)
- [ ] Na pasta: `.gitattributes` com `eol=lf` e `.gitignore` com `*.wasm`

O git:

- [x] [libgit2](https://github.com/libgit2/libgit2) 1.9.8 em `vendor/`, compilada pelo CMake (`BUILD_GIT`, ligado no PC e no Android). A licença (GPLv2 com exceção de linkagem) permite linkar no TIC-80
- [x] HTTPS do sistema no Windows e no macOS; mbedTLS 3.6.8 em `vendor/` no Linux e no Android
- [x] Clone, pull, commit, push e merge, aceitando só endereço `https://` (`src/studio/git.c`); o pull com conflito não mexe no cart e diz quais arquivos
- [x] Teste com repos locais, sem rede, com o cart só em memória: clone, merge de dois tiles, fast-forward e conflito, nas quatro plataformas de PC
- [ ] O mesmo teste com a pasta, quando ela existir
- [x] Linhas da árvore: toda fileira de uma parte tem a sua linha, mesmo vazia (`NNN:`), senão dois aparelhos preenchendo fileiras vazias diferentes adicionam linhas no mesmo lugar e dá conflito. Feito; anotado aqui porque muda o formato da pasta também

O login:

- [ ] Registrar um app OAuth do fork no GitHub, com o *device flow* ligado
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

A fonte fica no cart, o `rustc` do PC compila para WASM, e o resultado vai no chunk binário que o TIC-80 já tem.

O C (etapa 14) já fez a parte comum: o hash da fonte no módulo, o compilador chamado sem shell numa pasta temporária, a saída e a linha do erro no console, o `export` como `wasm` (`src/studio/ccompile.c`). O Rust entra pelo mesmo caminho.

- [ ] Ctrl+R compila só se a fonte mudou, comparando o hash
- [ ] Chamar o `rustc` sem shell e sem travar a tela, com a saída no console
- [ ] `tic80.rs` com a API, sem cargo
- [ ] Sem LTO no Ctrl+R (0,16 s) e com LTO no export (até 1 s)
- [ ] Cart baixado roda o WASM que veio junto e nunca compila sozinho. Projeto clonado pergunta antes de compilar
- [ ] Help: `script: rust`

**Pronto quando** o erro do `rustc` aparece no console, com a linha do cart.

### 8. vVPU (`fork`)

Operações em C sobre lotes de vetores: `count` vetores de `dim` componentes em `float`. No teste, mover 10 mil pontos em Lua caiu de 0,40 ms para 0,003 ms.

- [x] RAM própria de 64 KB, de `0x18000` a `0x27FFF`, com os registradores nos primeiros 64 bytes (bytes usados, livres e lotes)
- [x] `peek`, `poke`, `memcpy` e `memset` aceitam endereços até `0x27FFF`
- [x] Criar um lote com a RAM cheia dá erro
- [x] Nos carts WASM (C e Rust), a vVPU fica fora da memória do módulo e é usada pela API (decidido em 22/12)
- [x] Núcleo em C: contas com broadcast, `madd`, `lerp`, `wrap`, `clamp`, produto escalar e vetorial, comprimento, distância, normalizar e matriz
- [x] Clock da vVPU de 10,7 MHz junto com o da vCPU: cada componente que uma operação toca é um ciclo
- [x] Lua 5.3 e 5.5: `vec(1, 2, 3)`, `vec{{...}}`, `vec.batch(n, dim, ...)`, com operadores; o coletor do Lua libera o lote
- [x] JS e TypeScript: `new Vec(1, 2, 3)`, `Vec.batch(...)`, métodos no lugar dos operadores, `data` como `Float32Array`, e `Vec<N>` no `tic80.d.ts`
- [x] C: `Vec` no `tic80.h` (`vec_new`, `vec_madd`, `vec_op`, `vec_read`, `vec_write`...), importações WASM que travam o cart com índice ou formato errado
- [x] O núcleo recusa formatos que não combinam: antes `madd`, `lerp`, `wrap` e `clamp` em Lua e JS liam além do lote menor
- [ ] Rust: a mesma API no `tic80.rs` (com a etapa 7)
- [x] Comandos pelos registradores, para as linguagens sem a API: `NEW`, `FREE`, `GET`, `SET` e `RUN` por `poke`, com números em ponto fixo 16.16 e um registrador de `STATUS`
- [x] Funções de desenho e de mapa aceitam um vetor no lugar de `x, y` (Lua, JS e TS), e um lote desenha em cada vetor: `pix(estrelas, 12)`
- [x] Help: a área nova em `help ram` e as funções em `help vpu`

**Pronto quando** o mesmo exemplo de partículas roda em Lua, JS, TypeScript e Rust.

### 9. Clock de console antigo (`fork`)

Só neste fork: o oficial [recusou limite de CPU](https://github.com/nesbox/TIC-80/issues/1788). Vale para carts com a linha `-- clock: 3.58`; sem ela, o cart roda solto como no oficial.

- [x] vCPU de 3,58 MHz, como o Super Nintendo: uma instrução da VM é um ciclo, 59.667 por quadro
- [x] Contador do Lua 5.3 e 5.5, que também cobre Fennel, MoonScript e YueScript (um gancho a cada 128 instruções)
- [x] Contador do JS e do TypeScript, pela interrupção do QuickJS: cada checagem dele é um ciclo. Medido: um laço de 30 mil voltas pula 10 quadros a 0,358 MHz no Lua, no JS e no TypeScript
- [x] Passou do limite, o quadro seguinte é pulado; nada trava nem dá erro. Carregar e o `BOOT` não contam
- [x] Cart novo (`new`) nasce com a linha `clock: 3.58`, nas linguagens que contam
- [x] Linguagem sem contador ignora a linha, com um aviso no console
- [x] Help: `help spec`
- [x] vVPU de 10,7 MHz, como o Super FX: cada conta num componente é um ciclo, 178.333 por quadro (com a etapa 8)
- [ ] Rhai (contador de operações), quando ele chegar
- [ ] Rust e C: um contador posto no WASM ao compilar

**Pronto quando** um cart com a linha fica lento no mesmo ponto em Lua e em TypeScript.

### 10. Vários scripts num cart: interface (`fork`)

O cart é um cartão de memória: o pedaço de código (64 KB, 512 KB no PRO) guarda todos os arquivos, e cada arquivo ocupa blocos de 1 KB, como no cartão do PS1.

- [x] Tela própria do cartão, com o ícone de cartão na barra (ALT+6): grade de blocos (64, ou 512 no PRO), uma cor por arquivo, e a lista com nome e blocos
- [x] Criar arquivo de código (INS) e de dados `.txt` `.json` `.csv` (SHIFT+INS), renomear (F2), copiar (CTRL+D), apagar com confirmação (DEL) e abrir (ENTER ou clique duplo); tudo tem que caber no cartão
- [x] Arquivos de dados: ficam no cart e não rodam; `require` de um deles dá erro, e o export recusa juntar um cart que tem
- [x] O editor de código mostra um arquivo por vez, sem as linhas `@@@`; CTRL+PGUP e CTRL+PGDN passam de arquivo; o erro de um arquivo abre ele na linha certa
- [x] Opção ALL FILES no menu do editor para ver o código inteiro, como antes
- [x] Help: `help files` com a tela do cartão e as teclas
- [x] Ler os arquivos de dados de dentro do cart, com o `io` da etapa 11 (Lua)

**Pronto quando** dá para editar um cart de três arquivos sem ver as linhas `@@@`.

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

**Pronto quando** um erro de tipo aparece na margem sem travar a digitação, e a caixa sugere uma função de outro arquivo.

### 11. `io` e `os` só do fantasy computer (`fork`)

O `os` e o `io` do código antigo não voltam: davam ao cart acesso à máquina de verdade. Voltaram só as partes que servem dentro do TIC-80, sem sair dele.

- [x] `io.open` e `io.lines` só leem os arquivos do próprio cart, pelo nome com extensão (`levels.txt`, `main.lua`): um `-- @@@ file: fases.txt` vira dados que o jogo lê (fases, diálogos, tabelas), sem virar código. O arquivo tem `read` (`"l"`, `"L"`, `"n"`, `"a"` ou um número), `lines`, `seek` e `close`; `write` e abrir com outro modo dão erro
- [x] `os.time`, `os.clock`, `os.date` e `os.difftime`, que só dão o relógio
- [x] Nada de `os.execute`, `os.exit`, `os.remove`, `os.rename`, `os.getenv`, `os.tmpname`, `os.setlocale`, nem `io.open` fora do cart, `io.popen`, `io.write` ou `io.input`
- [x] Lua 5.3 e Lua 5.5
- [x] Help: `help files`
- [x] JS e TypeScript leem os arquivos de dados com `readFile("levels.txt")`, que dá o texto ou `undefined`

Já feito no `fork`, pelo mesmo princípio, e que fica só no fork:

- [x] `require` não procura mais `.lua` no disco: o Lua do TIC-80 oficial deixa um cart mudar `package.path` e rodar qualquer `.lua` da máquina com `require` (testado). No fork, ele só acha `package.preload` e os arquivos do cart; `package.loadlib` saiu

### 12. Rhai (`fork`)

Por último, porque nada depende dele. Custa 2,2 MB, exige cargo na build e é de 5 a 13 vezes mais lento que o Lua nos testes.

- [ ] Crate em `src/api/rhai/` e ponte em `src/api/rhai.c`
- [ ] Desligado por padrão; liga com `-DBUILD_WITH_RHAI=ON`
- [ ] Linux, Windows e macOS primeiro
- [ ] Contador de operações ligado ao clock
- [ ] Help: a linguagem `rhai`

**Pronto quando** a demo de partículas roda em Rhai dentro do clock de 3,58 MHz.

### 13. Help

Cada etapa já atualiza o `help` da sua parte. No fim, uma revisão no `main` confere tudo junto:

- [ ] `help spec`: linguagens novas, vVPU e clocks
- [x] `help ram`: a RAM da vVPU
- [ ] `help api`: as funções da vVPU
- [ ] `help commands`: os comandos de git
- [ ] `help keys` e `help hotkeys`: a tela de git e as abas de arquivo
- [ ] `help license`: libgit2, Sucrase, Rhai e Lua 5.5

**Pronto quando** tudo o que o fork acrescenta aparece no `help`.

### 14. C (`fork`)

Pedido em 21 de dezembro. Há dois caminhos, e dá para ter os dois:

- **Interpretado dentro do TIC-80**, com a [PicoC](https://github.com/jpoirier/picoc) (licença BSD de 3 cláusulas, cerca de 3.500 linhas de C). Roda em todo lugar, celular e web inclusive, sem instalar nada. Dela sai o que chega à máquina (arquivos do `stdio`, `system`). É um C quase completo e uns 35 vezes mais lento que o Lua; a PicoC não recebe commit desde 2022.
- **Compilado pelo `clang` do PC para WASM**, como o Rust da etapa 7, e usando a mesma máquina: hash da fonte, compilador chamado sem shell, saída no console, chunk binário. É C de verdade e rápido, e o cart exportado roda em qualquer TIC-80. Só compila no PC com `clang` e `wasm-ld`; no celular, o cart roda o WASM que veio junto.

Medido em 21 de dezembro, neste PC, com os mesmos dois testes em cada linguagem (o melhor de três):

| | `fib(30)` recursivo | Tela inteira escrita 300 vezes | Contra o Lua 5.3 |
| --- | --- | --- | --- |
| C compilado, rodando no wasm3 do TIC-80 | 0,027 s | 0,053 s | 2 a 4 vezes mais rápido |
| Lua 5.5 | 0,045 s | 0,173 s | 1,2 a 1,3 vez mais rápido |
| Lua 5.3 | 0,060 s | 0,215 s | – |
| JS (QuickJS) | 0,067 s | 0,362 s | 1,1 a 1,7 vez mais lento |
| C na PicoC | 1,972 s | 8,039 s | 33 a 37 vezes mais lento |

Na PicoC, passar uma vez por todos os pixels da tela leva 27 ms, mais que um quadro inteiro (16,7 ms). Ela também travou num `fib` escrito com `?:`.

- [x] Escolher o caminho (21/12): **compilado pelo `clang` do PC**, junto com o Rust da etapa 7
- [x] `// script: c`, arquivos `.c` e `.h` no cart, cor de sintaxe, outline das funções e `new c` com um demo
- [x] Ao rodar, compila só se a fonte mudou: o módulo leva o hash da fonte numa seção própria do WASM. Sem `clang`, roda o módulo que veio no cart
- [x] Chama o `clang --target=wasm32` sem shell, numa pasta temporária, com a saída no console
- [x] Erro com a linha certa do cart (`cart:12:5: error: ...`), e o editor vai até ela
- [x] Nada da máquina: o `#include` só aceita o `tic80.h`, os `.h` do cart e os cabeçalhos tipo `stdint.h`; `#embed`, `__has_include`, `_Pragma` e `#pragma GCC dependency` dão erro, mesmo escondidos por comentário, `\` no fim da linha ou `%:`
- [x] `tic80.h` com a API e um pouco de biblioteca C (`memcpy`, `memset`, `strlen`, `itoa10`, `sinf`, `cosf`, `atan2f`, `sqrtf`...)
- [x] Um arquivo `.c` num cart Lua é chamado com `require`, como o WASM
- [x] O `export` compila antes e transforma o cart em `wasm`, que o TIC-80 oficial roda
- [x] Help: `help files`
- [x] Compila sem travar a tela: o console diz que está compilando e o cart roda quando termina

**Pronto quando** um cart em C desenha na tela, e um cart Lua chama um arquivo C com `require`.

## Decisões tomadas

| Decisão | Resposta |
| --- | --- |
| Clocks de 3,58 MHz para a CPU e 10,7 MHz para a vVPU? | Sim (21/12), os números do Super Nintendo e do Super FX |
| Registrar o app OAuth do fork no GitHub? | Sim (21/12): você registra na sua conta, com o *device flow* ligado, e o *Client ID* entra no fork. Até lá, o login é por token |
| A correção do `require` que não lê o disco vai para o oficial? | Não (21/12): fica só no fork |

| C como linguagem: interpretado ou compilado? | Compilado pelo `clang` do PC (21/12): 2 a 4 vezes mais rápido que o Lua, contra uns 35 vezes mais lento na PicoC |

## Decisões em aberto

Nenhuma por enquanto.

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
