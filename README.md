# Documentos do fork TIC-80

> **Mudou de lugar em 25 de dezembro de 2026.** A versão em dia destes documentos está no branch [`doc` do Ticotico](https://github.com/pessoa736/ticotico/tree/doc), que é o antigo branch `fork` com nome e repositório próprios. Este repositório fica só para sugerir correções ao TIC-80 oficial.

Este branch guarda só os documentos do fork [pessoa736/TIC-80](https://github.com/pessoa736/TIC-80). O código fica nos outros branches.

- [ROADMAP.md](ROADMAP.md): o que falta fazer, com as tarefas para ir marcando.
- [CHANGELOG.md](CHANGELOG.md): o que já está pronto.
- [plan.md](plan.md): o plano inteiro, com as medidas e os motivos de cada escolha.
- `img/`: as figuras do plano.
- `regras/`: a regra do GitHub para este branch.

## Regras deste branch

1. **Só documentos sobre este fork.** Nada de código do TIC-80.
2. **Nenhum PR sai daqui.** O branch não tem nenhum commit em comum com o `main`, com os branches de feature nem com o oficial. Sem histórico em comum, o GitHub não tem o que comparar e não abre o PR.
3. **Nenhum PR entra aqui.** Pelo mesmo motivo, um branch de código não consegue pedir merge neste. Para quem partir deste branch, vale a regra do GitHub abaixo: só o dono do repositório atualiza o `doc`.
4. **Mudança aqui é commit direto** de quem cuida do fork.

## Ligar a regra no GitHub

As regras 2 e 3 já valem pelo histórico. Esta trava o resto, e se liga uma vez só:

1. Baixe o arquivo [regras/doc.json](regras/doc.json).
2. No repositório, abra **Settings → Rules → Rulesets**, clique em **New ruleset** e escolha **Import a ruleset**.
3. Escolha o arquivo baixado.
4. Em **Bypass list**, confira se aparece **Repository admin**. Se não aparecer, adicione. Sem isso, nem você consegue atualizar o branch.
5. Clique em **Create**.

A regra impede apagar o branch, reescrever o histórico dele e atualizá-lo por quem não é administrador, inclusive por merge de PR.

Opcional: em **Settings → General → Features → Pull requests**, a opção **Collaborators only** faz só colaboradores abrirem PR. Ela vale para o repositório inteiro, não só para este branch.

Um workflow que fecha PR sozinho não funciona aqui. Desde dezembro de 2025, o evento `pull_request_target` só lê workflows do branch padrão, e desde 2 de dezembro de 2026 ele vem bloqueado em repositórios públicos ([changelog do GitHub](https://github.blog/changelog/2026-11-02-pull_request_target-blocked-by-default-december-2)).
