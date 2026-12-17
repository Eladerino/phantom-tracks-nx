"use strict";
/* Phantom Tracks: Phantom Hourglass trophy icons.
   One RetroAchievements API call with the visitor's own key, then public
   badge files with no key. Nothing is stored or logged. No badge art is
   hosted here. */
const CONFIG = Object.freeze({
  // Single place to change if the combined Switch layout moves.
  // Current proven code path on the SD card: /switch/ph-recomp/data/trophy-icons/
  switchTrophyPath: "switch/ph-recomp/data/trophy-icons",
  api: "https://retroachievements.org/API/API_GetGameExtended.php",
  media: "https://media.retroachievements.org/Badge/",
  concurrency: 4,
  maxPngBytes: 512 * 1024
});

const CATALOG = {
  "schema": 1,
  "game": "phantom-hourglass",
  "raGameId": 14323,
  "provenance": "Numbers and titles transcribed mechanically from public dguillot-gh/phantom-tracks games/ph/frontend/src/achievements.cpp build_catalog() at 26ab623c8358ff1b9587e0cb0b49b92f8d7c643d (GPL-3.0 repo). Titles follow the RetroAchievements set; no badge art, descriptions, keys, or game data.",
  "trophies": [
    {
      "number": 1,
      "title": "Permission Shmermission",
      "titleKey": "permissionshmermission"
    },
    {
      "number": 2,
      "title": "Treasure Hunter",
      "titleKey": "treasurehunter"
    },
    {
      "number": 3,
      "title": "Seeker of Power",
      "titleKey": "seekerofpower"
    },
    {
      "number": 4,
      "title": "Omnipotence",
      "titleKey": "omnipotence"
    },
    {
      "number": 5,
      "title": "Seeker of Wisdom",
      "titleKey": "seekerofwisdom"
    },
    {
      "number": 6,
      "title": "Omniscience",
      "titleKey": "omniscience"
    },
    {
      "number": 7,
      "title": "Seeker of Courage",
      "titleKey": "seekerofcourage"
    },
    {
      "number": 8,
      "title": "Omnivalor",
      "titleKey": "omnivalor"
    },
    {
      "number": 9,
      "title": "Africus",
      "titleKey": "africus"
    },
    {
      "number": 10,
      "title": "Corus",
      "titleKey": "corus"
    },
    {
      "number": 11,
      "title": "Vulturnus",
      "titleKey": "vulturnus"
    },
    {
      "number": 12,
      "title": "Caecias",
      "titleKey": "caecias"
    },
    {
      "number": 13,
      "title": "Scorching Earth",
      "titleKey": "scorchingearth"
    },
    {
      "number": 14,
      "title": "Hidden in Flame",
      "titleKey": "hiddeninflame"
    },
    {
      "number": 15,
      "title": "A Vision of Darkness",
      "titleKey": "avisionofdarkness"
    },
    {
      "number": 16,
      "title": "Back at Ya!",
      "titleKey": "backatya"
    },
    {
      "number": 17,
      "title": "Tempus Fugit",
      "titleKey": "tempusfugit"
    },
    {
      "number": 18,
      "title": "Open Fire!",
      "titleKey": "openfire"
    },
    {
      "number": 19,
      "title": "Dig to the Center of the Earth!",
      "titleKey": "digtothecenteroftheearth"
    },
    {
      "number": 20,
      "title": "Where the Wind Blows",
      "titleKey": "wherethewindblows"
    },
    {
      "number": 21,
      "title": "And Kablooey!",
      "titleKey": "andkablooey"
    },
    {
      "number": 22,
      "title": "A Short Fuse",
      "titleKey": "ashortfuse"
    },
    {
      "number": 23,
      "title": "Hidden in Wind",
      "titleKey": "hiddeninwind"
    },
    {
      "number": 24,
      "title": "The Sands of Time",
      "titleKey": "thesandsoftime"
    },
    {
      "number": 25,
      "title": "Mental Reflection",
      "titleKey": "mentalreflection"
    },
    {
      "number": 26,
      "title": "An Arm and a Leg",
      "titleKey": "anarmandaleg"
    },
    {
      "number": 27,
      "title": "A Bowyer's Pride",
      "titleKey": "abowyerspride"
    },
    {
      "number": 28,
      "title": "Minimalist",
      "titleKey": "minimalist"
    },
    {
      "number": 29,
      "title": "Hidden in Oblivion",
      "titleKey": "hiddeninoblivion"
    },
    {
      "number": 30,
      "title": "Quadruple Break Up",
      "titleKey": "quadruplebreakup"
    },
    {
      "number": 31,
      "title": "Petraphobia",
      "titleKey": "petraphobia"
    },
    {
      "number": 32,
      "title": "Two in a Row",
      "titleKey": "twoinarow"
    },
    {
      "number": 33,
      "title": "Precision Demolition",
      "titleKey": "precisiondemolition"
    },
    {
      "number": 34,
      "title": "Seamless Relay",
      "titleKey": "seamlessrelay"
    },
    {
      "number": 35,
      "title": "Why Don't Ya Just Shoot Him?",
      "titleKey": "whydontyajustshoothim"
    },
    {
      "number": 36,
      "title": "Sanguine Ore",
      "titleKey": "sanguineore"
    },
    {
      "number": 37,
      "title": "The Hooks!",
      "titleKey": "thehooks"
    },
    {
      "number": 38,
      "title": "One Head Is Better than Two",
      "titleKey": "oneheadisbetterthantwo"
    },
    {
      "number": 39,
      "title": "Lacrimal Ore",
      "titleKey": "lacrimalore"
    },
    {
      "number": 40,
      "title": "Rookie Cartographer",
      "titleKey": "rookiecartographer"
    },
    {
      "number": 41,
      "title": "Regular Cartographer",
      "titleKey": "regularcartographer"
    },
    {
      "number": 42,
      "title": "Veteran Cartographer",
      "titleKey": "veterancartographer"
    },
    {
      "number": 43,
      "title": "Legendary Cartographer",
      "titleKey": "legendarycartographer"
    },
    {
      "number": 44,
      "title": "Stop!",
      "titleKey": "stop"
    },
    {
      "number": 45,
      "title": "Hammer Time!",
      "titleKey": "hammertime"
    },
    {
      "number": 46,
      "title": "Sudorific Ore",
      "titleKey": "sudorificore"
    },
    {
      "number": 47,
      "title": "Be the Crane",
      "titleKey": "bethecrane"
    },
    {
      "number": 48,
      "title": "World Explorer",
      "titleKey": "worldexplorer"
    },
    {
      "number": 49,
      "title": "Rollin', Rollin', Rollin'",
      "titleKey": "rollinrollinrollin"
    },
    {
      "number": 50,
      "title": "Armed to the Teeth",
      "titleKey": "armedtotheteeth"
    },
    {
      "number": 51,
      "title": "Heartthrob",
      "titleKey": "heartthrob"
    },
    {
      "number": 52,
      "title": "Second Intention",
      "titleKey": "secondintention"
    },
    {
      "number": 53,
      "title": "Action Port",
      "titleKey": "actionport"
    },
    {
      "number": 54,
      "title": "Renowned Angler",
      "titleKey": "renownedangler"
    },
    {
      "number": 55,
      "title": "Gale Treader",
      "titleKey": "galetreader"
    },
    {
      "number": 56,
      "title": "Double Hero",
      "titleKey": "doublehero"
    },
    {
      "number": 57,
      "title": "Sharpshooter",
      "titleKey": "sharpshooter"
    },
    {
      "number": 58,
      "title": "Thorough Exorcism",
      "titleKey": "thoroughexorcism"
    },
    {
      "number": 59,
      "title": "Ars Bellica",
      "titleKey": "arsbellica"
    },
    {
      "number": 60,
      "title": "The Phantombuster",
      "titleKey": "thephantombuster"
    },
    {
      "number": 61,
      "title": "The Virtue of Balance",
      "titleKey": "thevirtueofbalance"
    },
    {
      "number": 62,
      "title": "Pristine Path",
      "titleKey": "pristinepath"
    },
    {
      "number": 63,
      "title": "Eroding Will",
      "titleKey": "erodingwill"
    },
    {
      "number": 64,
      "title": "Leech Killer",
      "titleKey": "leechkiller"
    },
    {
      "number": 65,
      "title": "The Green Baron",
      "titleKey": "thegreenbaron"
    },
    {
      "number": 66,
      "title": "Defender of the Seas",
      "titleKey": "defenderoftheseas"
    },
    {
      "number": 67,
      "title": "A Wish for Freedom",
      "titleKey": "awishforfreedom"
    }
  ]
};

