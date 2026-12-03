// Vercel serverless: POST dari ESP32, GET dari dashboard.
// Penyimpanan: Upstash Redis (env UPSTASH_REDIS_REST_URL/TOKEN atau KV_REST_API_URL/TOKEN).
// Tanpa Redis: memori sementara (tidak andal di serverless, hanya untuk uji coba).
const URL_ = process.env.UPSTASH_REDIS_REST_URL || process.env.KV_REST_API_URL;
const TOKEN = process.env.UPSTASH_REDIS_REST_TOKEN || process.env.KV_REST_API_TOKEN;
const KEY = 'autofirepult';
let mem = null;

const fresh = () => ({
  status: { state: 'UNKNOWN', auto: null, flame: false, fire_count: 0, uptime_s: 0, last_seen: null },
  events: [], history: [],
});

async function redis(cmd) {
  const r = await fetch(URL_, { method: 'POST', headers: { Authorization: 'Bearer ' + TOKEN }, body: JSON.stringify(cmd) });
  return (await r.json()).result;
}
async function load() {
  if (!URL_ || !TOKEN) return mem || fresh();
  const raw = await redis(['GET', KEY]);
  return raw ? JSON.parse(raw) : fresh();
}
async function save(d) {
  if (!URL_ || !TOKEN) { mem = d; return; }
  await redis(['SET', KEY, JSON.stringify(d)]);
}

function update(d, b) {
  const s = d.status, prev = { ...s }, now = Date.now() / 1000;
  const log = (kind, msg) => { d.events.unshift({ t: now, kind, msg }); d.events.length = Math.min(d.events.length, 100); };
  for (const k of ['state', 'auto', 'flame', 'fire_count', 'uptime_s']) if (k in b) s[k] = b[k];
  s.last_seen = now;
  if (prev.last_seen === null) log('info', 'ESP32 terhubung ke dashboard');
  if (s.flame && !prev.flame) log('flame', 'API TERDETEKSI oleh kamera');
  if (s.fire_count > (prev.fire_count || 0)) log('fire', `Auto Fire Pult menembak (total ${s.fire_count})`);
  if (prev.state !== s.state && prev.state !== 'UNKNOWN') log('info', `State berubah: ${prev.state} -> ${s.state}`);
  d.history.push({ t: now, flame: s.flame ? 1 : 0, ready: s.state === 'READY' ? 1 : 0 });
  d.history = d.history.slice(-120);
}

module.exports = async (req, res) => {
  res.setHeader('Access-Control-Allow-Origin', '*');
  res.setHeader('Access-Control-Allow-Headers', 'Content-Type, X-Key');
  res.setHeader('Cache-Control', 'no-store');
  if (req.method === 'OPTIONS') return res.status(204).end();
  try {
    if (req.method === 'POST') {
      if (process.env.DASH_KEY && req.headers['x-key'] !== process.env.DASH_KEY)
        return res.status(401).json({ error: 'key salah' });
      const b = typeof req.body === 'string' ? JSON.parse(req.body || '{}') : (req.body || {});
      const d = await load();
      update(d, b);
      await save(d);
      return res.status(200).json({ ok: true });
    }
    const d = await load();
    return res.status(200).json({ now: Date.now() / 1000, status: d.status, events: d.events.slice(0, 30), history: d.history });
  } catch (e) {
    return res.status(500).json({ error: String(e) });
  }
};
