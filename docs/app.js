'use strict';
const $=s=>document.querySelector(s);let language='en',release=null,betaRelease=null;
// Follow browser/device language preferences unless the visitor explicitly overrides them.
const supportedLanguages = new Set(['en','pt']);
const languageKey = 'dsrm-language-override';
function detectLanguage(){
  for(const locale of navigator.languages?.length ? navigator.languages : [navigator.language]){
    const base = String(locale || '').toLowerCase().split(/[-_]/)[0];
    if(supportedLanguages.has(base)) return base;
  }
  return 'en';
}
let manualLanguage = null;
try{const saved=localStorage.getItem(languageKey);if(supportedLanguages.has(saved))manualLanguage=saved}catch{}
language=manualLanguage || detectLanguage();
const accessibilityText = [
  ['.skip',null,'Skip to content','Pular para o conteúdo'],
  ['#nav','aria-label','Main navigation','Navegação principal'],
  ['#menu','aria-label','Toggle menu','Abrir ou fechar menu'],
  ['#gameplay video','aria-label','Dark Souls: Reforged Mobile gameplay','Gameplay de Dark Souls: Reforged Mobile'],
  ['#mimic-video','aria-label','Offline PlayerMimic development footage','Gravação de desenvolvimento offline do PlayerMimic'],
  ['#lightbox .close','aria-label','Close image','Fechar imagem'],
  ['img[src="assets/gameplay-combat.jpg"]','alt','Combat gameplay — 43 FPS','Gameplay em combate — 43 FPS'],
  ['img[src="assets/touch.jpg"]','alt','Touch controls editor','Editor de controles touch'],
  ['img[src="assets/rooms.jpg"]','alt','Room creation screen','Tela de criação de sala'],
  ['img[src="assets/lobby.jpg"]','alt','Multiplayer lobby','Lobby multiplayer'],
  ['meta[name="description"]','content','Dark Souls: Reforged Mobile for Android. Enhanced graphics, touch controls and experimental multiplayer. Global services temporarily offline; expected return January 1, 2027.','Dark Souls: Reforged Mobile para Android. Gráficos Enhanced, controles touch e multiplayer experimental. Serviços globais temporariamente offline; previsão de retorno em 1º de janeiro de 2027.'],
  ['meta[property="og:description"]','content','The Return of Lordran: global multiplayer hosting update, community milestone and expected return.','The Return of Lordran: aviso da hospedagem multiplayer global, marco da comunidade e previsão de retorno.']
];
function localizeExtra(lang){
  for(const [selector,attribute,en,pt] of accessibilityText){
    const el=$(selector);if(!el)continue;
    const value=lang==='pt'?pt:en;
    if(attribute)el.setAttribute(attribute,value);else el.textContent=value;
  }
  const current=$('#large-shot');
  if(current?.getAttribute('src')){
    const shot=Array.from(document.querySelectorAll('.shot')).find(el=>el.dataset.image===current.getAttribute('src'));
    if(shot)current.alt=shot.querySelector('[data-en][data-pt]').textContent;
  }
}
function updateRelease(){
  if(release){
    const size=release.asset?.size;
    $('#release-info').textContent=release.tag+(size?' · '+(size/1048576).toFixed(1)+' MB':'')+' · Android ARM64';
    $('#apk-label').textContent=release.asset?(language==='pt'?'Baixar APK estável':'Download stable APK'):(language==='pt'?'Ver release estável':'View stable release');
  }
  const panel=$('#beta-download');
  if(!panel)return;
  panel.hidden=!betaRelease;
  if(!betaRelease)return;
  const {tag,asset,url}=betaRelease;
  $('#beta-apk').href=asset?.browser_download_url||url;
  $('#beta-label').textContent=asset?(language==='pt'?'Baixar versão beta':'Download beta version'):(language==='pt'?'Ver pré-release beta':'View beta pre-release');
  $('#beta-info').textContent=tag+(asset?.size?' · '+(asset.size/1048576).toFixed(1)+' MB':'');
}
function setLanguage(lang){language=lang;document.documentElement.lang=lang==='pt'?'pt-BR':'en';document.querySelectorAll('[data-en][data-pt]').forEach(el=>{const value=el.dataset[lang];if(el.matches('h1,h2')){el.innerHTML=value}else{el.textContent=value}});document.querySelectorAll('[data-en-alt][data-pt-alt]').forEach(el=>{el.alt=el.dataset[lang+'Alt']});$('#lang').textContent=lang==='en'?'PT':'EN';$('#lang').setAttribute('aria-label',lang==='en'?'Switch to Portuguese':'Mudar para inglês');document.title=lang==='pt'?'Dark Souls: Reforged Mobile — Além do remaster.':'Dark Souls: Reforged Mobile — Beyond the Remaster.';localizeExtra(lang);updateRelease()}
$('#lang').addEventListener('click',()=>{
  manualLanguage=language==='en'?'pt':'en';
  try{localStorage.setItem(languageKey,manualLanguage)}catch{}
  setLanguage(manualLanguage);
});
window.addEventListener('languagechange',()=>{if(!manualLanguage)setLanguage(detectLanguage())});
setLanguage(language);
const menu=$('#menu'),nav=$('#nav');function closeMenu(){nav.classList.remove('open');menu.setAttribute('aria-expanded','false')}menu.addEventListener('click',()=>{const open=nav.classList.toggle('open');menu.setAttribute('aria-expanded',String(open))});nav.addEventListener('click',e=>{if(e.target.closest('a'))closeMenu()});document.addEventListener('keydown',e=>{if(e.key==='Escape')closeMenu()});
const comparison = $('#comparison-range');
const comparisonImages = $('#comparison-images');
function updateComparison() {
  const value = Number(comparison.value);
  comparisonImages.style.setProperty('--split', value + '%');
  comparisonImages.querySelector('.before').hidden = value < 12;
  comparisonImages.querySelector('.after').hidden = value > 88;
}
comparison.addEventListener('input', updateComparison);
updateComparison();