function titleKey(s) {
  let out = "";
  for (const ch of String(s)) {
    if (/^[A-Za-z0-9]$/.test(ch)) out += ch.toLowerCase();
  }
  return out;
}
function keyValid(k) { return /^[A-Za-z0-9]{16,64}$/.test(k); }

function matchAchievements(catalog, achievements) {
  const rows = Array.isArray(achievements) ? achievements : Object.values(achievements || {});
  const first = new Map();
  for (const row of rows) {
    if (!row || !/^\d+$/.test(String(row.BadgeName || ""))) continue;
    const k = titleKey(row.Title || "");
    if (k && !first.has(k)) first.set(k, String(row.BadgeName));
  }
  const matched = [], missing = [];
  for (const t of catalog.trophies) {
    const badge = first.get(t.titleKey || titleKey(t.title));
    (badge ? matched : missing).push(badge ? { ...t, badge } : t);
  }
  return { matched, missing };
}

function validatePng(bytes) {
  if (!bytes || bytes.length < 24 || bytes.length > CONFIG.maxPngBytes) return false;
  const magic = [137,80,78,71,13,10,26,10];
  if (!magic.every((b,i) => bytes[i] === b)) return false;
  if (String.fromCharCode(...bytes.slice(12,16)) !== "IHDR") return false;
  const n = o => (bytes[o]*16777216) + (bytes[o+1]<<16) + (bytes[o+2]<<8) + bytes[o+3];
  const w = n(16), h = n(20);
  return w >= 1 && w <= 512 && h >= 1 && h <= 512;
}

