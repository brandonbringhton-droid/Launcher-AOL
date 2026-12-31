# Guia do Cris — Launcher AOL (PC)

**Resposta curta: sim, é só jogar a pasta inteira do jogo lá.**
Você não precisa separar o que mudou, não precisa montar manifesto, não
precisa subir arquivo por arquivo. O painel compara com a versão que está
no ar e **sobe sozinho só os arquivos novos ou alterados**.

- Painel: **https://launcher.adventureofliberty.com**
- Publicar build nova: aba **Atualizar**
- Baixar o launcher pra testar: no **Início** do painel, botão
  **"Baixar Launcher Experimental PC"** (versão atual: **v1.6**)

---

## 1. Publicar uma build nova (o seu trabalho, Cris)

1. **Entre no painel** com a senha. Entrou uma vez, ele não pede de novo
   neste aparelho (sessão de 1 ano).
2. Vá em **Atualizar**.
3. **Versão:** já vem preenchida automaticamente com a data do dia
   (ex.: `2026.12.31`). Se você publicar outra build no mesmo dia, ele
   incrementa sozinho (`.2`, `.3`…). **Não reutilize o número da versão
   que já está no ar** — o painel bloqueia, porque é a troca do número
   que faz o botão **Atualizar** aparecer no launcher do jogador.
4. **Notas da atualização:** escreva curto o que mudou (é o que o jogador
   lê).
5. **Arraste a pasta inteira do build** pra área grande
   "📁 Arraste a pasta inteira do jogo pra cá" — ou clique pra escolher a
   pasta. Vale a pasta do jeito que ela sai do build, com **todas as
   pastas dentro de pastas**: `Adventure Of Liberty.exe`,
   `Adventure Of Liberty_Data` e todo o resto.
   - ❌ Não suba o `.rar` fechado — tem que ser a pasta extraída.
   - ❌ Não selecione só alguns arquivos soltos achando que é "só o que
     mudou": o que não estiver na pasta **sai** da atualização (o painel
     avisa e pede confirmação se muita coisa for removida).
6. **Confira a comparação automática.** Antes de subir qualquer coisa, o
   painel calcula o SHA-256 de cada arquivo e mostra 4 caixas:
   - 🆕 **Novos** — sobem
   - ✏️ **Alterados** — sobem (substituem os antigos)
   - ✅ **Iguais** — **não sobem de novo**, reaproveita o que já está no
     servidor
   - 🗑️ **Removidos** — estavam na versão anterior e não estão mais na
     pasta; saem da atualização
   - Ele também mostra quanto vai subir de verdade
     (ex.: "Vai subir só 12 MB de 432 MB").
7. Clique em **Publicar atualização**. Arquivos e manifesto vão juntos
   num clique só — não existe um segundo passo depois. Arquivos grandes
   são divididos em partes automaticamente.
8. **Pronto.** Terminou de enviar, a atualização já está no ar.

### O que acontece do lado do jogador

- O launcher dele consulta o painel ao abrir e **a cada 30 segundos**.
- Em até ~30s ele detecta a versão nova e mostra o botão **ATUALIZAR**,
  sem precisar fechar e reabrir.
- Ao clicar, ele baixa **só os arquivos que mudaram** em relação à versão
  que ele já tem, confere tudo por SHA-256 uma vez e libera o **JOGAR**.

---

## 2. Status do servidor (Online / Manutenção / Offline)

No **Início** do painel tem o card **Status do servidor**:

- 🟢 **Online** — botão Jogar liberado
- 🟡 **Manutenção** — Jogar bloqueado (bolinha amarela no launcher)
- 🔴 **Offline** — Jogar bloqueado (bolinha vermelha)

Clicou, salvou: reflete **em tempo real** no launcher de todo mundo.
Use **Manutenção** enquanto estiver subindo uma build grande ou mexendo
no servidor, e volte pra **Online** quando terminar.

## 3. Notícias

Não precisa fazer nada: as **Últimas Novidades** do launcher vêm
sozinhas do site oficial (adventureofliberty.com). No launcher aparece
só o título, clicável, levando direto à notícia no site.

## 4. Baixar e testar o launcher (Experimental PC v1.6)

No **Início** do painel: **Baixar Launcher Experimental PC**.

- **AOL-Setup-v1.6.exe** — Windows 64 bits (o normal, quase todo PC)
- **AOL-Setup-v1.6-x86.exe** — Windows 32 bits (PC antigo)

O Setup pede o idioma (Português / English / Español / Filipino),
mostra os termos (só Termos + Privacidade são obrigatórios), deixa
instala o jogo + launcher sempre em `C:\Adventure of Liberty`, cria o atalho na Área de Trabalho apontando pra essa pasta e no final tem
**"Abrir o launcher ao fechar"**.

> ⚠️ **Aviso do Windows (SmartScreen):** como o programa ainda não tem
> assinatura digital aprovada, o Windows mostra "O Windows protegeu o
> computador / Fornecedor desconhecido". É esperado nesta fase
> experimental: clique em **Mais informações → Executar assim mesmo**.
> A assinatura gratuita via SignPath Foundation já foi solicitada;
> quando aprovar, esse aviso some com o tempo.

### Checklist rápido de teste

- [ ] Setup abre no seletor de idioma e instala em `C:\Adventure of Liberty`, com atalho na Área de Trabalho
- [ ] Launcher abre, mostra a versão no ar e a bolinha do servidor
- [ ] Notícias aparecem e o clique abre a notícia no site
- [ ] Publicar uma build de teste no painel → botão **ATUALIZAR**
      aparece no launcher em até ~30s
- [ ] Atualizar baixa só o que mudou e libera o **JOGAR**
- [ ] **Verificar Arquivos** confere tudo e dá OK
- [ ] Configurações → **Desinstalar** apaga tudo (pasta, atalho e cache)

---

## 5. Problemas comuns

| Problema | Causa provável / solução |
|---|---|
| Botão Atualizar não aparece pro jogador | A versão publicada tem o **mesmo número** da anterior. Publique de novo com número novo (o painel já sugere). |
| Painel diz que muitos arquivos serão removidos | Você selecionou arquivos soltos ou a pasta errada. Arraste a **pasta inteira** do build. |
| Aviso "sem .exe na seleção" | A pasta arrastada não é a do build (falta o `Adventure Of Liberty.exe`). Confira a pasta. |
| Nada mudou / publicação bloqueada | A pasta é idêntica à versão no ar. Sem arquivo novo/alterado, não há o que publicar. |
| Jogar bloqueado mesmo atualizado | Status do servidor está em **Manutenção** ou **Offline** no painel. Volte pra **Online**. |
| Windows bloqueou o Setup | SmartScreen (programa ainda sem assinatura). **Mais informações → Executar assim mesmo**. |

## 6. Resumo do que você precisa fazer, sempre

1. Build pronta → painel → **Atualizar**
2. Arrastar a **pasta inteira**
3. Conferir novos/alterados/iguais/removidos
4. **Publicar atualização**
5. (Se mexeu no servidor) conferir o **Status** em **Online**

Só isso. Manifesto, comparação, substituição dos alterados e aviso pro
jogador são automáticos.
