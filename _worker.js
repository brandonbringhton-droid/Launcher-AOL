// Cloudflare Pages Functions — mesmo contrato das APIs Vercel do painel.
// Segredos só em variáveis do Pages: SUPABASE_URL, SUPABASE_SECRET_KEY,
// LAUNCHER_ADMIN_PASSWORD, LAUNCHER_SESSION_SECRET.
function json(code, obj, extra = {}) {
  return new Response(JSON.stringify(obj), {
    status: code,
    headers: { 'Content-Type': 'application/json; charset=utf-8', 'Cache-Control': 'no-store', ...extra },
  });
}
async function sb(env, path, opts = {}) {
  const r = await fetch(env.SUPABASE_URL + path, {
    ...opts,
    headers: { apikey: env.SUPABASE_SECRET_KEY, Authorization: 'Bearer ' + env.SUPABASE_SECRET_KEY, 'Content-Type': 'application/json', ...(opts.headers || {}) },
  });
  const t = await r.text(); let j; try { j = JSON.parse(t); } catch { j = t; }
  if (!r.ok) throw new Error('Supabase ' + r.status + ': ' + (typeof j === 'string' ? j : JSON.stringify(j)));
  return j;
}
const b64u = (buf) => btoa(String.fromCharCode(...new Uint8Array(buf))).replace(/\+/g, '-').replace(/\//g, '_').replace(/=+$/, '');
const b64uDecode = (s) => atob(s.replace(/-/g, '+').replace(/_/g, '/'));
async function hmac(env, data) {
  const key = await crypto.subtle.importKey('raw', new TextEncoder().encode(env.LAUNCHER_SESSION_SECRET), { name: 'HMAC', hash: 'SHA-256' }, false, ['sign']);
  return b64u(await crypto.subtle.sign('HMAC', key, new TextEncoder().encode(data)));
}
async function sign(env, payload) {
  const b = b64u(new TextEncoder().encode(JSON.stringify(payload)));
  return b + '.' + (await hmac(env, b));
}
async function isAuthed(env, request) {
  try {
    const c = (request.headers.get('cookie') || '').split(';').map(x => x.trim()).find(x => x.startsWith('launcher_admin='));
    if (!c) return false;
    const [b, h] = c.split('=')[1].split('.');
    if (h !== await hmac(env, b)) return false;
    return JSON.parse(b64uDecode(b)).exp > Date.now();
  } catch { return false; }
}
async function body(request) { try { return await request.json(); } catch { return {}; } }

const SESSION_MS=1000*60*60*24*365;
async function h_login({request,env}){
 if(request.method==='GET')return json(200,{authed:await isAuthed(env,request)});
 if(request.method==='DELETE')return json(200,{ok:true},{'Set-Cookie':'launcher_admin=; Path=/; HttpOnly; Secure; SameSite=Lax; Max-Age=0'});
 if(request.method!=='POST')return json(405,{error:'method'});
 const {password}=await body(request);const exp=env.LAUNCHER_ADMIN_PASSWORD||'';
 const ok=Boolean(password&&exp&&password.length===exp.length&&[...password].every((c,i)=>c===exp[i]));
 if(!ok)return json(401,{error:'Senha incorreta'});
 const tok=await sign(env,{role:'admin',exp:Date.now()+SESSION_MS});
 return json(200,{ok:true},{'Set-Cookie':`launcher_admin=${tok}; Path=/; HttpOnly; Secure; SameSite=Lax; Max-Age=${Math.floor(SESSION_MS/1000)}`});
}

async function h_manifest({request,env}){try{const rows=await sb(env,'/rest/v1/launcher_releases?is_current=eq.true&select=version,notes,files,total_size,exe,created_at&limit=1');const r=rows[0];if(!r)return json(200,{version:null,notes:'Nenhuma versão publicada ainda.',files:[],total_size:0,exe:null});return json(200,{game:'Adventure of Liberty',version:r.version,notes:r.notes,exe:r.exe,total_size:Number(r.total_size),published_at:r.created_at,files:r.files});}catch(e){try{const r=await fetch('https://raw.githubusercontent.com/brandonbringhton-droid/Launcher-AOL/main/manifest-fallback.json');const m=await r.json();return json(200,{game:'Adventure of Liberty',version:m.version,notes:m.notes,exe:m.exe,total_size:Number(m.total_size),published_at:null,files:m.files,source:'fallback'});}catch(e2){return json(500,{error:e.message});}}}

// Últimas novidades puxadas sozinhas do site oficial (mesma fonte das
// Novidades: Supabase do site, tabela news_posts, chave publishable pública).
// Contrato do launcher (PC): SÓ título clicável -> notícia no site oficial.
// Por isso a resposta traz apenas { title, url, created_at }.
// Se o site oficial falhar, cai para as novidades locais do launcher.

const SITE_SB_URL = 'https://sporhpuwzllpdwtrashb.supabase.co';
const SITE_SB_KEY = 'sb_publishable_7RIBj4HudMmXGLStK8rlgg_JX8gaK1j';

async function h_news({env}) {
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
    return json(200, { news, source: 'site-oficial' });
  } catch (e) {
    try {
      const rows = await sb(env,'/rest/v1/launcher_news?select=title,url,created_at&order=created_at.desc&limit=10');
      return json(200, { news: rows.filter(x => x.title !== '__server_status__'), source: 'launcher-fallback' });
    } catch (e2) {
      return json(500, { error: e2.message });
    }
  }
};

