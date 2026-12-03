// Source engine A2S_INFO query (Garry's Mod, CS:S, TF2, ...).
import dgram from 'node:dgram';

const REQ = Buffer.concat([Buffer.from([0xff, 0xff, 0xff, 0xff, 0x54]), Buffer.from('Source Engine Query\0')]);

export function queryA2S(host, port = 27015, timeout = 4000) {
  return new Promise((resolve, reject) => {
    const sock = dgram.createSocket('udp4');
    const t = setTimeout(() => finish(new Error('timeout')), timeout);
    const finish = (err, res) => { clearTimeout(t); try { sock.close(); } catch {} err ? reject(err) : resolve(res); };
    sock.on('error', finish);
    sock.on('message', (msg) => {
      const type = msg[4];
      if (type === 0x41) { // challenge
        sock.send(Buffer.concat([REQ, msg.subarray(5, 9)]), port, host);
        return;
      }
      if (type !== 0x49) return finish(new Error('unexpected reply'));
      let o = 6;
      const cstr = () => { const e = msg.indexOf(0, o); const s = msg.toString('utf8', o, e); o = e + 1; return s; };
      const name = cstr(), map = cstr(), folder = cstr(), game = cstr();
      o += 2; // app id
      const players = msg[o++], max = msg[o++], bots = msg[o++];
      finish(null, { name, map, folder, game, players, max, bots });
    });
    sock.send(REQ, port, host);
  });
}
