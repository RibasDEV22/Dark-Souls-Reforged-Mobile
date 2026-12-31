// Offline cross-repository regression. No network/controller credentials, no
// persistent grant, no logging secrets. Requires the Server source checkout and
// the compiled Core diagnostic test classes. Never use production grants.
import { resolve } from 'node:path';
import { pathToFileURL } from 'node:url';
import { spawnSync } from 'node:child_process';
import { randomBytes } from 'node:crypto';

const [serverDir, classes] = process.argv.slice(2);
if (!serverDir || !classes) throw new Error('Usage: node test-issued-grant.mjs SERVER_CHECKOUT CORE_TEST_CLASSES');
const {createNexusSessionStore} = await import(pathToFileURL(resolve(serverDir,'src/nexus-session.js')).href);
const store=createNexusSessionStore();
const nonce=()=>randomBytes(32).toString('base64url');
function check(value) { if (!value) throw new Error('cross-repository grant regression failed'); }
const grant=store.issue({room:'test-room',host:'test-host',guest:'test-guest',
  hostConnection:'test-hc',guestConnection:'test-gc',hostNonce:nonce(),guestNonce:nonce()});
check(Boolean(grant));
const c=grant.context;
// Child input/output are private pipes. Do not print them even on a failure.
const input=Buffer.from([c.room,c.link,c.host,c.guest,c.hostNonce,c.guestNonce,grant.linkKey].join('\n')+'\n','ascii');
let result;
try {
  result=spawnSync('java',['-cp',resolve(classes),'com.dsrnative.app.ServerGrantInteropTest'],
    {input,encoding:'buffer',maxBuffer:4096,timeout:10000,stdio:['pipe','pipe','pipe']});
  check(result.status===0 && !result.error);
  const proofs=result.stdout.toString('ascii').trim().split('\n');
  check(proofs.length===2 && proofs.every(x=>/^[A-Za-z0-9_-]{43}$/.test(x)));
  check(store.submit({link:c.link,connection:'test-unrelated',proof:proofs[0]})==='rejected');
  check(store.submit({link:c.link,connection:'test-hc',proof:proofs[0]})==='pending');
  check(store.submit({link:c.link,connection:'test-gc',proof:proofs[1]})==='confirmed');
  check(store.size()===0);
  check(store.submit({link:c.link,connection:'test-gc',proof:proofs[1]})==='rejected');
  console.log('Server-issued grant -> Java mutual proof/real UDP -> Server confirmation and replay rejection: passed');
} finally {
  input.fill(0);
  if (result?.stdout) result.stdout.fill(0);
  if (result?.stderr) result.stderr.fill(0);
  store.clear();
}
