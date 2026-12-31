const { sign, json, body, isAuthed } = require('./_lib');
const crypto = require('crypto');

// Sessão longa: entrou uma vez com a senha, não pede de novo neste aparelho.
const SESSION_MS = 1000 * 60 * 60 * 24 * 365; // 1 ano

module.exports = async (req, res) => {
  if (req.method === 'GET') return json(res, 200, { authed: isAuthed(req) });

  if (req.method === 'DELETE') {
    res.setHeader('Set-Cookie', 'launcher_admin=; Path=/; HttpOnly; Secure; SameSite=Lax; Max-Age=0');
    return json(res, 200, { ok: true });
  }

  if (req.method !== 'POST') return json(res, 405, { error: 'method' });

  const { password } = await body(req);
  const exp = process.env.LAUNCHER_ADMIN_PASSWORD || '';
  const ok = Boolean(password && exp && password.length === exp.length &&
    crypto.timingSafeEqual(Buffer.from(password), Buffer.from(exp)));
  if (!ok) return json(res, 401, { error: 'Senha incorreta' });

  const tok = sign({ role: 'admin', exp: Date.now() + SESSION_MS });
  res.setHeader('Set-Cookie',
    `launcher_admin=${tok}; Path=/; HttpOnly; Secure; SameSite=Lax; Max-Age=${Math.floor(SESSION_MS / 1000)}`);
  json(res, 200, { ok: true });
};
