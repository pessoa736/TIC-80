# Plano da patch do TIC-80

> **Mudou de lugar em 25 de dezembro de 2026.** A versão em dia destes documentos está no branch [`doc` do Ticotico](https://github.com/pessoa736/ticotico/tree/doc), que é o antigo branch `fork` com nome e repositório próprios. Este repositório fica só para sugerir correções ao TIC-80 oficial.

Revisado em 20 de dezembro de 2026 · Davi

Cópia do plano feito no Claude. O [ROADMAP.md](ROADMAP.md) tem o que falta fazer, em forma de lista de tarefas, e o [CHANGELOG.md](CHANGELOG.md) tem o que já está pronto.

A patch vira nove branches, e as partes mais arriscadas já rodaram num protótipo em cima do TIC-80 oficial atual (1.5-dev).

- **O que entra:** vários scripts num cart, TypeScript, Rust, Rhai, vVPU, Lua 5.5, projeto num repo git, clock de console antigo e o conserto de um bug do oficial.
- **O que tem chance no oficial:** o `fix/lang-chunk`, e o Lua 5.5 e o TypeScript, que estão no `fork` e podem ganhar branch próprio para PR. Arquivos dentro do cart, limite de CPU e compilador embutido o autor já recusou, então essas partes ficam só no seu fork.
- **Próximo passo:** abrir o PR do `fix/lang-chunk`. Lua 5.5, TypeScript e o motor de vários scripts já estão no `fork`.

Os tempos deste documento saíram de uma máquina de teste com 2 núcleos. No seu PC os números mudam, mas a proporção entre as linguagens deve ficar parecida.

## O fork hoje

O `main` do [TIC-80](https://github.com/pessoa736/TIC-80) é igual ao oficial desde 20 de dezembro e compila a partir de um clone limpo. O repositório se chamava `TIC-80-lua54` e foi renomeado no mesmo dia. O código anterior está no branch `antigo/lua54`, com estes problemas:

| Problema no código antigo | O que acontece | No `main` novo |
| --- | --- | --- |
| `vendor/lua` aponta para o commit `ab5cef04` | Esse commit não existe no repositório do Lua, e o `git submodule update` para ali | Resolvido |
| `.gitmodules` sem `quickjs`, `wasm3` e outros 8 | JS e WASM nem baixam | Resolvido |
| 367 commits atrás do oficial, 18 à frente | Um merge direto dá conflito em 11 arquivos; o pior é o `console.c`, com cerca de 1.300 linhas suas | Resolvido, mas suas 18 mudanças precisam ser portadas à mão |
| Template de Rust antigo | Falha no link com Rust 1.97 (`undefined symbol: btn`) | Resolvido |
| `export` baixa o player do tic80.com | O jogo exportado roda no player oficial, sem nada do fork | Ver a seção de vários scripts |

O GitHub aceita [um fork por conta](https://lists.boost.org/archives/list/boost@lists.boost.org/thread/HJXHURCFA3DJBBTBW2FUIGI2I4DNQEZA/) para cada repositório. Por isso este foi reaproveitado, em vez de criar outro:

- [x] Copiar o `main` antigo para o branch `antigo/lua54`
- [x] Trazer o `main` do fork para o commit atual do oficial
- [x] Renomear o repositório para `TIC-80`
- [x] `io` e `os` só do fantasy computer (Lua)

## Branches

Tudo o que o fork acrescenta fica num branch só, o `fork`. Só as correções para o oficial (`fix/...`, hoje o `fix/lang-chunk`) têm branch próprio, saindo do `main` do oficial. Lua 5.5 e TypeScript, que também poderiam virar PR, já estão no `fork`; o branch de cada um pode ser recriado a partir do commit dele quando for a hora.

| Branch | Entrega | Tamanho | PR no oficial |
| --- | --- | --- | --- |
| `fix/lang-chunk` | Conserta um bug: ao salvar, o cart perde a linguagem gravada fora do comentário script: | 1 linha + teste | Sim, e é o melhor primeiro PR |
| `fork` | Lua 5.5 escolhido pela linha `-- lua: 5.5`; sem ela, o cart fica no 5.3 | Pequeno | Possível: o autor [deixou essa porta aberta](https://github.com/nesbox/TIC-80/issues/1126) |
| `fork` | Linguagem `ts` | Pequeno | Possível, abrindo uma issue antes. Em 2017 ele [recusou pelo peso](https://github.com/nesbox/TIC-80/issues/290) do compilador inteiro, e o Sucrase é leve |
| `fork` | Vários arquivos e linguagens num cart | Grande | Não: [recusado em 6 de dezembro](https://github.com/nesbox/TIC-80/issues/569) |
| `fork` | Projeto em pasta e tela de git no editor, no PC e no celular | Grande | Não: para projeto em vários arquivos, ele [indica ferramentas externas](https://github.com/nesbox/TIC-80/issues/2639) |
| `fork` | `script: rust` com compilação no Ctrl+R | Médio | Baixa: ele prefere [cart com o WASM pronto](https://github.com/nesbox/TIC-80/issues/1849) |
| `fork` | Vetores e lotes, com RAM própria | Grande | Baixa: função nova da API precisa existir nas 15 linguagens |
| `fork` | Clock de console antigo para a CPU e a vVPU | Médio | Não: ele [recusou limite de CPU](https://github.com/nesbox/TIC-80/issues/1788) em dezembro |
| `fork` | Linguagem `rhai` | Médio | Baixa: obriga a ter Rust na build |

Linguagem nova de colaborador entra mesmo: [YueScript](https://github.com/nesbox/TIC-80/pull/2743), [MiniScript](https://github.com/nesbox/TIC-80/pull/2992), [Forth](https://github.com/nesbox/TIC-80/pull/2947) e [Gravity](https://github.com/nesbox/TIC-80/pull/3083) foram aceitos assim.

Duas regras evitam dor de cabeça:

- **Um branch de PR não depende de outro.** O que liga dois deles, como o `Vec<3>` do TypeScript, vai em commit no `fork`.
- **Atualize com rebase** em cima do `main` oficial antes de abrir o PR. Ele recebeu 367 commits desde que seu fork saiu.

Os documentos do fork, este plano e o roadmap, ficam no branch [`doc`](https://github.com/pessoa736/TIC-80/tree/doc). Ele não tem nenhum commit em comum com os outros branches, então o GitHub não consegue abrir PR dele nem para ele.

## TypeScript

O cart TypeScript vira JavaScript na hora de rodar e usa o QuickJS que o TIC-80 já tem. Quem converte é o [Sucrase](https://github.com/alangpierce/sucrase) (licença MIT), embutido no binário, do mesmo jeito que o compilador do Fennel já vai embutido hoje.

Isso rodou no núcleo do TIC-80 com classes, genéricos, interfaces e enum:

- **Tamanho:** 201 KB embutidos (47 KB comprimidos).
- **Tempo:** 16 ms para carregar e cerca de 2,8 ms por KB de código. Um cart de 47 KB é convertido em 0,13 s.
- **Erros:** a linha do erro é a mesma do arquivo `.ts`, porque o Sucrase não mexe nas quebras de linha.

**Limites:** ele só apaga os tipos, não confere. A checagem fica no VS Code, com um `tic80.d.ts` que o plano também entrega.

| O que muda | Onde |
| --- | --- |
| Binding de JS separado em `jsapi`, como o Lua já faz com `luaapi` | `src/api/js.c`, `src/api/jsapi.c` |
| Linguagem `ts`, extensão `.ts` | `src/api/ts.c`, `src/script.c`, `cmake/ts.cmake` |
| Sucrase empacotado | `vendor/sucrase/` |
| Tipos da API, gerados a partir de `TIC_API_LIST` | `templates/typescript/tic80.d.ts` |
| Demo, bunnymark e teste de conformidade | `demos/`, `tests/conformance/probes/ts.ts` |

## Rust

A fonte em Rust fica no cart, o `rustc` do seu computador compila para WASM, e o resultado vai no chunk binário que o TIC-80 já tem. O TIC-80 não embute compilador nenhum: ele só chama o que estiver instalado.

1. Você escreve o cart com `// script: rust` e aperta Ctrl+R.
2. O TIC-80 compara o hash da fonte com o hash da última compilação. Se for igual, roda direto.
3. Se mudou, ele grava a fonte e o `tic80.rs` (a API) numa pasta temporária e chama o `rustc`.
4. Erro de compilação aparece no console, com a linha do cart. Se compilou, o WASM entra no cart e roda.

Dispensar o cargo é o que deixa isso rápido. Com o Rust 1.97, um cart com `Vec` e `format!` compilou assim:

| Modo | Tempo | WASM |
| --- | --- | --- |
| `rustc` sem LTO, para o Ctrl+R | 0,16 s | 22 KB |
| `rustc` com LTO, para exportar | 0,75 a 1 s | 18 KB |

**Limites:**

- **Sem crates**, por causa do `rustc` direto. Quem quiser crate continua com o template de cargo e `import binary`.
- **256 KB** é o máximo do WASM no cart. O programa tem 160 KB de memória, já descontados os 96 KB do console.
- **O WASM é interpretado** (wasm3), não nativo. Movendo 10 mil partículas, deu 2,3 vezes a velocidade do Lua; escrevendo pixels direto na RAM, 7 vezes.
- **Cart baixado nunca compila sozinho.** Ele roda o WASM que veio junto, e só recompila se você mexer na fonte. Sem isso, um `include_str!` malicioso copiaria um arquivo seu para dentro do cart.

Na web e no celular dá para rodar um cart Rust, mas não para editar.

### O que o oficial pensa de Rust

O oficial aceita Rust do jeito dele: compilado fora, com o cargo, e colocado no cart já pronto. O [template oficial](https://github.com/nesbox/TIC-80/tree/main/templates/rust) gera um `cart.wasm`, que entra com `import binary`.

- **Compilador dentro do TIC-80, não.** Em 6 de dezembro o nesbox fechou a [#1849](https://github.com/nesbox/TIC-80/issues/1849) dizendo que carts levam o WASM binário. Em 2022, o colaborador joshgoebel [escreveu](https://github.com/nesbox/TIC-80/issues/2059) que embutir compiladores de Go, Rust ou D está fora do escopo do projeto. Por isso o `feat/rust`, que chama o `rustc` do seu PC, fica no fork.
- **O endereço 0 atrapalha.** O Rust trata o endereço 0 como ponteiro nulo, e a RAM do TIC-80 começa ali. O template reserva os primeiros 96 KB e pede `read_volatile` e `write_volatile`. Mudar o mapa de memória só para o Rust teve a [oposição do joshgoebel](https://github.com/nesbox/TIC-80/issues/1784) em 2022.
- **O Rust novo quebrou o template.** A [#2953](https://github.com/nesbox/TIC-80/issues/2953), aberta desde junho, mostra o mesmo `undefined symbol` que o protótipo encontrou. O conserto é `-Clink-arg=--allow-undefined` ou `#[link(wasm_import_module = "env")]`.
- **Desempenho.** No PC, o WASM roda no wasm3, que é um interpretador. Em 9 de dezembro o nesbox abriu a [#3275](https://github.com/nesbox/TIC-80/issues/3275) para rodar o WASM no motor do próprio navegador, cerca de 10 vezes mais rápido num cart pesado, só na versão web.
- **Rust dentro do código do TIC-80.** Não achei nenhuma conversa sobre isso, nem sobre o Rhai. A build já pede Ruby para compilar o mruby, então exigir outra ferramenta tem precedente. O difícil é compilar Rust para todas as plataformas do oficial, do Android ao 3DS.

## Rhai

O Rhai entra como um crate Rust compilado em biblioteca estática e ligado ao núcleo em C. Um cart em Rhai já rodou assim, com BOOT, TIC, vetores e erro com número de linha.

São duas metades: `src/api/rhai.c` fala com o TIC-80, e `src/api/rhai/` (o crate) cuida do motor. O C passa uma tabela de funções (`cls`, `pix`, `spr`...) para o Rust, então o crate não precisa conhecer as structs do TIC-80.

Uma diferença pega quem vem do Lua: só `TIC`, `BOOT` e as outras chamadas do console enxergam as variáveis globais do cart. **Função chamada por outra função não enxerga.** Ela recebe por parâmetro ou usa `this`, um objeto que dura o cart inteiro:

```
fn BOOT()  { this.t = 0; this.p = vec([100.0, 50.0]); }
fn TIC()   { this.passo(); cls(0); circ(this.p, 8, 9); }
fn passo() { this.t += 1; }
```

- **Velocidade:** de 8 a 13 vezes mais lento que o Lua, conforme o teste. Encher a tela pixel a pixel leva 11 ms dos 16,7 ms do quadro. Serve para lógica de jogo, não para efeito por pixel.
- **Tamanho:** 2,2 MB a mais no binário.
- **Build:** passa a exigir cargo, por isso fica desligado por padrão (`-DBUILD_WITH_RHAI=ON`), fora até do `BUILD_WITH_ALL`.
- **Plataformas:** começa em Linux, Windows e macOS. Web e Android pedem um alvo Rust a mais; 3DS e Switch ficam de fora.

### Desempenho

O Rhai fica no plano. Para ver o que o deixaria mais rápido, rodei os mesmos três testes no Lua 5.3 e no Rhai 1.27, fora do TIC-80:

| Teste | Lua 5.3 | Rhai | Rhai / Lua |
| --- | --- | --- | --- |
| Laço de 1 milhão de voltas | 16 ms | 168 ms | 10× |
| Mover 1.000 coelhos | 0,07 ms | 0,83 ms | 12× |
| Plasma, 32.640 chamadas de `pix` | 1,4 ms | 7,7 ms | 5,5× |

No plasma, o `pix` do Lua era uma função Lua e o do Rhai, nativa, o que favorece o Rhai.

- **Opções de compilação não ajudam.** A otimização `Full` e o modo `unchecked` mudaram menos de 5%, dentro do ruído da medida.
- **O que ajuda é tirar o trabalho pesado do script.** Lote na vVPU e desenho em lote rodam em C: mover 10 mil pontos leva 0,003 ms.
- **Com o clock do fork, sobra tempo.** O Rhai faz de 35 a 62 milhões de operações por segundo nesta máquina, e o orçamento de um quadro a 3,58 MHz cabe em 1 a 4 ms. O contador de operações, que o clock usa, custa de 4% a 10%.

## vVPU (vetores N-dimensionais)

A vVPU é um conjunto de operações em C que trabalha em **lotes**: o cart entrega milhares de vetores numa chamada só. É o lote que dá o ganho, e não o objeto de vetor em si.

Medido no protótipo, movendo 10 mil pontos 2D em Lua dentro do TIC-80:

| Como o cart faz | Tempo |
| --- | --- |
| Números soltos em tabelas | 0,40 ms |
| Um objeto por ponto, `p = p + v * dt` | 2,5 ms |
| Um lote na vVPU, `P:madd(V, dt)` | 0,003 ms |

Um objeto por ponto sai 6 vezes mais caro que número solto, porque cada conta cria lixo de memória. Para poucos vetores (jogador, câmera, inimigos) isso não pesa e o código fica bem mais limpo.

### Um tipo só

Todo objeto é um lote: `count` vetores de `dim` componentes, em `float` de 32 bits. Vetor comum é um lote de 1. Matriz é um lote cujas linhas são os vetores, então girar um modelo 3D inteiro é `modelo * rotacao`, sem tipo novo.

A primeira leva de operações:

- **Conta:** soma, subtração, multiplicação, divisão, mínimo, máximo, piso.
- **No lugar, sem criar objeto:** `madd`, `lerp`, `wrap` (dá a volta na tela), `clamp`.
- **Geometria:** produto escalar, produto vetorial, comprimento, distância, normalizar, vezes matriz.

O produto vetorial em N dimensões do seu [VMSL](https://github.com/pessoa736/VectorAndMatrixSystemLua) entra depois, com eliminação no lugar de cofatores, que crescem em fatorial.

### Cada linguagem do seu jeito

| Linguagem | Criar | Operar |
| --- | --- | --- |
| Lua | `vec(1, 2, 3)`, userdata com metatable | `a + b * 2`, `a:dot(b)`, `a.x`, `a[1]` |
| JS | `new Vec(1, 2, 3)`, por cima de `Float32Array` | `a.add(b).mul(2)`, porque JS não redefine operador |
| TypeScript | igual ao JS, com `Vec<3>` no `tic80.d.ts` | o tipo acusa dimensão errada no editor |
| Rhai | `vec([1.0, 2.0])`, tipo nativo registrado | `a + b * 2.0`, `a.x` |
| Rust | `V([1.0, 2.0])`, struct `V<const N: usize>` | `a + b * 2.0`, compilado no WASM; lotes vão para a vVPU |

### Funções que recebem vetor

Um vetor no lugar de um par `x, y` ocupa as duas posições. Essa regra única cobre as funções de desenho e de mapa, sem reescrever nenhuma:

```
line(a, b, 12)            -- line(a.x, a.y, b.x, b.y, 12)
tri(a, b, c, 3)
rect(pos, tamanho, 11)
pix(particulas, 12)       -- lote: desenha todas
```

Vetor com mais de duas dimensões entra só com as duas primeiras. Já rodou em Lua e em Rhai. Desenhar 10 mil pixels em lote leva 0,03 ms em C, contra 0,4 ms chamando `pix` um a um. Em sprite o ganho é pequeno, porque quem pesa é o desenho.

### Memória própria

A vVPU ganha 64 KB só dela, logo depois dos 96 KB de RAM do TIC-80, de `0x18000` a `0x27FFF`. Era a sua ideia, e é a melhor das duas:

|  | Registradores na área livre | RAM própria de 64 KB |
| --- | --- | --- |
| Espaço para lotes | 10.588 bytes, uns 1.300 vetores 2D | 65.536 bytes, uns 8.000 vetores 2D |
| Conflito com o oficial | A área livre pode ganhar uso numa versão futura | Nenhum: fica fora dos 96 KB |
| Acesso | `peek` e `poke` | `peek`, `poke`, `memcpy` e a API |

Os primeiros 64 bytes dessa área são registradores, e o resto guarda os lotes. Com eles, as linguagens que ainda não têm a API usam a vVPU com `peek` e `poke`. Um vetor solto, como a posição do jogador, continua na memória da linguagem. Quando os 64 KB enchem, criar um lote dá erro, como nos consoles da época.

É o desenho do Super FX, o chip do Star Fox: ele vinha no cartucho com [32 ou 64 KB de RAM própria](https://en.wikipedia.org/wiki/Super_FX), desenhava nela e depois copiava para o vídeo. A vVPU também herda o clock dele, 10,7 MHz, explicado em [Hardware de console antigo](#hardware-de-console-antigo).

## Vários scripts num cart

Um cart passa a ter até 16 arquivos, em linguagens diferentes, e `require "nome"` é a única coisa nova que você usa. No protótipo já rodou um cart com Lua 5.3, Lua 5.5, TypeScript e Rust ao mesmo tempo, com o Lua chamando funções dos outros três.

![Cada linguagem roda na sua VM e todas usam a mesma RAM](img/varios-scripts.png)

*Vários scripts num cart: 4 arquivos, 3 VMs, 1 RAM.*

### Formato

O código continua num texto só, dividido por uma linha de comentário:

```
-- script: lua
local inimigo = require "inimigo"   -- mesma linguagem: módulo normal
local fisica  = require "fisica"    -- outra linguagem: chama pela ponte

function TIC()
  fisica.passo(1 / 60)
  inimigo.desenha()
end
-- @@@ file: inimigo.lua
...
-- @@@ file: fisica.rs
...
```

Manter um texto só evita mexer no formato `.tic`, no `.png` e no projeto em texto. E `@@@` já é o marcador de bookmark do TIC-80 oficial, então dá para pular de arquivo em arquivo antes mesmo de existirem abas.

### Regras

- **Quem manda é o arquivo principal.** Só ele tem `TIC`, `SCN`, `BDR` e `MENU`. Os outros expõem funções.
- **Uma VM por arquivo de outra linguagem**, aberta no primeiro `require`. Arquivo na mesma linguagem de quem chama é módulo comum, na mesma VM. Cart de um arquivo só roda como hoje.
- **Passam pela ponte:** número, booleano, texto e vetor da vVPU. Tabela e objeto não passam.
- **A linha do erro é a do cart**, seja qual for o arquivo.
- **Tudo cabe no cartão.** Os arquivos dividem o pedaço de código do cart (64 KB, 512 KB no PRO). A tela do cartão mostra quantos blocos de 1 KB cada um ocupa e recusa o que não couber.
- **Arquivo de dados não roda.** `.txt`, `.json` e `.csv` ficam no cart para serem lidos; o `require` de um deles dá erro.
- **Todos os `.rs` do cart viram um WASM só**, porque o cart tem um chunk binário.

Chamar Rust a partir do Lua custa 69 ns, e JS, 87 ns. Uma função do TIC-80 como `pix` custa 42 ns.

### Como exportar

O player oficial não conhece nada disso. O export “achata” o cart sempre que dá, e aí ele roda em qualquer TIC-80, inclusive no site:

| O cart usa | O export gera | Roda no oficial? |
| --- | --- | --- |
| Vários arquivos Lua | Um Lua só, com `package.preload` | Sim |
| Só TypeScript | Um cart `js` | Sim |
| Só Rust | Um cart `wasm` | Sim |
| Duas linguagens ou mais, Rhai ou Lua 5.5 | Player do seu fork | Não |

No Linux, o `export linux` do oficial atual já usa o próprio executável como player, então o último caso funciona nele. Para Windows e web, o seu fork precisa publicar os próprios players no GitHub Releases.

## Projeto num repo git

O TIC-80 salva no disco ou na estante (`shelf`) da sua conta no tic80.com. O fork ganha um terceiro lugar: um repo git seu, no GitHub, no GitLab, no Codeberg ou num servidor próprio, com uma tela de git dentro do editor, no PC e no celular.

Quem faz o trabalho é a [libgit2](https://github.com/libgit2/libgit2), uma biblioteca em C que compila para Windows, macOS, Linux, Android e iOS. A licença dela, GPLv2 com exceção de linkagem, permite usá-la num programa MIT como o TIC-80. Só uma mudança dentro da própria libgit2 teria de ter o código publicado.

### Dentro do .tic, ou numa pasta se você quiser

Por padrão, nada sai do `.tic`. Os scripts já são arquivos virtuais dentro dele (as linhas `-- @@@ file:`), e o git trata o cart como uma árvore de arquivos montada na memória: cada script e cada parte, como tiles, mapa e sons, vira um arquivo de texto no commit. A libgit2 consegue montar commit sem pasta no disco, e o repo local fica escondido na pasta do app. No celular, isso evita lidar com pastas.

A pasta de verdade é opcional: o comando `project <nome>` abre o cart como pasta, para quem quer editar os arquivos em outro programa. O formato dos arquivos é o mesmo nos dois casos.

### Vincular um cart

Uma linha no cabeçalho liga o cart ao repo. Ela vai junto no `.tic`, e para o TIC-80 oficial é só um comentário:

```lua
-- title: Meu jogo
-- script: lua
-- repo: https://github.com/pessoa736/meu-jogo
```

### A tela de git

A tela de git é um editor novo, ao lado dos de código, sprites, mapa, sons e música. As três telas abaixo foram desenhadas pelo próprio TIC-80, com a fonte e as cores dele. São uma maquete: nada disso funciona ainda.

![Maquete da tela de git: as abas CHANGES, CONFLICTS e o login com código](img/git-telas.png)

- **CHANGES:** o que mudou desde o último commit, separado por parte do cart. Um tile alterado aparece como o próprio desenho. Embaixo ficam a mensagem e os botões PULL, COMMIT e PUSH.
- **HISTORY:** os commits, com autor e data, e um jeito de abrir uma versão antiga.
- **CONFLICTS:** o que o PULL não conseguiu juntar sozinho. Um tile em conflito aparece lado a lado, o seu e o do outro, e você escolhe um com KEEP.
- **Login:** no GitHub e no GitLab, a tela mostra um código para digitar em outro aparelho, como o `login` do tic80.com já faz. Em outro servidor, você cola um token.

Os comandos `git push`, `git pull` e `git clone` continuam no console, como atalho.

Para o login com código, o fork precisa de um app OAuth registrado no GitHub, com o *device flow* ligado. Esse fluxo não usa o segredo do app, então nada sensível vai no binário ([documentação do GitHub](https://docs.github.com/en/apps/oauth-apps/building-oauth-apps/authorizing-oauth-apps)). O GitLab tem o mesmo fluxo desde a versão 17.1 ([documentação do GitLab](https://docs.gitlab.com/api/oauth2/)).

### A pasta do projeto

O cart vira uma pasta de texto, que também abre no VS Code. É a que o seu comando `project` criava, com `assets/` a mais:

```text
meu-jogo/
  main.lua       cabeçalho e código principal
  inimigo.lua    um arquivo por script
  assets/
    tiles.txt    um tile por linha
    map.txt      uma fileira do mapa por linha
```

Testei o formato com o `quest`, uma demo do TIC-80, em dois clones do mesmo repo:

- **Nada se perde.** O cart virou pasta, subiu para o repo e voltou idêntico.
- **O git junta sozinho.** Um clone mudou um sprite, o outro mudou código e mapa, e o `git pull` trouxe tudo. Com o `.tic` direto no repo, o mesmo caso dá conflito, e você só pode ficar com um dos lados.
- **Tiles vizinhos também juntam**, se houver uma linha em branco entre eles no arquivo. Sem ela, deu conflito.

A tela e a libgit2 ainda não foram testadas, só o formato da pasta.

### Cuidados

- **Arquivo em conflito não abre.** O TIC-80 atual abre um projeto com marcas de conflito sem avisar e perde os tiles dali para baixo: no teste, sobraram 7 de 181. O fork manda para a aba CONFLICTS.
- **Projeto baixado não roda nada sozinho.** Um cart Rust clonado não compila sem você pedir. Nenhum cart chega à máquina de verdade: não há `os` nem `io` do sistema, e o `require` não lê arquivos do disco.
- **Sem login, o PUSH avisa e para.** Nada fica esperando senha.
- **O token fica no aparelho**, na mesma pasta em que o TIC-80 guarda o login do tic80.com.
- **Na web, não.** A libgit2 não tem versão para navegador, e o GitHub não libera o git para páginas da web: seria preciso um servidor no meio.

**Já dá para usar git hoje**, sem a patch: compile com [`-DBUILD_PRO=On`](https://github.com/nesbox/TIC-80#pro-features), salve com `save jogo.lua` e faça o commit no terminal. Fica tudo num arquivo só, sem a linha em branco entre os tiles.

## Lua 5.5

O Lua 5.5.1 entra ao lado do 5.3, escolhido por uma linha no cabeçalho do cart:

```lua
-- script: lua
-- lua: 5.5
```

Sem a linha `lua:`, o cart roda no 5.3, como no oficial. Trocar o 5.3 já foi tentado no oficial e recusado em 9 de dezembro: [219 carts do catálogo quebraram](https://github.com/nesbox/TIC-80/pull/3200), e o `math.random` com semente passa a dar outros números. Ao fechar a [#1126](https://github.com/nesbox/TIC-80/issues/1126), o autor deixou aberta a opção de um runtime separado e opcional. Na mesma issue, em 2024, um membro do projeto sugeriu justamente uma linha `-- lua: 5.4`.

Os dois rodaram no mesmo binário e no mesmo cart, um chamando o outro. O truque é compilar o Lua 5.5 e o binding num arquivo só (`onelua.c`), com todos os símbolos `static`, para não bater com os do 5.3.

- **Custo:** 350 KB a mais no binário.
- **Ganho:** cerca de 20% mais rápido desenhando a tela pixel a pixel (1,0 ms contra 1,3 ms por quadro).
- **No seu fork:** cart novo já nasce com `-- lua: 5.5`. Seus carts do fork antigo, que eram 5.4, precisam ganhar essa linha.

O `os` e o `io` do código antigo não voltam, porque davam acesso à máquina. No lugar, o fork tem um `io` que só lê os arquivos do próprio cart e um `os` que só dá o relógio. O Forth saiu das builds oficiais porque [dava ao cart acesso à memória do computador](https://github.com/nesbox/TIC-80/pull/3133); pelo mesmo motivo, o `require` do fork não roda mais `.lua` do disco. Essa correção fica só no fork.

## Sugestões, tipos e checagem no editor

O TypeScript do fork hoje não confere tipos: o Sucrase só apaga o que é tipo. O editor ganha três coisas, para todas as linguagens, sempre com o desempenho em primeiro lugar. As duas primeiras já estão no `fork` (veja o [CHANGELOG](CHANGELOG.md)); falta a checagem.

**Caixa de sugestões.** Enquanto se digita, uma caixa pequena, de poucas linhas e logo abaixo do cursor, sugere funções da API com os parâmetros, variáveis e funções do cart, o que vem dos arquivos do `require` e as palavras-chave. A lista sai de um índice do cart, refeito no máximo a cada 10 ticks e só quando o texto muda (uns 2 ms num cart de 64 KB). Abre com duas letras ou um ponto, ou com Ctrl+Space; Tab ou Enter aceitam, Esc fecha. Fica pronta; mover a reconstrução para uma thread é o que resta.

**Cor de tipo.** Pronta. Nomes de tipo ganham uma cor nova no tema do editor: a cor 11 da paleta, o ciano claro. Dá para escrever o tipo na variável, no TypeScript, ou em comentário: `---@type number` no Lua, como o LuaLS lê, e `/** @type {number} */` no JS.

**Checagem.** O TypeScript é conferido por inteiro, com o compilador do TypeScript numa thread própria, depois de uma pausa na digitação, e os erros aparecem na margem. O nível de cada alerta vem de uma linha de metadata, como num eslint: `-- check: unused=warn, implicit-any=off`. Quando houver um language server instalado no PC, o editor conversa com ele, começando pelo LuaLS no Lua, e passa os arquivos do cart como documentos em memória. No celular, a checagem completa fica desligada por padrão.

## Hardware de console antigo

O fork ganha clock, com os números da época do Super Nintendo. O TIC-80 hoje não tem nada parecido.

### O TIC-80 hoje

Ele não tem vCPU nem vGPU. O código do cart roda direto no processador do aparelho, sem limite de velocidade, e o desenho é feito por funções em C que escrevem na VRAM, os primeiros 16 KB da RAM. Os limites que existem são de tela, cores, memória, som e 60 quadros por segundo.

O oficial não quer limite de CPU. Em 6 de dezembro o nesbox fechou a [#2059](https://github.com/nesbox/TIC-80/issues/2059) e a [#1788](https://github.com/nesbox/TIC-80/issues/1788), e dois dias depois explicou que não quer restringir ainda mais os autores. O clock fica só no fork, no branch `feat/clock`.

### Os números da época

| Chip | Onde | Clock | Ciclos por quadro, a 60 Hz |
| --- | --- | --- | --- |
| Ricoh 5A22 | CPU do Super Nintendo | 3,58 MHz | 59.667 |
| Motorola 68000 | CPU do Mega Drive | 7,6 MHz | 126.667 |
| Super FX e SA-1 | Chips no cartucho do Super Nintendo | 10,7 MHz | 178.333 |
| Super FX revisado | Chip no cartucho do Super Nintendo | 21 MHz | 350.000 |

Fontes: Wikipedia, páginas do [Super Nintendo](https://en.wikipedia.org/wiki/Super_Nintendo_Entertainment_System), do [Mega Drive](https://en.wikipedia.org/wiki/Sega_Genesis) e do [Super FX](https://en.wikipedia.org/wiki/Super_FX).

### A proposta

- **vCPU de 3,58 MHz, como o Super Nintendo.** Cada instrução da VM conta um ciclo, então um quadro tem 59.667 instruções. Num teste de 2023 publicado na [#2059](https://github.com/nesbox/TIC-80/issues/2059), com os 10 carts mais bem avaliados do site, 8 ficaram abaixo de 3 milhões de instruções por segundo na média. Só o fps80 (59 milhões) e o demake do Super Meat Boy (8 milhões) passaram.
- **vVPU de 10,7 MHz, como o Super FX.** Cada conta num componente custa um ciclo: mover 10 mil pontos 2D gasta 40 mil dos 178.333 ciclos do quadro.
- **Passou do limite, o jogo fica lento.** O quadro seguinte é pulado, como a lentidão do Super Nintendo com muitos inimigos na tela. Nada trava nem dá erro.
- **Só vale com a linha `-- clock: 3.58`.** Cart novo do fork já nasce com ela. Sem a linha, o cart roda solto como no oficial, então o fps80 e os outros carts do site continuam iguais.

No PC de teste, o Lua 5.3 executa uns 300 milhões de instruções por segundo, então o clock de 3,58 MHz usa pouco mais de 1% dele. Sobra folga para aparelhos fracos. Contar pixels desenhados por quadro, como faria uma vGPU, foi ideia do joshgoebel na [#1788](https://github.com/nesbox/TIC-80/issues/1788) e fica para depois.

### Como cada linguagem conta

- **Lua 5.3 e 5.5**, e o que roda em cima dele (Fennel, MoonScript e YueScript): o contador de instruções que o próprio Lua oferece.
- **Rhai:** o contador de operações dele. Nos testes, uma operação do Rhai equivale a 0,4 a 1,3 instrução do Lua, e esse peso entra na conta.
- **JS e TypeScript:** o QuickJS chama uma função de tempos em tempos, então a conta é aproximada.
- **Rust:** o fork compila o Rust, então pode pôr o contador no WASM logo depois de compilar. Um WASM importado pronto roda sem clock.
- **As outras linguagens** começam sem clock. Nelas, a linha `clock:` é ignorada, com um aviso no console.

## C: interpretado ou compilado

Pedido em 21 de dezembro. Havia dois caminhos:

- **Interpretado dentro do TIC-80**, com a [PicoC](https://github.com/jpoirier/picoc) (licença BSD de 3 cláusulas, cerca de 3.500 linhas de C). Roda em todo lugar, celular e web inclusive, sem instalar nada. Dela sai o que chega à máquina (arquivos do `stdio`, `system`). É um C quase completo e uns 35 vezes mais lento que o Lua; a PicoC não recebe commit desde 2022.
- **Compilado pelo `clang` do PC para WASM**, como o Rust, e usando a mesma máquina: hash da fonte, compilador chamado sem shell, saída no console, chunk binário. É C de verdade e rápido, e o cart exportado roda em qualquer TIC-80. Só compila no PC com `clang` e `wasm-ld`; no celular, o cart roda o WASM que veio junto.

Medido em 21 de dezembro, neste PC, com os mesmos dois testes em cada linguagem (o melhor de três):

| | `fib(30)` recursivo | Tela inteira escrita 300 vezes | Contra o Lua 5.3 |
| --- | --- | --- | --- |
| C compilado, rodando no wasm3 do TIC-80 | 0,027 s | 0,053 s | 2 a 4 vezes mais rápido |
| Lua 5.5 | 0,045 s | 0,173 s | 1,2 a 1,3 vez mais rápido |
| Lua 5.3 | 0,060 s | 0,215 s | – |
| JS (QuickJS) | 0,067 s | 0,362 s | 1,1 a 1,7 vez mais lento |
| C na PicoC | 1,972 s | 8,039 s | 33 a 37 vezes mais lento |

Na PicoC, passar uma vez por todos os pixels da tela leva 27 ms, mais que um quadro inteiro (16,7 ms). Ela também travou num `fib` escrito com `?:`. Foi escolhido o caminho compilado, e já está pronto (ver o [CHANGELOG](CHANGELOG.md)).

## Ordem de trabalho

A ordem começa pelo que é pequeno e já está provado, e deixa o Rhai por último porque nada depende dele.

1. **Arrumar o fork.** Feito em 20 de dezembro: um clone limpo compila e passa nos 48 testes do oficial, e o repositório foi renomeado para `TIC-80`.
2. **`fix/lang-chunk`.** O branch já está no fork e passou nos testes. Falta abrir o PR, que serve para conhecer o processo com uma mudança de uma linha.
3. **Lua 5.5.** Pronto quando um cart com `-- lua: 5.5` roda no 5.5 e um sem a linha continua no 5.3.
4. **TypeScript.** Pronto quando o cart roda e o VS Code completa a API com o `tic80.d.ts`.
5. **Vários scripts, só o motor.** `require` funcionando, sem abas. O código inteiro continua numa tela só, navegando por bookmark.
6. **Git.** Primeiro salvar e abrir a pasta, depois a libgit2, depois a tela. Pronto quando um PC e um celular mudam partes diferentes do mesmo jogo e o PULL junta tudo.
7. **Rust.** Compilar e rodar já está provado; falta ligar o Ctrl+R. Pronto quando o erro do `rustc` aparece no console.
8. **vVPU.** Primeiro o núcleo em C com a RAM própria, depois Lua, JS, TypeScript e Rust.
9. **Clock.** O contador do Lua e a lentidão. Os contadores das outras linguagens entram no `fork` quando elas chegarem. Pronto quando um cart com `-- clock: 3.58` fica lento no mesmo ponto em Lua e em TypeScript.
10. **Vários scripts, a interface.** O cart como cartão de memória: uma tela própria com blocos de 1 KB (64, ou 512 no PRO) para criar, renomear, copiar, apagar e abrir arquivos, de código ou de dados (`.txt`, `.json`, `.csv`). O editor de código mostra um arquivo por vez, e a opção ALL FILES volta ao código inteiro.
11. **`io` e `os` só do fantasy computer.** Ler os arquivos do próprio cart e o relógio, nada da máquina. Pronto no `fork` para Lua 5.3 e 5.5.
12. **Rhai.** Com o contador do clock.
13. **Help.** Cada branch já atualiza o `help` da sua parte: `spec`, `ram`, `api`, `commands`, `keys` e `license`. No fim, uma revisão no `main` confere o `help` inteiro com tudo junto.

A mesma ordem, só com as tarefas que faltam, está no [ROADMAP.md](ROADMAP.md); o que já foi feito está no [CHANGELOG.md](CHANGELOG.md).

## Contribuir com o oficial

Contribuir é simples: issue para bug ou ideia, PR para código, e a palavra final é do nesbox. Pelo que ele aceitou e recusou neste mês, passa o PR pequeno, com teste, que não muda os carts que já existem.

### Regras escritas

| Documento | O que diz |
| --- | --- |
| [Código de conduta](https://github.com/nesbox/TIC-80/blob/main/CODE_OF_CONDUCT.md) | Contributor Covenant 1.4: respeito, sem assédio, ataque pessoal ou dado pessoal de outra pessoa. Os mantenedores podem recusar contribuições e banir quem não seguir |
| [Diretrizes da comunidade](https://github.com/nesbox/TIC-80/blob/main/CommunityGuidelines.md) | Para jogos: nada só para adultos, violência e palavrão no máximo leves, nenhum dado pessoal |
| [Segurança](https://github.com/nesbox/TIC-80/blob/main/SECURITY.md) | Falha comum vai numa issue; falha grave, por e-mail |
| [Licença MIT](https://github.com/nesbox/TIC-80/blob/main/LICENSE) | Pode copiar, mudar, distribuir e vender, mantendo o aviso de copyright e a licença |
| [README](https://github.com/nesbox/TIC-80#pro-version) | Quem não pode pagar a versão PRO pode compilá-la com `-DBUILD_PRO=On` |
| [Assinatura de código](https://github.com/nesbox/TIC-80/blob/main/CODE_SIGNING_POLICY.md) | Só o `.exe` gerado no CI do oficial é assinado; os do seu fork não serão |

### Como os PRs entram

- **Funcionalidade grande começa por issue.** O próprio nesbox abre issue para acompanhar trabalho, como a [#3275](https://github.com/nesbox/TIC-80/issues/3275), e fecha pedidos com uma linha de motivo.
- **Um assunto por PR, com teste.** Os commits do oficial seguem o formato `área: o que muda (#issue)`, com áreas como `core:`, `studio:` e `wasm:`.
- **Mudança em runtime passa pelo catálogo do site.** O PR do Lua 5.4 caiu porque 219 de 4164 carts quebraram.
- **Commits feitos com IA já entraram.** Vários de dezembro trazem `Co-authored-by: Claude Opus 5.5`, e o próprio nesbox usa o Claude Code. O PR precisa estar certo e testado do mesmo jeito.

### O que já foi recusado

Não vale mandar PR disto: arquivos ou abas no cart ([#569](https://github.com/nesbox/TIC-80/issues/569) e [#2639](https://github.com/nesbox/TIC-80/issues/2639)), troca do Lua 5.3 ([#3200](https://github.com/nesbox/TIC-80/pull/3200)), limite de CPU ou RAM ([#2059](https://github.com/nesbox/TIC-80/issues/2059)) e compilador dentro do TIC-80 ([#1849](https://github.com/nesbox/TIC-80/issues/1849)).

### Pronto para PR

O CI do oficial confere isto em todo PR:

- [ ] `clang-format` 20.1.6 nos arquivos alterados
- [ ] `clang-tidy` 20.1.0
- [ ] Compila sem nenhum aviso (`-Wall -Wextra -Werror`)
- [ ] `ctest` passa com `-DBUILD_TESTS=ON`

Linguagem nova ainda precisa disto. A base é o [PR do Gravity](https://github.com/nesbox/TIC-80/pull/3083), mais o teste de conformidade, que veio depois:

- [ ] `src/api/<lang>.c`, `cmake/<lang>.cmake` e o registro em `src/script.c`
- [ ] Cart de demonstração e bunnymark em `demos/`
- [ ] Teste em `tests/conformance/probes/`
- [ ] Nome nas listas de `build.yml`, `assets.sh`, `package.sh` e `check-export-stubs.sh`

## Decisões

Decididas em 20 de dezembro:

- **O Rhai fica.**
- **A vVPU tem RAM própria**, de 64 KB.
- **A versão do Lua vem da linha `-- lua: 5.5`.** Sem ela, o cart fica no 5.3.
- **O git funciona no PC e no celular**, com tela própria no editor.
- **O LuaRocks sai do plano.**
- **O repositório se chama `TIC-80`.** O nome igual ao do oficial deve consertar o CI de 3DS e Switch, que procura uma pasta com esse nome.

- **Os clocks são 3,58 MHz para a CPU e 10,7 MHz para a vVPU** (21/12), os números do Super Nintendo e do Super FX.
- **O fork terá um app OAuth no GitHub** (21/12), para o login com código. Quem registra é você, na sua conta, com o *device flow* ligado. Até lá, o login é por token.
- **A correção do `require` fica só no fork** (21/12).

- **C entra compilado pelo `clang` do PC para WASM** (21/12), pelo mesmo caminho do Rust. Medido, é 2 a 4 vezes mais rápido que o Lua; a PicoC, interpretada, ficou uns 35 vezes mais lenta. Os números estão na seção [C: interpretado ou compilado](#c-interpretado-ou-compilado).
