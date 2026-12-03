// Minecraft Java "Server List Ping" — talks to the server directly, no third-party API.
import net from 'node:net';

const varint = (n) => {
  const out = [];
  n >>>= 0;
  do { let b = n & 0x7f; n >>>= 7; if (n) b |= 0x80; out.push(b); } while (n);
  return Buffer.from(out);
};
const str = (s) => { const b = Buffer.from(s, 'utf8'); return Buffer.concat([varint(b.length), b]); };
const packet = (id, ...parts) => { const body = Buffer.concat([varint(id), ...parts]); return Buffer.concat([varint(body.length), body]); };

function readVarint(buf, off) {
  let val = 0, shift = 0, b;
  do {
    if (off >= buf.length) return null;
    b = buf[off++]; val |= (b & 0x7f) << shift; shift += 7;
  } while (b & 0x80);
  return [val, off];
}

export function pingMinecraft(host, port = 25565, timeout = 5000) {
  return new Promise((resolve, reject) => {
    const sock = net.connect({ host, port });
    let buf = Buffer.alloc(0);
    const done = (err, res) => { sock.destroy(); err ? reject(err) : resolve(res); };
    sock.setTimeout(timeout, () => done(new Error('timeout')));
    sock.on('error', done);
    sock.on('connect', () => {
      const p = Buffer.alloc(2); p.writeUInt16BE(port);
      sock.write(packet(0, varint(767), str(host), p, varint(1)));
      sock.write(packet(0));
    });
    sock.on('data', (d) => {
      buf = Buffer.concat([buf, d]);
      const len = readVarint(buf, 0); if (!len) return;
      if (buf.length < len[1] + len[0]) return;
      const id = readVarint(buf, len[1]); const sl = readVarint(buf, id[1]);
      try {
        const json = JSON.parse(buf.subarray(sl[1], sl[1] + sl[0]).toString('utf8'));
        done(null, { online: json.players?.online ?? 0, max: json.players?.max ?? 0, version: json.version?.name, motd: json.description });
      } catch (e) { done(e); }
    });
  });
}