const dialog=$('#lightbox'),large=$('#large-shot');document.querySelectorAll('.shot').forEach(shot=>shot.addEventListener('click',()=>{large.src=shot.dataset.image;large.alt=shot.querySelector('[data-en][data-pt]').textContent;dialog.showModal()}));dialog.querySelector('button').addEventListener('click',()=>dialog.close());dialog.addEventListener('click',e=>{if(e.target===dialog)dialog.close()});
// The static fallback links stay usable if GitHub API is unavailable or rate limited.
function selectApk(data){
  const apks=(Array.isArray(data.assets)?data.assets:[]).filter(a=>typeof a.name==='string'&&/\.apk$/i.test(a.name)&&typeof a.browser_download_url==='string'&&a.browser_download_url.startsWith('https://github.com/')&&(!a.state||a.state==='uploaded'));
  return apks.find(a=>/arm64|aarch64/i.test(a.name))||apks.find(a=>/reforged|enhanced/i.test(a.name))||apks[0];
}
function newestBeta(releases){
  let beta=null, stableTime=-Infinity, betaTime=-Infinity;
  for(const item of releases){
    if(item.draft)continue;
    const time=Date.parse(item.published_at);
    if(!Number.isFinite(time))return null;
    if(item.prerelease===true){
      if(time>betaTime || (time===betaTime && Number(item.id)>Number(beta?.id))){
        beta=item;betaTime=time;
      }
    }else if(item.prerelease===false){
      stableTime=Math.max(stableTime,time);
    }else{return null;}
  }
  return betaTime>stableTime?beta:null;
}
const releasesApi='https://api.github.com/repos/RibasDEV22/Dark-Souls-Reforged-Mobile/releases';
async function fetchReleaseData(suffix){
  const response=await fetch(releasesApi+suffix,{headers:{Accept:'application/vnd.github+json'},cache:'no-store',signal:AbortSignal.timeout(8000)});
  if(!response.ok)throw new Error('GitHub releases unavailable');
  return response.json();
}
// Keep the stable download independent of the beta discovery request.
(async()=>{
  try{
    const data=await fetchReleaseData('/latest');
    if(data.draft||data.prerelease||!data.tag_name||!data.html_url)return;
    const asset=selectApk(data);
    release={tag:data.tag_name,asset};
    $('#apk').href=asset?.browser_download_url||data.html_url;
    $('#release-link').href=data.html_url;
    updateRelease();
  }catch{}
})();
// Compare publication dates, not tag names or GitHub's stable-only latest endpoint.
// Check every page; a partial or failed response must not expose an obsolete beta.
(async()=>{
  try{
    const all=[];
    for(let page=1;;page++){
      const items=await fetchReleaseData('?per_page=100&page='+page);
      if(!Array.isArray(items))throw new Error('Invalid releases response');
      all.push(...items);
      if(items.length<100)break;
    }
    const data=newestBeta(all);
    if(!data?.tag_name||!data.html_url)return;
    betaRelease={tag:data.tag_name,asset:selectApk(data),url:data.html_url};
    updateRelease();
  }catch{}
})();