const CRC_TABLE = (() => {
  const t = new Uint32Array(256);
  for (let n=0;n<256;n++){let c=n;for(let k=0;k<8;k++)c=c&1?0xEDB88320^(c>>>1):c>>>1;t[n]=c>>>0;}
  return t;
})();
function crc32(bytes) {
  let c = 0xFFFFFFFF;
  for (const b of bytes) c = CRC_TABLE[(c ^ b) & 255] ^ (c >>> 8);
  return (c ^ 0xFFFFFFFF) >>> 0;
}
function makeZip(entries) {
  const enc = new TextEncoder(), chunks = [], central = [];
  let offset = 0;
  const u16 = v => new Uint8Array([v&255,(v>>>8)&255]);
  const u32 = v => new Uint8Array([v&255,(v>>>8)&255,(v>>>16)&255,(v>>>24)&255]);
  const time = 0, date = ((2024-1980)<<9) | (1<<5) | 1;
  for (const e of entries) {
    const name = enc.encode(e.name), data = e.data, crc = crc32(data);
    const local = [u32(0x04034b50),u16(20),u16(0x800),u16(0),u16(time),u16(date),
      u32(crc),u32(data.length),u32(data.length),u16(name.length),u16(0),name,data];
    chunks.push(...local);
    central.push(u32(0x02014b50),u16(20),u16(20),u16(0x800),u16(0),u16(time),u16(date),
      u32(crc),u32(data.length),u32(data.length),u16(name.length),u16(0),u16(0),u16(0),
      u16(0),u32(0),u32(offset),name);
    offset += local.reduce((a,c)=>a+c.length,0);
  }
  const centralSize = central.reduce((a,c)=>a+c.length,0);
  const end = [u32(0x06054b50),u16(0),u16(0),u16(entries.length),u16(entries.length),
    u32(centralSize),u32(offset),u16(0)];
  const all = [...chunks,...central,...end];
  const out = new Uint8Array(all.reduce((a,c)=>a+c.length,0));
  let p=0; for (const c of all){out.set(c,p);p+=c.length;}
  return out;
}

