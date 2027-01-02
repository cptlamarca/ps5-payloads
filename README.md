# PS5 Payload Manager — mod PC / Jogos

Versão modificada do **PS5 Payload Manager** (pldmgr, by PLK) com um **menu de início configurável**, **autoload do ShadowMount dentro do nexHEN** e **autoatualização por este repositório**.

**[⬇ Baixar o Lmkg-Pldmgr.elf (v0.6.10)](https://github.com/cptlamarca/ps5-payloads/raw/main/Lmkg-Pldmgr.elf)**

Este repositório é também a **fonte de payloads** do manager, que já vem adicionada de fábrica.

> Firmware alvo: **PS5 13.60** (via PS5LiteJB). Base: pldmgr v0.6.6 do PLK.

---

![Menu de início](docs/01-menu-inicio.png)

## O que tem de novo nesta versão (v0.6.10)

- **Fonte e atualização prontas de fábrica** — este repositório já vem como fonte e a atualização automática já vem ligada. As fontes que você já tinha são mantidas.
- **Atualizações só deste repositório** — uma versão nova do manager original não substitui o menu PC/Jogos.
- **Correção do travamento em "Iniciando…"** — nas versões 0.6.7 e 0.6.8 o manager podia fechar sozinho ao escolher uma opção, por falta de memória de pilha na thread do menu.
- **nanoDNS** — se o DNS do sistema falhar, o manager consulta o nanoDNS do próprio console, quando ele está rodando.
- **Menu de início ao abrir o manager** — em vez de cair direto no painel, ele pergunta *"Como você quer iniciar?"* e já executa o que você escolher, fechando o navegador em seguida.
- **Opções totalmente configuráveis** — até 8 botões de início, cada um com rótulo, descrição, ícone e uma sequência própria de payloads (com atrasos opcionais). Edite tudo pela tela **Opções de início**, na barra lateral logo abaixo do Painel.
- **Autoload do ShadowMount no nexHEN (só na 1ª vez)** — ao escolher *Jogos*, o manager adiciona o ShadowMount na lista de autoload **do próprio nexHEN** (`payloads.ini`), uma única vez. Se você remover depois, ele **não** readiciona. Assim o nexHEN carrega o ShadowMount sozinho, sem rodar os dois separados.
- **Atualização automática** — o manager procura versão nova ao abrir e a cada 6 horas, baixa sozinho e aplica na próxima abertura. Para desligar: **Ajustes → Atualizar automaticamente**.
- **Instalação facilitada** — um instalador (`Lmkg-Pldmgr.elf`) que você sobe pela própria interface, sem o erro 500 de arquivos com nome "pldmgr".

![Tela de Opções de início](docs/03-editor.png)

Ao escolher uma opção, aparece rapidamente *"Iniciando…"* e o payload já sobe:

![Iniciando](docs/02-iniciando.png)

---

## Instalação

1. Abra o Payload Manager atual no PS5 (pelo PS5LiteJB).
2. Em **Gerenciar Payloads → enviar arquivo**, suba o **[`Lmkg-Pldmgr.elf`](https://github.com/cptlamarca/ps5-payloads/raw/main/Lmkg-Pldmgr.elf)**.
3. Execute o `Lmkg-Pldmgr.elf`. Ele grava a build nova e já a inicia.
4. Pronto — na próxima abertura aparece o menu **PC / Jogos**.

## Atualizações

- **A partir da 0.6.10:** automáticas, sem configurar nada.
- **Na 0.6.9 ou anterior:** instale a versão nova uma vez pelo `Lmkg-Pldmgr.elf`. Depois disso, é automático.

O manager confere o SHA-256 de cada atualização antes de aplicar.

| Arquivo | SHA-256 |
|---|---|
| `Lmkg-Pldmgr.elf` | `bae68258fc710aeacd5793952c6fe2edd7faf9365ccab6ee46882ec5618b48a3` |
| `pldmgr_v0.6.10.elf` | `ea5631ea667d7e3753ed9ae7b62b17ed5196fd549703e63455f2f6b2de3fff25` |

Se você removeu a fonte e quer adicionar de novo:

```
https://raw.githubusercontent.com/cptlamarca/ps5-payloads/main/payloads.json
```

---

## Payloads neste repositório

O `payloads.json` traz uma seleção pronta (nexHEN, ShadowMount via nexHEN, Usar PC/Linux, HearBridge, Prospero Manager, PS5 Download Manager, PS5 LiteJB, Discord NG, VI-Patch, Leonida Enhanced Edition, OpenLeonidaMenu, VI.QSSR) além da própria entrada de atualização do manager.

## Lmkg TV

Aplicativo de IPTV (Xtream e M3U) para PS5, em português, inglês e russo. Não traz nenhum canal: toca só as listas que você cadastrar. Download, instalação e código em **[lmkg-tv](lmkg-tv/README.md)**.

---

## Código-fonte e licença

O Payload Manager é **GPLv3**. As alterações desta build em relação à base do PLK (v0.6.6) estão em **[`pldmgr-pc-jogos.patch`](pldmgr-pc-jogos.patch)**. Projeto original: Payload Manager by PLK.

O `ps5-linux-loader-friendly-nvme.elf` é um build do [ps5-linux-loader](https://github.com/ps5-linux/ps5-linux-loader) (GPLv3, v2.6) que, além dos caminhos USB do projeto original, também procura o Linux no armazenamento interno (`/data`) e no M.2 (`/mnt/ext0`). É experimental.

Ícones próprios feitos para esta build; nenhuma marca de terceiros é reproduzida.
