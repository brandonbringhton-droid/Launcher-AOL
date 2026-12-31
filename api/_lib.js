const crypto = require('crypto');
const SB_URL = process.env.SUPABASE_URL;
const SB_KEY = process.env.SUPABASE_SECRET_KEY;
function sbHeaders(extra={}){return {apikey:SB_KEY,Authorization:`Bearer ${SB_KEY}`,'Content-Type':'application/json',...extra};}
async function sb(path,opts={}){const r=await fetch(`${SB_URL}${path}`,{...opts,headers:sbHeaders(opts.headers)});const t=await r.text();let j;try{j=JSON.parse(t)}catch{j=t}if(!r.ok)throw new Error(`Supabase ${r.status}: ${typeof j==='string'?j:JSON.stringify(j)}`);return j;}
function sign(payload){const s=process.env.LAUNCHER_SESSION_SECRET;const b=Buffer.from(JSON.stringify(payload)).toString('base64url');const h=crypto.createHmac('sha256',s).update(b).digest('base64url');return `${b}.${h}`;}
function isAuthed(req){try{const c=(req.headers.cookie||'').split(';').map(x=>x.trim()).find(x=>x.startsWith('launcher_admin='));if(!c)return false;const tok=c.split('=')[1];const [b,h]=tok.split('.');const exp=crypto.createHmac('sha256',process.env.LAUNCHER_SESSION_SECRET).update(b).digest('base64url');if(!crypto.timingSafeEqual(Buffer.from(h),Buffer.from(exp)))return false;const p=JSON.parse(Buffer.from(b,'base64url').toString());return p.exp>Date.now();}catch{return false;}}
function json(res,code,obj){res.statusCode=code;res.setHeader('Content-Type','application/json; charset=utf-8');res.setHeader('Cache-Control','no-store');res.end(JSON.stringify(obj));}
async function body(req){let d='';for await(const ch of req)d+=ch;return d?JSON.parse(d):{};}
module.exports={sb,sbHeaders,sign,isAuthed,json,body,SB_URL,SB_KEY};
