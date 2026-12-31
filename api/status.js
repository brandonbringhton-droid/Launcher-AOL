const { sb, json, body, isAuthed } = require('./_lib');

// Status do servidor do jogo, controlado no painel e lido em tempo real
// pelo launcher PC: online | maintenance | offline.
// Guardado como linha especial em launcher_news (sem tabela nova).
const KEY = '__server_status__';
const VALID = ['online', 'maintenance', 'offline'];

module.exports = async (req, res) => {
  try {
    if (req.method === 'GET') {
      const rows = await sb('/rest/v1/launcher_news?select=url,created_at&title=eq.' +
        encodeURIComponent(KEY) + '&order=created_at.desc&limit=1');
      const status = rows.length && VALID.includes(rows[0].url) ? rows[0].url : 'online';
      res.setHeader('Cache-Control', 'no-store');
      return json(res, 200, { status, updated_at: rows.length ? rows[0].created_at : null });
    }
    if (req.method !== 'POST') return json(res, 405, { error: 'method' });
    if (!isAuthed(req)) return json(res, 401, { error: 'Faça login' });
    const { status } = await body(req);
    if (!VALID.includes(status)) return json(res, 400, { error: 'status inválido' });
    await sb('/rest/v1/launcher_news?title=eq.' + encodeURIComponent(KEY), {
      method: 'DELETE', headers: { Prefer: 'return=minimal' },
    });
    await sb('/rest/v1/launcher_news', {
      method: 'POST', headers: { Prefer: 'return=minimal' },
      body: JSON.stringify({ title: KEY, url: status }),
    });
    res.setHeader('Cache-Control', 'no-store');
    json(res, 200, { ok: true, status });
  } catch (e) {
    json(res, 500, { error: e.message });
  }
};
