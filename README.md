# Thiago LITERALLY Rave Escape — port para PS2

Este pacote contém o jogo inteiro (todas as 7 salas, animações, HUD, inimigos, chefes, lojas) para rodar no PS2 **sem áudio**, com controle de PS2 no lugar de teclado e mouse.

Você **não precisa de ISO**. O resultado da compilação é um único arquivo, `RaveEscape.elf`, que já leva todos os gráficos e dados dentro dele (uns 7 MB).

## Como o port funciona
O jogo original (GameMaker) não pode ser convertido para PS2. Em vez de reescrever os 125 objetos à mão, o port tem:
1. **Um interpretador de GML em C** (`src/gml_*.c`, `src/engine.c`, `src/builtins.c`) que roda o código original do seu jogo, evento por evento.
2. **Os dados convertidos** (`data/game.bin` com código, objetos e salas; `data/tex.bin` com os sprites em 8 bits). Foram gerados por `tools/convert.py` a partir do seu projeto.
3. **Uma camada fina do PS2** (`src/gfx_ps2.c` para vídeo com gsKit, `src/main_ps2.c` para o controle).

## Como gerar a ISO (pelo GitHub, sem instalar nada)
1. Crie um repositório novo no GitHub e envie **todo o conteúdo desta pasta** (inclusive a pasta oculta `.github`). Dica: no site, *Add file > Upload files*, arraste os arquivos e pastas e confirme.
2. Abra a aba **Actions**. O workflow "Compilar para PS2 (ELF + ISO)" roda sozinho (leva uns minutos). Se não iniciar, clique nele e em *Run workflow*.
3. Quando ficar verde, abra a execução e baixe **RaveEscape-PS2** em *Artifacts*. Dentro do zip vem `SLUS_999.01.Rave Escape.iso` e o `RaveEscape.elf`.

(Alternativa local com Docker: `docker run --rm -v "$PWD":/src -w /src ps2dev/ps2dev:latest make` gera só o ELF.)

## Como rodar com pendrive e OPL
- Pendrive em FAT32. Copie `SLUS_999.01.Rave Escape.iso` para a pasta **`DVD`** do pendrive (crie a pasta se não existir).
- No OPL, atualize a lista de jogos de USB e inicie "Rave Escape". Se a ISO não abrir, tente o `RaveEscape.elf` pelo uLaunchELF (ele não depende da ISO).

## Controles
| PS2 | No jogo (original) |
|---|---|
| Analógico esquerdo ou direcional | Andar (W A S D) |
| Analógico direito | Mirar: a mira fica ao redor do jogador, na direção do analógico |
| R1 ou R2 | Atirar (clique esquerdo) |
| L1 ou L2 | Soco (clique direito) |
| X | Espaço (pular cutscene) |
| Quadrado | Shift (segurar habilidade do item) |
| Select | R (reiniciar) |

## O que NÃO está igual (leia)
- **Sem áudio**, como combinado.
- **Não foi testado em PS2 nem em emulador.** A lógica do jogo (interpretador, colisão, salas, combate, geração de fases, desenho) foi testada no Linux com um renderizador por software, rodando todas as salas por milhares de frames. Já a camada de vídeo e controle do PS2 (`gfx_ps2.c`, `main_ps2.c`) só teve a sintaxe verificada, porque o compilador do PS2 não existia no ambiente em que eu trabalhei. Se der erro de compilação ou tela preta, me mande a mensagem.
- Filtro CRT (tecla P) e tela cheia (F) não existem. O shader foi ignorado.
- Mouse USB não é suportado, só o controle.
- Colisão usa caixas retangulares (e pixel a pixel só nos 5 sprites que o original marca como precisos). Rotação da máscara é ignorada.
- As manchas de sangue permanentes são limitadas a 400 para não pesar.
- O jogo roda 1 passo por vídeo-sinc (60 Hz, saída NTSC). Em cenas muito pesadas pode cair para 30 quadros.

## Testar no PC (opcional)
`cd src && make -f Makefile.linux` gera `sim`, que roda o jogo sem tela: `./sim -n 600 -d ../data -o shots -s script.txt` (veja `main_linux.c` para o formato do script de entrada e os screenshots em PPM).