function readme(platform) {
  if (platform === "switch") return "Phantom Hourglass trophy icons\n\nExtract this zip at the root of the SD card. The icons land in /"+CONFIG.switchTrophyPath+"/\nRestart Phantom Hourglass, then open Trophies.\nBadge art belongs to its makers. Private use only. Do not re-upload this zip.\n";
  return "Phantom Hourglass trophy icons\n\nPut the trophy-icons folder in the Phantom Hourglass data folder shown on the page.\nRestart Phantom Hourglass, then open Trophies.\nBadge art belongs to its makers. Private use only. Do not re-upload this zip.\n";
}
function buildEntries(platform, icons) {
  const names = [...icons.keys()].sort((a,b)=>parseInt(a)-parseInt(b)||a.length-b.length);
  const prefix = platform==="switch" ? CONFIG.switchTrophyPath+"/" : platform==="android" ? "" : "trophy-icons/";
  const entries = names.map(n=>({name:prefix+n,data:icons.get(n)}));
  if (platform !== "android") entries.push({name:"README.txt",data:new TextEncoder().encode(readme(platform))});
  return entries;
}
function zipName(platform){return "phantom-hourglass-trophy-icons-"+platform+".zip";}

const sleep = ms => new Promise(r=>setTimeout(r,ms));
async function fetchRetryOnce(fetchFn, url, options, delayFn=sleep) {
  let r = await fetchFn(url, options);
  if (r.status === 429 || r.status >= 500) {
    const after = Number(r.headers && r.headers.get && r.headers.get("Retry-After"));
    await delayFn(Number.isFinite(after) && after>0 ? Math.min(after*1000,10000) : 800);
    if (options.signal && options.signal.aborted) throw new DOMException("Cancelled","AbortError");
    r = await fetchFn(url, options);
  }
  return r;
}
async function fetchSet(catalog, key, fetchFn=fetch, signal, delayFn=sleep) {
  if (!keyValid(key)) throw new Error("That key does not look right. It should be 16 to 64 letters and numbers.");
  const url = CONFIG.api+"?i="+encodeURIComponent(catalog.raGameId)+"&y="+encodeURIComponent(key);
  let r;
  try { r = await fetchRetryOnce(fetchFn,url,{credentials:"omit",referrerPolicy:"no-referrer",cache:"no-store",signal},delayFn); }
  catch(e){ if(e && e.name==="AbortError") throw e; throw new Error("Could not reach RetroAchievements."); }
  if (r.status===401 || r.status===403) throw new Error("RetroAchievements refused that key.");
  if (!r.ok) throw new Error("RetroAchievements returned an error ("+r.status+").");
  let data; try{data=await r.json();}catch{throw new Error("RetroAchievements returned something unreadable.");}
  if (!data || !data.Achievements) throw new Error("RetroAchievements refused that key or returned no set.");
  return matchAchievements(catalog,data.Achievements);
}
async function downloadIcons(matched, fetchFn=fetch, signal, onProgress=()=>{}, delayFn=sleep) {
  const tasks=[];
  for(const t of matched){tasks.push({t,file:t.number+".png",badge:t.badge+".png"});tasks.push({t,file:t.number+"_lock.png",badge:t.badge+"_lock.png"});}
  const icons=new Map(), failures=[]; let next=0,done=0;
  async function worker(){
    while(next<tasks.length){
      if(signal && signal.aborted) throw new DOMException("Cancelled","AbortError");
      const task=tasks[next++];
      try{
        const r=await fetchRetryOnce(fetchFn,CONFIG.media+task.badge,{credentials:"omit",referrerPolicy:"no-referrer",signal},delayFn);
        if(!r.ok) throw new Error("HTTP "+r.status);
        const bytes=new Uint8Array(await r.arrayBuffer());
        if(!validatePng(bytes)) throw new Error("not a sane PNG");
        icons.set(task.file,bytes);
      }catch(e){ if(e && e.name==="AbortError") throw e; failures.push({number:task.t.number,title:task.t.title,file:task.file}); }
      onProgress(++done,tasks.length);
    }
  }
  await Promise.all(Array.from({length:Math.min(CONFIG.concurrency,tasks.length)},worker));
  failures.sort((a,b)=>a.number-b.number||a.file.localeCompare(b.file));
  return {icons,failures};
}

