# Launcher AOL — painel de publicação (PC)

Site separado do site oficial e da Wiki: projeto Vercel próprio + Supabase próprio
(só do launcher), para não sobrecarregar `adventureofliberty.com` nem a Wiki.

## Para o Cris publicar uma atualização
1. Extraia o build PC (pasta com `Adventure Of Liberty.exe` + `Adventure Of Liberty_Data`).
   Não suba o `.rar` fechado.
2. Abra o painel, entre com a senha, informe uma **versão nova** (ex.: `2026.12.31`)
   e as notas da atualização.
3. Selecione a **pasta inteira** do jogo (ou vários arquivos soltos /
   arrastar e soltar — multi-arquivos, pode misturar) e clique em **Publicar versão**.
   Arquivos grandes são divididos em partes automaticamente; cada arquivo ganha
   SHA-256 no manifesto.
4. Pronto: o manifesto muda na hora e o launcher do jogador mostra **Atualizar**.

## O que o launcher (programa no PC) lê
- `GET /api/manifest` → `{version, notes, exe, total_size, files:[{path,size,sha256,parts:[{url,size}]}]}`
  - Compara `version` com a instalada; diferente ⇒ botão **Atualizar**.
  - Baixa só arquivos cujo `sha256` mudou; junta `parts` na ordem; confere o hash;
    depois libera **Jogar** (`exe`).
- `GET /api/news` → últimas novidades **puxadas sozinhas do site oficial**
  (mesma fonte das Novidades: `news_posts` publicadas) para a tela inicial
  do launcher; publicou no site, aparece no launcher. Fallback local se o
  site oficial falhar.

## Arquitetura / limites honestos
- Vercel (projeto separado): painel + APIs. Segredos só em variáveis de ambiente
  sensíveis da Vercel — nada de chave no código.
- Supabase (projeto separado): tabelas `launcher_releases`/`launcher_news`
  (leitura pública, escrita só pelo servidor do painel) + bucket público
  `launcher-files`.
- Plano gratuito: ~1 GB de armazenamento e tráfego mensal limitado; arquivos
  acima do limite por arquivo sobem em partes de 40 MB. Para muitos jogadores,
  mover os arquivos para GitHub Releases/CDN mantendo o mesmo manifesto.
- Segurança: trocar/rotacionar qualquer credencial que já tenha sido colada em
  chat; a senha do painel fica só na variável `LAUNCHER_ADMIN_PASSWORD` da Vercel.
