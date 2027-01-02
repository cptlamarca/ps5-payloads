# Lmkg TV para PS5

Aplicativo de IPTV (Xtream e M3U) para PS5 com jailbreak, com ícone próprio na tela inicial. Em português, inglês e russo.

**[⬇ Baixar o instalador (v1.2.1)](https://github.com/cptlamarca/ps5-payloads/raw/main/lmkg-tv/instalar-lmkg-tv.elf)**

> **O aplicativo não traz nenhum canal, filme ou lista.** Ele só toca as listas que você cadastrar.

![Séries](imagens/series.png)

## O que faz

- Canais ao vivo, filmes e séries separados por categoria, com guia de TV e busca
- Links reservas: se o servidor principal cair, usa o próximo sozinho
- Cadastro da lista pelo celular, lendo um QR code. O celular também serve de controle
- Continua de onde você parou, pula a abertura e o final das séries
- Legendas e faixas de áudio do próprio arquivo, favoritos, perfis e senha para conteúdo adulto
- Segue o idioma do PS5, com opção de trocar em Ajustes

## Instalação

Precisa de um PS5 com jailbreak e do **ShadowMountPlus**, que põe o ícone na tela inicial.

1. Com o ShadowMountPlus rodando, carregue o `instalar-lmkg-tv.elf` (pelo Payload Manager ou pela porta 9021).
2. Abra o **Lmkg TV** na tela inicial e cadastre a sua lista pelo QR code.

Para atualizar, feche o aplicativo e carregue o instalador novo. As suas listas são mantidas.

**Quem tem a 1.2.0 ou anterior:** o ID do aplicativo mudou de `PPSA97801` para `PPSA74210` na 1.2.1, então aparece um segundo ícone. Depois de conferir que o novo abre, apague a pasta `/data/homebrew/PPSA97801` e o ícone antigo.

Funciona no firmware 13.60 (confirmado no console na versão 1.2.0; a 1.2.1 só muda o ID). Outros firmwares não foram testados.

| Arquivo | SHA-256 |
|---|---|
| `instalar-lmkg-tv.elf` | `e771af45ee321589a782792c9349f0d2c5e561640db2a56987c35432eaee0689` |

## Feito com IA, livre e gratuito

Este aplicativo foi desenvolvido com o uso de inteligência artificial. **Não pague por aplicativos feitos por IA.** O que nasce do trabalho coletivo deve pertencer à coletividade: use, copie, compartilhe e melhore.

![Ajuda](imagens/ajuda.png)

## Compilar

- No PC: `./testar.sh` (precisa de SDL2, SDL2_ttf, SDL2_image, curl e FFmpeg). O `teste/servidor.py` é um servidor Xtream de mentira.
- Para o PS5: `./compilar-nativo.sh`, com o ps5-payload-dev do pacbrew-repo v0.41.1, o clang-18 e a ferramenta do ps5-native-app-boilerplate. Os detalhes estão no começo do arquivo.
- Textos em `src/idiomas.c`. `python3 tools/textos.py confere` diz se falta alguma tradução.

Os dados ficam em `/data/lmkg-tv`. O `registro.txt` não guarda usuário nem senha.

## Licença

GPL-3.0-or-later. Os projetos usados e as suas licenças estão em [LICENCAS.txt](LICENCAS.txt).
