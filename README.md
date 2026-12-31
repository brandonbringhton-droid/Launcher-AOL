# Launcher AOL — painel de publicação (PC)

Site separado do site oficial e da Wiki: projeto Vercel próprio + Supabase próprio
(só do launcher), para não sobrecarregar `adventureofliberty.com` nem a Wiki.
Endereço: `launcher.adventureofliberty.com`.

## Acesso
- O site só abre depois da senha. Entrou uma vez, a sessão fica guardada no
  aparelho por 1 ano — não pede a senha de novo (botão "Sair deste aparelho"
  no rodapé encerra a sessão).
- A senha fica só na variável `LAUNCHER_ADMIN_PASSWORD` da Vercel.

## Menu
Mesma identidade do site oficial (preto profundo/dourado, Cinzel, logo oficial
no centro em trapézio dourado, botões paralelogramo brancos):
- Esquerda: **Início** (tutorial do que é necessário + versão no ar + últimas
  novidades) e **Atualizar** (subir arquivos e publicar).
- Direita: **Site** e **Wiki** (oficiais).

## Para o Cris publicar uma atualização
1. Extraia o build PC (pasta com `Adventure Of Liberty.exe` +
   `Adventure Of Liberty_Data`). Não suba o `.rar` fechado.
2. Em **Atualizar**: informe uma **versão nova** (ex.: `2026.12.31`), as notas
   e selecione a **pasta inteira** (ou vários arquivos soltos / arrastar e
   soltar — pode misturar).
3. Clique em **Publicar atualização**. Arquivos e manifesto vão juntos num
   clique só — não há etapa separada de manifesto. Arquivos grandes sobem em
   partes de 40 MB; cada arquivo ganha SHA-256 no manifesto.
4. Pronto: o manifesto muda na hora e o launcher do jogador mostra **Atualizar**.

## O que o launcher (programa no PC) lê
- `GET /api/manifest` → `{version, notes, exe, total_size, files:[{path,size,sha256,parts:[{url,size}]}]}`
  - Compara `version` com a instalada; diferente ⇒ botão **Atualizar**.
  - Baixa só arquivos cujo `sha256` mudou; junta `parts` na ordem; confere o
    hash; depois libera **Jogar** (`exe`).
- `GET /api/news` → últimas novidades **puxadas sozinhas do site oficial**
  (mesma fonte das Novidades: `news_posts` publicadas). Contrato: **só o
  título clicável** — `{news:[{title,url,created_at}]}` — clicou, abre a
  notícia no site oficial. Fallback local se o site oficial falhar.

## Arquitetura / limites honestos
- Vercel (projeto separado, outra conta): painel + APIs. Segredos só em
  variáveis de ambiente sensíveis — nada de chave no código.
- Supabase (projeto separado): tabelas `launcher_releases`/`launcher_news`
  (leitura pública do manifesto/notícias; escrita e lista de versões só com a
  senha do painel) + bucket público `launcher-files`.
- Plano gratuito: ~1 GB de armazenamento e tráfego mensal limitado. Para
  muitos jogadores, mover os arquivos para GitHub Releases/CDN mantendo o
  mesmo manifesto.
- Segurança: trocar/rotacionar qualquer credencial que já tenha sido colada
  em chat.

## Setup & Launcher para Windows (código aberto)

O código-fonte do **AOL-Setup.exe** e do **AOL-Launcher.exe** (32 e 64 bits)
fica em [`desktop/`](desktop/README.md), sob licença MIT, com build
automatizado no GitHub Actions. Downloads:
https://github.com/brandonbringhton-droid/Launcher-AOL/releases

### Code signing policy

Free code signing provided by [SignPath.io](https://about.signpath.io),
certificate by [SignPath Foundation](https://signpath.org). Somente binários
construídos pelo GitHub Actions a partir de releases marcadas são enviados
para assinatura, com aprovação manual do dono do repositório. Política
completa: [`desktop/CODE_SIGNING_POLICY.md`](desktop/CODE_SIGNING_POLICY.md).
