// Últimas novidades puxadas sozinhas do site oficial (mesma fonte das
// Novidades: Supabase do site, tabela news_posts, chave publishable pública).
// Contrato do launcher (PC): SÓ título clicável -> notícia no site oficial.
// Por isso a resposta traz apenas { title, url, created_at }.
// Se o site oficial falhar, cai para as novidades locais do launcher.
const { sb, json } = require('./_lib');

const SITE_SB_URL = 'https://sporhpuwzllpdwtrashb.supabase.co';
const SITE_SB_KEY = 'sb_publishable_7RIBj4HudMmXGLStK8rlgg_JX8gaK1j';

module.exports = async (req, res) => {
  try {
    const r = await fetch(
      SITE_SB_URL + '/rest/v1/news_posts?select=slug,title,published_at,created_at&status=eq.published&order=created_at.desc&limit=10',
      { headers: { apikey: SITE_SB_KEY, Authorization: 'Bearer ' + SITE_SB_KEY }, cache: 'no-store' }
    );
    if (!r.ok) throw new Error('site oficial ' + r.status);
    const rows = await r.json();
    const news = rows.map((x) => ({
      title: x.title,
      url: 'https://www.adventureofliberty.com/novidades/' + x.slug,
      created_at: x.published_at || x.created_at,
    }));
    json(res, 200, { news, source: 'site-oficial' });
  } catch (e) {
    try {
      const rows = await sb('/rest/v1/launcher_news?select=title,url,created_at&order=created_at.desc&limit=10');
      json(res, 200, { news: rows.filter(x => x.title !== '__server_status__'), source: 'launcher-fallback' });
    } catch (e2) {
      json(res, 500, { error: e2.message });
    }
  }
};
