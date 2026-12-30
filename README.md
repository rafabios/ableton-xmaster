# XMaster

Master automático para usar no Ableton (VST3) ou como aplicativo no Windows. Ele ouve o drop, monta o master para o estilo da faixa e mostra o que mudou.

![XMaster](site/assets/tela.png)

**[Página e downloads](https://rafabios.github.io/ableton-xmaster/)** · [Todas as versões](https://github.com/rafabios/ableton-xmaster/releases)

## Instalar

Há dois pacotes: o VST3 e o aplicativo, que abre direto, sem instalar. Windows 10 ou 11, 64 bits. macOS e Linux não têm pacote.

1. Baixe o ZIP do VST3 na [última versão](https://github.com/rafabios/ableton-xmaster/releases/latest) e extraia.
2. Feche o Ableton e copie `XMaster.vst3` para `C:\Program Files\Common Files\VST3`.
3. No Ableton, em Preferências, Plug-Ins, ligue a pasta de sistema VST3 e procure por Vemcompy Labs, XMaster.

O pacote não tem assinatura digital, então o Windows pode mostrar um aviso. As versões 0.x são de teste: guarde uma cópia do projeto antes de usar.

## Usar no Ableton

1. Coloque o XMaster como último efeito da pista Master e deixe o nível do mix sem limiter antes dele.
2. Toque o drop e aperte **MASTERIZAR**. Ele ouve 20 segundos com som (silêncio não conta) e monta o master.
3. Ajuste os sete controles. Ao mudar um deles, o volume é recalculado para continuar no alvo.
4. Compare com **Original**, **Master** e **Mesmo volume**. Esses botões não afetam o export.

O trecho ouvido não é salvo no projeto. Depois de reabrir o Ableton, o master volta igual, mas mudar um controle usa uma aproximação até você masterizar de novo. Não automatize os controles.

## Usar o aplicativo

Abra ou arraste WAV, AIFF, FLAC, OGG ou MP3, aperte **MASTERIZAR** e **Exportar WAV** (24 bits, mesmo sample rate). O drop é encontrado sozinho.

## Processamento

Nível de entrada, corte subsônico em 22 Hz, EQ de 8 bandas, graves em mono, largura, compressão glue, punch, soft clipper com oversampling 4x e limiter true peak com detecção 8x. O EQ corrige no máximo 5 dB por banda.

## Estilos

- **Psytrance:** full-on, progressive, dark / forest e hi-tech / psycore
- **Techno e house:** techno, melodic house / techno e house / tech house
- **EDM e bass:** EDM / big room, trance, drum and bass e dubstep / bass

Cada estilo define a curva que o EQ mira e o ponto de partida de volume, glue, punch e grave mono. Os controles que você já mexeu ficam como estão. **Usar referência** mede uma música que você escolher e mira o espectro dela.

As curvas são estatísticas do espectro de faixas lançadas, com precisão de 1 a 2 dB. "Psy full-on" vem de cinco drops medidos, e os estilos fora do psytrance, de gráficos públicos de 5 a 10 faixas cada. "Psy progressive" e "Dark / forest" são variações estimadas. Glue, punch e parte dos volumes também são estimativas: use como ponto de partida e decida ouvindo.

O volume do drop começa entre -7,5 e -6 LUFS, conforme o estilo. **Pista** e **Streaming** mudam o teto para -0,3 e -1 dBTP.

A janela tem três gráficos: **Ao vivo**, **Antes e depois** (espectro médio do drop no mesmo volume, alvo do estilo e EQ aplicado) e **Forma de onda**. O painel **O que foi feito** lista cada etapa com o valor medido. Passe o mouse sobre um controle para ver o que ele faz. A janela é redimensionável e o antes e depois fica salvo no projeto.

O painel avisa quando o clipper passa de 3 dB, quando o grave do mix perde mais de 1 dB em mono e quando o EQ chega ao limite.

Projetos salvos em versões anteriores abrem com o mesmo som.

## Compilar

No Windows, com Visual Studio Build Tools e CMake, feche o Ableton e rode `./Build.ps1`. O CMake baixa o JUCE 9.0.4, de um commit fixo e conferido por SHA-256. O script compila em Release e roda os testes.

- VST3: `build/XMaster_artefacts/Release/VST3/XMaster.vst3`
- Aplicativo: `build/XMasterApp_artefacts/Release/XMaster.exe`

Depois, `./packaging/Package.ps1` monta os ZIPs em `dist/`.

## Versões

O GitHub Actions compila, testa e empacota a cada mudança na `main`. Quando o número em `project(XMaster VERSION ...)`, no `CMakeLists.txt`, muda, ele publica essa versão nos downloads. A página fica em `site/`.

## Licença

[AGPL-3.0](LICENSE). Quem distribuir uma versão modificada precisa oferecer o código dela sob a mesma licença. O projeto usa o [JUCE](https://juce.com) na modalidade AGPLv3 e o VST3 SDK (MIT). As fontes Barlow e JetBrains Mono são OFL, com as licenças em `src/ui/fonts`.

Ableton é marca da Ableton AG e VST é marca da Steinberg Media Technologies GmbH. Este projeto não tem ligação com elas.