/* The video is stored as binary parts to keep GitHub uploads manageable. Fetch only on request. */
const video=$('#gameplay .video-frame video'),loadVideo=$('#load-video'),videoStatus=$('#video-status');
loadVideo.addEventListener('click',async()=>{
  loadVideo.disabled=true;
  const status=(en,pt)=>{videoStatus.dataset.en=en;videoStatus.dataset.pt=pt;videoStatus.textContent=language==='pt'?pt:en};
  status('Loading gameplay…','Carregando gameplay…');
  try{
    const parts=await Promise.all(Array.from({length:14},async(_,i)=>{
      const path='assets/video/part-'+String(i).padStart(2,'0')+'.bin';
      const response=await fetch(path);
      if(!response.ok)throw new Error('Video part unavailable');
      const bytes=await response.arrayBuffer();
      if(bytes.byteLength!==(i===13?15294:360000))throw new Error('Incomplete video part');
      return bytes;
    }));
    const blob=new Blob(parts,{type:'video/mp4'});
    if(blob.size!==4695294)throw new Error('Unexpected video size');
    video.src=URL.createObjectURL(blob);video.controls=true;video.load();
    loadVideo.hidden=true;videoStatus.textContent='';delete videoStatus.dataset.en;delete videoStatus.dataset.pt;
    loadVideo.parentElement.hidden=true;
    video.play().catch(()=>{});
  }catch(error){
    status('Could not load video. Try again.','Não foi possível carregar o vídeo. Tente novamente.');
    loadVideo.disabled=false;
  }
});

// Show the separate Phase 3B recording only when its MP4 is actually available.
(async()=>{const v=$('#mimic-video'),pending=$('#mimic-pending');if(!v||!pending)return;const src='assets/playermimic-offline.mp4';try{const r=await fetch(src,{method:'HEAD'});if(!r.ok||!(r.headers.get('content-type')||'').includes('video/'))return;v.src=src;v.hidden=false;v.closest('.mimic-media').hidden=false;pending.hidden=true;v.addEventListener('error',()=>{v.hidden=true;pending.hidden=false;const p=pending.querySelector('p');p.dataset.en='Could not load the recording.';p.dataset.pt='Não foi possível carregar a gravação.';p.textContent=p.dataset[language]});}catch{}})();

// The countdown is a calendar reference, not a live server health check.
(function initReturnCountdown(){
 const panel=document.getElementById('return-countdown'), note=document.getElementById('return-clock-note');
 if(!panel||!note)return;
 const target=Date.UTC(2027,0,1,0,0,0);
 function tick(){const left=Math.max(0,Math.ceil((target-Date.now())/1000));
  if(!left){panel.hidden=true;note.dataset.en='The calendar reset date has arrived. Global availability is still awaiting confirmation.';note.dataset.pt='A data de renovação chegou. A disponibilidade global ainda aguarda confirmação.';note.textContent=note.dataset[language];return false;}
  const values={days:Math.floor(left/86400),hours:Math.floor(left/3600)%24,minutes:Math.floor(left/60)%60,seconds:left%60};
  for(const [key,value] of Object.entries(values))document.getElementById('return-'+key).textContent=String(value).padStart(2,'0');
  panel.hidden=false;return true;
 }
 if(tick()){const interval=setInterval(()=>{if(!tick())clearInterval(interval)},1000);}
})();