async function h_news_admin({request,env}){
 if(!await isAuthed(env,request))return json(401,{error:'Faça login'});
 if(request.method!=='POST')return json(405,{error:'method'});
 try{const {title,body:text,url,image_url}=await body(request);if(!title)return json(400,{error:'título obrigatório'});
 const rows=await sb(env,'/rest/v1/launcher_news',{method:'POST',headers:{Prefer:'return=representation'},body:JSON.stringify({title,body:text||'',url:url||null,image_url:image_url||null})});
 return json(200,{ok:true,news:rows[0]});}catch(e){return json(500,{error:e.message});}}

async function h_release({request,env}){try{
 if(!await isAuthed(env,request))return json(401,{error:'Faça login'});
 if(request.method==='GET'){const rows=await sb(env,'/rest/v1/launcher_releases?select=version,notes,total_size,exe,is_current,created_at&order=created_at.desc&limit=20');return json(200,{releases:rows});}
 if(request.method!=='POST')return json(405,{error:'method'});
 const {version,notes,files,exe}=await body(request);
 if(!version||!Array.isArray(files)||!files.length)return json(400,{error:'versão e arquivos são obrigatórios'});
 const total=files.reduce((a,f)=>a+Number(f.size||0),0);
 await sb(env,'/rest/v1/launcher_releases?is_current=eq.true',{method:'PATCH',headers:{Prefer:'return=minimal'},body:JSON.stringify({is_current:false})});
 const rows=await sb(env,'/rest/v1/launcher_releases',{method:'POST',headers:{Prefer:'return=representation'},body:JSON.stringify({version,notes:notes||'',files,total_size:total,exe:exe||'Adventure Of Liberty.exe',is_current:true})});
 return json(200,{ok:true,release:rows[0]});}catch(e){return json(500,{error:e.message});}}

const KEY='__server_status__';const VALID=['online','maintenance','offline'];
async function h_status({request,env}){try{
 if(request.method==='GET'){const rows=await sb(env,'/rest/v1/launcher_news?select=url,created_at&title=eq.'+encodeURIComponent(KEY)+'&order=created_at.desc&limit=1');return json(200,{status:rows.length&&VALID.includes(rows[0].url)?rows[0].url:'online',updated_at:rows.length?rows[0].created_at:null});}
 if(request.method!=='POST')return json(405,{error:'method'});
 if(!await isAuthed(env,request))return json(401,{error:'Faça login'});
 const {status}=await body(request);if(!VALID.includes(status))return json(400,{error:'status inválido'});
 await sb(env,'/rest/v1/launcher_news?title=eq.'+encodeURIComponent(KEY),{method:'DELETE',headers:{Prefer:'return=minimal'}});
 await sb(env,'/rest/v1/launcher_news',{method:'POST',headers:{Prefer:'return=minimal'},body:JSON.stringify({title:KEY,url:status})});
 return json(200,{ok:true,status});}catch(e){if(request.method==='GET')return json(200,{status:'online',updated_at:null,source:'fallback'});return json(500,{error:e.message});}}

async function h_upload_url({request,env}){
 if(!await isAuthed(env,request))return json(401,{error:'Faça login'});
 if(request.method!=='POST')return json(405,{error:'method'});
 try{const {path}=await body(request);if(!path||path.includes('..'))return json(400,{error:'caminho inválido'});
 const enc=path.split('/').map(encodeURIComponent).join('/');
 const r=await fetch(`${env.SUPABASE_URL}/storage/v1/object/upload/sign/launcher-files/${enc}`,{method:'POST',headers:{apikey:env.SUPABASE_SECRET_KEY,Authorization:'Bearer '+env.SUPABASE_SECRET_KEY,'Content-Type':'application/json'},body:JSON.stringify({})});
 const j=await r.json();if(!r.ok)throw new Error(JSON.stringify(j));
 return json(200,{signedUrl:`${env.SUPABASE_URL}/storage/v1${j.url}`,publicUrl:`${env.SUPABASE_URL}/storage/v1/object/public/launcher-files/${enc}`});
 }catch(e){return json(500,{error:e.message});}}

const ROUTES={'/api/login':h_login,'/api/manifest':h_manifest,'/api/news':h_news,'/api/news-admin':h_news_admin,'/api/release':h_release,'/api/status':h_status,'/api/upload-url':h_upload_url};
export default { async fetch(request, env) {
  const url=new URL(request.url);
  const h=ROUTES[url.pathname];
  if(h) return h({request,env});
  if(url.pathname.startsWith('/download/')){
    const file=url.pathname.split('/').pop();
    return Response.redirect('https://github.com/brandonbringhton-droid/Launcher-AOL/raw/main/download/'+file,302);
  }
  return env.ASSETS.fetch(request);
}};