const TrophyCore={CONFIG,titleKey,keyValid,matchAchievements,validatePng,crc32,makeZip,buildEntries,zipName,fetchSet,downloadIcons};
if (typeof module!=="undefined") module.exports=TrophyCore;

if (typeof document!=="undefined") {
  const $=id=>document.getElementById(id);
  let catalog=CATALOG, matched=[], missing=[], icons=null, controller=null, zipUrl=null;
  const platform=()=>document.querySelector("input[name=platform]:checked").value;
  const steps={
    switch:"<ol><li>Extract the zip at the root of the SD card. Icons land in <code>/"+CONFIG.switchTrophyPath+"/</code>.</li><li>Restart Phantom Hourglass and open Trophies. The first open may show placeholders for a moment.</li></ol><p class='note'>Never put your key on the card. If icons do not show, check the folder above first.</p>",
    android:"<ol><li>Keep the zip as it is.</li><li>In the Phantom Hourglass launcher settings, choose Trophy icons (.zip), then Import.</li><li>Open Achievements.</li></ol>",
    linux:"<ol><li>Extract the zip.</li><li>Put the <code>trophy-icons</code> folder in <code>~/.local/share/PhantomTracks/games/ph/</code> (under <code>$XDG_DATA_HOME</code> if you set it). Portable copies use <code>data/games/ph/</code> beside the AppImage. The standalone Phantom Hourglass build uses <code>~/.local/share/PH-Recomp/PhantomHourglass/</code> instead.</li><li>Restart Phantom Hourglass and open Trophies.</li></ol>",
    windows:"<p>The game can already fetch these itself: use Download trophy icons in game. This zip is a manual backup.</p><ol><li>Extract the zip.</li><li>Put the <code>trophy-icons</code> folder in <code>%APPDATA%\\PhantomTracks\\games\\ph\\</code>. Portable copies use <code>data\\games\\ph\\</code> beside the exe. The standalone Phantom Hourglass build uses <code>%APPDATA%\\PH-Recomp\\PhantomHourglass\\</code> instead.</li><li>Restart Phantom Hourglass and open Trophies.</li></ol>"
  };
  const notes={
    switch:"You get a zip laid out for the SD card, for the combined Switch build.",
    android:"You get a flat zip for the launcher's import button.",
    linux:"You get a zip holding one trophy-icons folder to copy into place.",
    windows:"Windows already fetches these in game, so this zip is only a manual backup."
  };
  function setLeg(id,state){$(id).dataset.state=state;}
  function renderShelf(){
    const shelf=$("shelf");
    const frag=document.createDocumentFragment();
    for(const t of catalog.trophies){
      const li=document.createElement("li");li.className="slot";li.id="slot-"+t.number;
      li.textContent=t.number;li.title=t.number+". "+t.title;
      frag.append(li);
    }
    shelf.replaceChildren(frag);
  }
  function markShelf(){
    const found=new Set(matched.map(t=>t.number));
    for(const t of catalog.trophies){
      const li=$("slot-"+t.number);
      if(li && li.dataset.state!=="filled") li.dataset.state=found.has(t.number)?"matched":"missing";
    }
  }
  function fillSlot(number,bytes){
    const li=$("slot-"+number);if(!li||li.dataset.state==="filled")return;
    const img=document.createElement("img");
    img.src=URL.createObjectURL(new Blob([bytes],{type:"image/png"}));img.alt="";
    img.addEventListener("load",()=>URL.revokeObjectURL(img.src),{once:true});
    li.append(img);li.dataset.state="filled";
  }
  function renderPlatform(){
    $("steps").innerHTML=steps[platform()];
    $("platform-note").textContent=notes[platform()];
    if(icons && icons.size) offerZip();
  }
  function listMissing(items,label){
    $("missing").replaceChildren();
    if(!items.length)return;
    const p=document.createElement("p");p.textContent=label;$("missing").append(p);
    const ul=document.createElement("ul");
    for(const t of items){const li=document.createElement("li");li.textContent=t.number+". "+t.title+(t.file?" ("+t.file+")":"");ul.append(li);}
    $("missing").append(ul);
  }
  function offerZip(){
    if(zipUrl)URL.revokeObjectURL(zipUrl);
    const bytes=makeZip(buildEntries(platform(),icons));
    zipUrl=URL.createObjectURL(new Blob([bytes],{type:"application/zip"}));
    const a=$("zip-link");a.href=zipUrl;a.download=zipName(platform());a.textContent="Save "+zipName(platform());a.hidden=false;
  }
  document.querySelectorAll("input[name=platform]").forEach(r=>r.addEventListener("change",renderPlatform));
  renderPlatform();
  renderShelf();
  $("check").addEventListener("click",async()=>{
    let key=$("key").value.trim(); $("key").value="";
    $("check").disabled=true;$("download").disabled=true;$("zip-link").hidden=true;icons=null;
    renderShelf();setLeg("leg-key","current");setLeg("leg-zip","todo");
    try{
      controller=new AbortController();$("cancel").hidden=false;
      $("status").textContent="Checking the set with RetroAchievements...";
      ({matched,missing}=await fetchSet(catalog,key,fetch,controller.signal));
      $("status").textContent="Matched "+matched.length+" of "+catalog.trophies.length+" trophies."+(missing.length?" The titles that did not match are listed below. A partial set still works.":" Next, download the icons.");
      listMissing(missing,"Not matched by title:");
      markShelf();
      $("download").disabled=!matched.length;
      if(matched.length){setLeg("leg-key","done");setLeg("leg-zip","current");}
    }catch(e){$("status").textContent=e.name==="AbortError"?"Cancelled. Your key was cleared.":e.message;}
    finally{key="";$("key").value="";$("check").disabled=false;$("cancel").hidden=true;}
  });
  $("download").addEventListener("click",async()=>{
    $("download").disabled=true;$("cancel").hidden=false;$("progress").hidden=false;controller=new AbortController();
    try{
      const shown=new Set();
      const result=await downloadIcons(matched,fetch,controller.signal,(d,t)=>{$("progress").max=t;$("progress").value=d;$("status").textContent="Fetching badge files: "+d+" of "+t;});
      icons=result.icons;
      for(const t of matched){const b=icons.get(t.number+".png");if(b&&!shown.has(t.number)){shown.add(t.number);fillSlot(t.number,b);}}
      if(!icons.size)throw new Error("No badge files could be fetched.");
      offerZip();
      $("status").textContent="Ready: "+icons.size+" icon files. Save the zip, then follow the install steps."+(result.failures.length?" Some files failed and are listed below; the zip still works as a partial set.":"");
      listMissing([...missing,...result.failures],"Missing or failed:");
      setLeg("leg-zip","done");
    }catch(e){$("status").textContent=e.name==="AbortError"?"Cancelled. Nothing was stored.":e.message;}
    finally{$("download").disabled=false;$("cancel").hidden=true;$("progress").hidden=true;}
  });
  $("cancel").addEventListener("click",()=>controller&&controller.abort());
}
