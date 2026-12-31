const { sb, json, body, isAuthed } = require('./_lib');

// Publicar atualização = arquivos já enviados + manifesto trocado no mesmo
// clique (fluxo unificado do painel). A lista de versões é do painel
// (exige senha); o manifesto público que o launcher lê fica em /api/manifest.
module.exports = async (req, res) => {
  try {
    if (!isAuthed(req)) return json(res, 401, { error: 'Faça login' });

    if (req.method === 'GET') {
      const rows = await sb('/rest/v1/launcher_releases?select=version,notes,total_size,exe,is_current,created_at&order=created_at.desc&limit=20');
      return json(res, 200, { releases: rows });
    }

    if (req.method !== 'POST') return json(res, 405, { error: 'method' });

    const { version, notes, files, exe } = await body(req);
    if (!version || !Array.isArray(files) || !files.length) {
      return json(res, 400, { error: 'versão e arquivos são obrigatórios' });
    }
    const total = files.reduce((a, f) => a + Number(f.size || 0), 0);
    await sb('/rest/v1/launcher_releases?is_current=eq.true', {
      method: 'PATCH',
      headers: { Prefer: 'return=minimal' },
      body: JSON.stringify({ is_current: false }),
    });
    const rows = await sb('/rest/v1/launcher_releases', {
      method: 'POST',
      headers: { Prefer: 'return=representation' },
      body: JSON.stringify({
        version,
        notes: notes || '',
        files,
        total_size: total,
        exe: exe || 'Adventure Of Liberty.exe',
        is_current: true,
      }),
    });
    json(res, 200, { ok: true, release: rows[0] });
  } catch (e) {
    json(res, 500, { error: e.message });
  }
};
