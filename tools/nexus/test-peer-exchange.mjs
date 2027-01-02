import { generateKeyPairSync,createPublicKey,diffieHellman,randomBytes,hkdfSync,createHmac,timingSafeEqual } from 'node:crypto';
import { spawnSync } from 'node:child_process';
const classes=process.argv[2];
if(!classes)throw new Error('compiled test classes required');
const pair=generateKeyPairSync('x25519');
const pub=pair.publicKey.export({type:'spki',format:'der'}).subarray(-32).toString('base64url');
const nonce=randomBytes(32);
const run=spawnSync('java',['-cp',classes,'com.dsrnative.app.NexusPeerExchangeTest','--interop',pub,nonce.toString('base64url')],
    {encoding:'utf8',timeout:10000,maxBuffer:4096});
if(run.status!==0||!run.stdout)throw new Error('Java exchange failed');
const [remote,proof]=run.stdout.trim().split(' ');
if(![remote,proof].every(s=>/^[A-Za-z0-9_-]{43}$/.test(s)))throw new Error('invalid test frame');
const peer=createPublicKey({type:'spki',format:'der',key:Buffer.concat([Buffer.from('302a300506032b656e032100','hex'),Buffer.from(remote,'base64url')])});
const secret=diffieHellman({privateKey:pair.privateKey,publicKey:peer});
const field=s=>Buffer.concat([Buffer.from([s.length]),Buffer.from(s,'ascii')]);
const transcript=Buffer.concat([Buffer.from('DSRM-NEXUS-HANDSHAKE-v1\0'),field('interop-room'),field('interop-link'),field('host'),field('guest'),nonce,nonce]);
const key=Buffer.from(hkdfSync('sha256',secret,transcript,Buffer.from('DSRM-NEXUS-v1/guest-proof'),32));
try{
  const expected=createHmac('sha256',key).update(transcript).update('guest','ascii').digest();
  if(!timingSafeEqual(expected,Buffer.from(proof,'base64url')))throw new Error('Node/Java proof mismatch');
  console.log('Node/OpenSSL ↔ Java/JCA X25519 and HKDF proof: passed');
}finally{secret.fill(0);key.fill(0);}
