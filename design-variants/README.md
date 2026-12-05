# Variações de polimento — AstreaOS (shared/qml)

Branch `claude/serene-shannon-6bubhd`. Seleção por token de theme pack:
`"style": { "designVariant": "refined" | "glass" | "quiet" | "soft" | "dense" }`.
Sem o token (ou valor inválido) = visual atual. Verificado por diff de pixels
contra a main: diferença máxima 3/255 em 70 px de antialiasing (dark e light,
estilos 0/1/2).

Render: PySide6 6.x, Xvfb + llvmpipe (`QSG_RENDER_LOOP=basic` — o render loop
threaded trava com o Popup no llvmpipe), escala 2x, shellStyle 1, accent #0a84ff.

## Arquivos
- `sheet-dark.png`, `sheet-light.png` — as 6 (atual + A–E) lado a lado
- `sheet-dropdown.png` — dropdown aberto (hover na última linha só onde o cursor sintético gerou evento: atual/A/C/D/E escuro)
- `sheet-states.png` — normal / hover / pressed / foco / desabilitado (1x; o fundo de B claro é de antes do ajuste final do card, 0.70→0.82)
- `sheet-style0.png`, `sheet-style2.png` — regressão dos estilos 0 e 2 sobre wallpaper simulado
- `pages/` — página inteira e detalhe do dropdown por variação e modo

## Contraste medido (WCAG, cores compostas sobre a janela opaca)

| Variação | Primário/card D·L | Secundário/card D·L | Card/janela D·L |
|---|---|---|---|
| Atual | 12.2 · 16.5 | 7.4 · 6.8 | 1.147 · 1.052 |
| A Refinado | 12.0 · 16.8 | 7.3 · 6.9 | 1.164 · 1.071 |
| B Vidro | 11.5 · 16.3 | 7.1 · 6.8 | 1.218 · 1.035 |
| C Silencioso | 12.7 · 16.8 | 7.7 · 6.9 | 1.097 · 1.072 |
| D Suave | 11.5 · 16.8 | 7.1 · 6.9 | 1.219 · 1.072 |
| E Denso | 12.4 · 16.7 | 7.5 · 6.9 | 1.130 · 1.066 |

Texto secundário fica ≥ 6.8:1 em todas (nada rebaixado ao terciário). Janela
dark mantida em rgba(0.11,0.11,0.12) em todas. No claro, card/janela é baixo por
física (card branco sobre #f6f7fa); a separação vem de borda/sombra.

## Custo (página de Settings típica: 2–4 cards, ~12 itens de nav, 2 selects, 3 toggles)

| Variação | Layers/FBO extras | Shaders extras | Nós extras por página |
|---|---|---|---|
| Atual | 0 | 0 | 0 |
| A Refinado | 0 | CurveRenderer (2 chevrons) | dark: ~8 realces (Item clip + Rect); light: 2 rects de sombra por card; 2 por knob |
| B Vidro | 0 | CurveRenderer | realces em card/botão/select/sidebar/nav + 1 rect de brilho por card/sidebar |
| C Silencioso | 0 | CurveRenderer | nenhum |
| D Suave | light: 1 MultiEffect por card (FBO + blur) | MultiEffect + CurveRenderer | 2 rects por knob |
| E Denso | 0 | CurveRenderer | nenhum |

Gradientes (botão primário, tiles, brilho) são de vértice no Rectangle: sem textura.
Desligado (stock): Loaders de sombra/chevron/check inativos; realce, brilho e
sombra do knob são itens `visible: false` (instanciados, não desenhados) —
~2 objetos por card/botão/select/nav. Desprezível, mas não zero.

## O que cada uma muda
- **A Refinado** — linha de luz 1px (dark), sombra de contato 2-rects (light, sem
  offscreen), primário com gradiente + escala 0.985, toggle 40×24/knob 20 com sombra,
  chevrons/check desenhados, nav pílula de acento (sinal único) com tile em gradiente,
  título 30 Bold −0.6, seção 11 DemiBold +0.9 sem linha, label Medium, radiusLarge 14.
- **B Vidro** — superfícies tingidas de acento + brilho vertical + realce forte;
  também aplica em Frosted (2). No estilo 1 vira "dark azulado"; só brilha com blur.
- **C Silencioso** — zero gradiente/sombra; botões secundários só com contorno, nav
  neutra sem acento e sem tile, seção 12 Medium, raios 6/8/10, sidebar sem borda.
- **D Suave** — raios 10/12/20, controles em pílula, linhas 56/70, toggle 46×28,
  nav com seleção sólida em acento, sombra difusa nos cards (claro), sem bordas.
- **E Denso** — controles 28px, linhas 40/50, raios 4/6/8, nav 30px com barra de
  2.5px, hover de menu em acento sólido, check à esquerda, seção com hairline.

## Não verificado
- C++ (ThemePackCatalog + teste) não compilado: sem headers do Qt no container.
- Fonte real dos ícones da Settings (tingimento via controller) emulada com SVG recolorido.

## Recomendação

**A Refinado como base**, com dois empréstimos:
1. De **D**: linhas 56/70 e `pageMargin` 36 (a página respira sem virar iOS; o
   custo é zero, são só métricas). Deixe as pílulas e a sombra difusa de fora.
2. De **C**: seção 12 Medium +0.5 em vez de 11 DemiBold +0.9 (o caixa-alta das
   strings grita menos).

Por quê: A resolve todos os itens do diagnóstico (seleção de sinal único, seção
sem linha, profundidade, glifos desenhados, toggle maior) sem offscreen pass —
a sombra é de dois retângulos, diferente do protótipo com MultiEffect — e mantém
a densidade e a janela iguais ao Explorer. B só faz sentido se Frosted for o
estilo do dia a dia (no Default vira "dark azulado", card/janela 1.035 no claro).
C é a mais barata e honesta, mas no claro fica com cara de wireframe. D é a mais
"premium" à primeira vista, mas o MultiEffect por card e a nav em acento sólido
cansam numa página longa. E é útil como preset opcional de densidade, não como
identidade.
