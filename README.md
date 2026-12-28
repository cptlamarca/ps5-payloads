# PS5 Payload Manager — mod PC / Jogos

Versão modificada do **PS5 Payload Manager** (pldmgr, by PLK) com um **menu de início configurável**, **autoload do ShadowMount dentro do nexHEN** e **autoatualização por este repositório**.

Este repositório é também a **fonte de payloads** usada pelo manager — adicione a URL dele nas fontes e tudo aparece pronto, inclusive as atualizações da própria ferramenta.

> Firmware alvo: **PS5 13.60** (via PS5LiteJB). Base: pldmgr v0.6.6 do PLK.

---

![Menu de início](docs/01-menu-inicio.png)

## O que tem de novo nesta versão (v0.6.9)

- **Correção do travamento em "Iniciando…"** — nas versões 0.6.7 e 0.6.8 o manager podia fechar sozinho ao escolher uma opção, por falta de memória de pilha na thread do menu.
- **nanoDNS** — se o DNS do sistema falhar, o manager consulta o nanoDNS do próprio console, quando ele está rodando.
- **Menu de início ao abrir o manager** — em vez de cair direto no painel, ele pergunta *"Como você quer iniciar?"* e já executa o que você escolher, fechando o navegador em seguida.
- **Opções totalmente configuráveis** — até 8 botões de início, cada um com rótulo, descrição, ícone e uma sequência própria de payloads (com atrasos opcionais). Edite tudo pela tela **Opções de início**, na barra lateral logo abaixo do Painel.
- **Autoload do ShadowMount no nexHEN (só na 1ª vez)** — ao escolher *Jogos*, o manager adiciona o ShadowMount na lista de autoload **do próprio nexHEN** (`payloads.ini`), uma única vez. Se você remover depois, ele **não** readiciona. Assim o nexHEN carrega o ShadowMount sozinho, sem rodar os dois separados.
- **Autoatualização por este GitHub** — quando houver uma versão mais nova aqui, o manager baixa e troca sozinho.
- **Instalação facilitada** — um instalador (`instalar-pcjogos.elf`) que você sobe pela própria interface, sem o erro 500 de arquivos com nome "pldmgr".

![Tela de Opções de início](docs/03-editor.png)

Ao escolher uma opção, aparece rapidamente *"Iniciando…"* e o payload já sobe:

![Iniciando](docs/02-iniciando.png)

---

## Instalação

1. Abra o Payload Manager atual no PS5 (pelo PS5LiteJB).
2. Em **Gerenciar Payloads → enviar arquivo**, suba o **[`instalar-pcjogos.elf`](instalar-pcjogos.elf)**.
3. Execute o `instalar-pcjogos.elf`. Ele grava a build nova e já a inicia.
4. Pronto — na próxima abertura aparece o menu **PC / Jogos**.

## Autoatualização

A build confia neste repositório para atualizar a si mesma. Para ativar:

1. No manager, adicione esta fonte de payloads:
   ```
   https://raw.githubusercontent.com/cptlamarca/ps5-payloads/main/payloads.json
   ```
2. A partir daí, sempre que uma versão mais nova do manager for publicada aqui, ele baixa e troca sozinho na próxima abertura.

O download e a verificação usam **checksum SHA-256**:

| Arquivo | SHA-256 |
|---|---|
| `pldmgr_v0.6.9.elf` | `2021def50e2999ca89f7a978162689e503c79730220eac96bec71a490d094588` |

---

## Payloads neste repositório

O `payloads.json` traz uma seleção pronta (nexHEN, ShadowMount via nexHEN, Usar PC/Linux, HearBridge, Prospero Manager, PS5 Download Manager, PS5 LiteJB, Discord NG, VI-Patch) além da própria entrada de atualização do manager.

## Código-fonte e licença

O Payload Manager é **GPLv3**. As alterações desta build em relação à base do PLK (v0.6.6) estão em **[`pldmgr-pc-jogos.patch`](pldmgr-pc-jogos.patch)**. Projeto original: Payload Manager by PLK.

O `ps5-linux-loader-friendly-nvme.elf` é um build do [ps5-linux-loader](https://github.com/ps5-linux/ps5-linux-loader) (GPLv3, v2.6) que, além dos caminhos USB do projeto original, também procura o Linux no armazenamento interno (`/data`) e no M.2 (`/mnt/ext0`). O código-fonte está no projeto original; é experimental.

Ícones próprios feitos para esta build; nenhuma marca de terceiros é reproduzida.
